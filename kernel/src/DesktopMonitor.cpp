#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/UserProcess.hpp"

namespace sagami::kernel {
using namespace desktop_internal;
namespace {

Rect endTaskRect(const MonitorLayout& layout) {
    return {layout.toolbar.x + 8, layout.toolbar.y + 3, 92, 24};
}
Rect refreshRect(const MonitorLayout& layout) {
    return {layout.toolbar.x + 106, layout.toolbar.y + 3, 84, 24};
}
constexpr int32_t kHeaderHeight = 22;

void sampleHistory(bool force) {
    const uint32_t now = static_cast<uint32_t>(timerTicks());
    MonitorState& monitor = g_suite.monitor;
    if (!force && g_suite.monitor_initialized && now - monitor.last_tick < 120) return;
    monitor.last_tick = now;
    for (int32_t i = 0; i < MonitorState::history_len - 1; ++i) {
        monitor.history[i] = monitor.history[i + 1];
    }
    const uint32_t total = physicalMemoryTotalFrames();
    const uint32_t used = physicalMemoryUsedFrames();
    monitor.history[MonitorState::history_len - 1] =
        total > 0 ? static_cast<uint8_t>(used * 100 / total) : 0;
    g_suite.monitor_initialized = true;
}

} // namespace

void Desktop::drawTaskManager(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    const MonitorLayout layout = monitorLayout(window);
    framebuffer.fillRect(layout.content, pal.bg);
    sampleHistory(false);

    framebuffer.fillRect(layout.toolbar, pal.sidebar);
    framebuffer.fillRect({layout.toolbar.x, layout.toolbar.y + layout.toolbar.height - 1,
                          layout.toolbar.width, 1}, pal.border);
    const bool can_end = g_suite.monitor.selected_pid > 1;
    drawButton(framebuffer, endTaskRect(layout), "End Task", pal, false,
               pointIn(endTaskRect(layout), cursor_x_, cursor_y_), can_end);
    drawButton(framebuffer, refreshRect(layout), "Refresh", pal, false,
               pointIn(refreshRect(layout), cursor_x_, cursor_y_));
    char proc_text[32];
    int32_t index = appendNum(proc_text, sizeof(proc_text), 0, processCount());
    appendText(proc_text, sizeof(proc_text), index, " processes");
    font.drawText(framebuffer, layout.toolbar.x + 202, layout.toolbar.y + 7,
                  proc_text, pal.muted);

    // Summary strip: live memory / uptime / ramfs with meters.
    framebuffer.fillRect(layout.summary, pal.panel);
    framebuffer.drawRect(layout.summary, pal.border);
    const uint32_t total_kib = physicalMemoryTotalFrames() * 4;
    const uint32_t used_kib = physicalMemoryUsedFrames() * 4;
    const uint32_t percent = total_kib > 0 ? used_kib * 100 / total_kib : 0;
    char used_text[24], total_text[24], line[72];
    formatBytes(used_text, sizeof(used_text), used_kib * 1024ull);
    formatBytes(total_text, sizeof(total_text), total_kib * 1024ull);
    index = appendText(line, sizeof(line), 0, "Memory  ");
    index = appendText(line, sizeof(line), index, used_text);
    index = appendText(line, sizeof(line), index, " / ");
    index = appendText(line, sizeof(line), index, total_text);
    index = appendText(line, sizeof(line), index, "  (");
    index = appendNum(line, sizeof(line), index, percent);
    appendText(line, sizeof(line), index, "%)");
    font.drawText(framebuffer, layout.summary.x + 10, layout.summary.y + 8, line, pal.text);
    drawMeter(framebuffer,
              {layout.summary.x + 10, layout.summary.y + 30, layout.summary.width - 20, 12},
              percent, pal);
    char uptime[32], ramfs[24], second[96];
    formatUptime(uptime, sizeof(uptime), static_cast<uint32_t>(timerTicks() / 120));
    formatBytes(ramfs, sizeof(ramfs), ramfsUsedBytes());
    index = appendText(second, sizeof(second), 0, "Uptime ");
    index = appendText(second, sizeof(second), index, uptime);
    index = appendText(second, sizeof(second), index, "    Tmp ");
    index = appendText(second, sizeof(second), index, ramfs);
    index = appendText(second, sizeof(second), index, " (");
    index = appendNum(second, sizeof(second), index, ramfsNodeCount());
    appendText(second, sizeof(second), index, " nodes)");
    font.drawText(framebuffer, layout.summary.x + 10, layout.summary.y + 52, second, pal.muted);
    char free_text[24];
    formatBytes(free_text, sizeof(free_text),
                (total_kib > used_kib ? total_kib - used_kib : 0) * 1024ull);
    index = appendText(line, sizeof(line), 0, "Free ");
    appendText(line, sizeof(line), index, free_text);
    font.drawText(framebuffer, layout.summary.x + 10, layout.summary.y + 70, line, pal.muted);

    // Process table.
    const Rect list = layout.list;
    framebuffer.fillRect(list, pal.panel);
    framebuffer.drawRect(list, pal.border);
    framebuffer.fillRect({list.x, list.y, list.width, kHeaderHeight}, pal.header);
    const int32_t pid_x = list.x + 10;
    const int32_t name_x = list.x + 64;
    const int32_t state_x = list.x + list.width - 220;
    const int32_t prio_x = list.x + list.width - 130;
    const int32_t mem_x = list.x + list.width - 76;
    font.drawText(framebuffer, pid_x, list.y + 3, "PID", pal.muted);
    font.drawText(framebuffer, name_x, list.y + 3, "Name", pal.muted);
    if (list.width > 380) {
        font.drawText(framebuffer, state_x, list.y + 3, "State", pal.muted);
        font.drawText(framebuffer, prio_x, list.y + 3, "Prio", pal.muted);
    }
    font.drawText(framebuffer, mem_x, list.y + 3, "Memory", pal.muted);

    int32_t y = list.y + kHeaderHeight;
    bool selection_visible = false;
    for (uint32_t i = 0; i < 64; ++i) {
        ProcessSnapshot snapshot;
        if (!processSnapshotAt(i, snapshot)) break;
        if (y + kRowHeight > list.y + list.height) break;
        const Rect row {list.x, y, list.width, kRowHeight};
        const bool selected = snapshot.pid == g_suite.monitor.selected_pid;
        if (selected) selection_visible = true;
        framebuffer.fillRect(row, selected ? pal.selected
                                       : pointIn(row, cursor_x_, cursor_y_) ? pal.hover
                                       : (i % 2 == 0 ? pal.panel : pal.bg));
        framebuffer.fillRect({row.x, row.y + kRowHeight - 1, row.width, 1}, pal.border);
        if (selected) framebuffer.fillRect({row.x, row.y, 3, kRowHeight}, pal.accent);
        char text[32];
        appendNum(text, sizeof(text), 0, snapshot.pid);
        font.drawText(framebuffer, pid_x, y + 4, text, pal.text);
        font.drawText(framebuffer, name_x, y + 4, snapshot.name, pal.text);
        if (list.width > 380) {
            font.drawText(framebuffer, state_x, y + 4, snapshot.state,
                          snapshot.state[0] == 'r' || snapshot.state[0] == 'R'
                              ? pal.good : pal.muted);
            appendNum(text, sizeof(text), 0, snapshot.priority);
            font.drawText(framebuffer, prio_x, y + 4, text, pal.muted);
        }
        formatBytes(text, sizeof(text), snapshot.memory_kib * 1024ull);
        font.drawText(framebuffer, mem_x, y + 4, text, pal.muted);
        y += kRowHeight;
    }
    if (!selection_visible && g_suite.monitor.selected_pid != 0) {
        // Selected process exited / was reaped; say so via status only
        // when the user actually ended it (status already records it).
        g_suite.monitor.selected_pid = 0;
    }

    // Memory history graph (sampled once per second while open).
    if (layout.graph.width > 0) {
        const Rect graph = layout.graph;
        framebuffer.fillRect(graph, pal.panel);
        framebuffer.drawRect(graph, pal.border);
        font.drawText(framebuffer, graph.x + 8, graph.y + 6, "Memory %", pal.muted);
        const int32_t plot_y = graph.y + 28;
        const int32_t plot_h = graph.height - 38;
        for (int32_t i = 1; i < 4; ++i) {
            const int32_t gy = plot_y + plot_h * i / 4;
            framebuffer.fillRect({graph.x + 6, gy, graph.width - 12, 1}, pal.border);
        }
        const int32_t bar_w = (graph.width - 12) / MonitorState::history_len;
        for (int32_t i = 0; i < MonitorState::history_len; ++i) {
            const uint8_t value = g_suite.monitor.history[i];
            const int32_t bar_h = plot_h * value / 100;
            if (bar_h <= 0) continue;
            framebuffer.fillRect({graph.x + 6 + i * bar_w,
                                  plot_y + plot_h - bar_h,
                                  bar_w > 1 ? bar_w - 1 : 1, bar_h}, pal.accent);
        }
    }

    char left[64];
    if (g_suite.monitor.status == 1) {
        index = appendText(left, sizeof(left), 0, "ended PID ");
        appendNum(left, sizeof(left), index, g_suite.monitor.status_pid);
    } else if (g_suite.monitor.status == 2) {
        index = appendText(left, sizeof(left), 0, "cannot end PID ");
        appendNum(left, sizeof(left), index, g_suite.monitor.status_pid);
    } else if (g_suite.monitor.selected_pid != 0) {
        index = appendText(left, sizeof(left), 0, "selected PID ");
        appendNum(left, sizeof(left), index, g_suite.monitor.selected_pid);
    } else {
        appendText(left, sizeof(left), 0, "select a process");
    }
    char right[32];
    index = appendNum(right, sizeof(right), 0, percent);
    appendText(right, sizeof(right), index, "% memory");
    drawStatusBar(framebuffer, layout.content, pal, left, right);
}

bool Desktop::activateTaskManagerControl(const WindowModel& window) {
    const MonitorLayout layout = monitorLayout(window);
    if (pointIn(refreshRect(layout), cursor_x_, cursor_y_)) {
        sampleHistory(true);
        render_requested_ = true;
        return true;
    }
    if (pointIn(endTaskRect(layout), cursor_x_, cursor_y_)) {
        const uint32_t pid = g_suite.monitor.selected_pid;
        if (pid != 0) {
            const bool killed = killProcess(pid, -9);
            g_suite.monitor.status = killed ? 1 : 2;
            g_suite.monitor.status_pid = pid;
            if (killed) g_suite.monitor.selected_pid = 0;
        }
        render_requested_ = true;
        return true;
    }
    const Rect list = layout.list;
    int32_t y = list.y + kHeaderHeight;
    for (uint32_t i = 0; i < 64; ++i) {
        ProcessSnapshot snapshot;
        if (!processSnapshotAt(i, snapshot)) break;
        if (y + kRowHeight > list.y + list.height) break;
        if (pointIn({list.x, y, list.width, kRowHeight}, cursor_x_, cursor_y_)) {
            g_suite.monitor.selected_pid = snapshot.pid;
            g_suite.monitor.status = 0;
            render_requested_ = true;
            return true;
        }
        y += kRowHeight;
    }
    return false;
}

} // namespace sagami::kernel
