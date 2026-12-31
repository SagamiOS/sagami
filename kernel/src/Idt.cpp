#include "sagami/kernel/Idt.hpp"

#include "sagami/kernel/Apic.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/Interrupt.hpp"
#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Scheduler.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Syscall.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include <stddef.h>

namespace sagami::kernel {

namespace {

struct IdtEntry {
    uint16_t base_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t flags;
    uint16_t base_middle;
    uint32_t base_high;
    uint32_t reserved;
} __attribute__((packed));

struct IdtPointer {
    uint16_t limit;
    uintptr_t base;
} __attribute__((packed));

IdtEntry g_idt[256] {};
IrqHandler g_irq_handlers[16] {};
FramebufferInfo g_panic_fb {};
bool g_panic_fb_set = false;

void appendHex(char* out, uint32_t& index, uint32_t capacity,
               uint64_t value) {
    constexpr char digits[] = "0123456789ABCDEF";
    for (int shift = 60; shift >= 0 && index + 1 < capacity; shift -= 4) {
        out[index++] = digits[(value >> shift) & 0xFu];
    }
    out[index] = '\0';
}

void appendText(char* out, uint32_t& index, uint32_t capacity,
                const char* text) {
    for (uint32_t i = 0; text[i] != '\0' && index + 1 < capacity; ++i) {
        out[index++] = text[i];
    }
    out[index] = '\0';
}

// Best-effort fatal-exception screen. Runs with interrupts off on
// a possibly damaged kernel, so it only uses the framebuffer and
// the baked-in font, and only when the mode was validated usable.
void drawPanicScreen(uint64_t vector, uint64_t error, uint64_t rip,
                     uint64_t cr2) {
    if (!g_panic_fb_set || !framebufferInfoUsable(g_panic_fb)) {
        return;
    }
    Framebuffer fb {g_panic_fb};
    if (!fb.valid()) {
        return;
    }
    fb.clear(Rgba {96, 16, 16, 255});
    BitmapFont font;
    const Rgba white {255, 255, 255, 255};
    font.drawText(fb, 32, 32, "SagamiOS stopped: kernel exception", white);
    char line[96] = {};
    uint32_t index = 0;
    appendText(line, index, sizeof(line), "vector=0x");
    appendHex(line, index, sizeof(line), vector);
    appendText(line, index, sizeof(line), " error=0x");
    appendHex(line, index, sizeof(line), error);
    font.drawText(fb, 32, 64, line, white);
    index = 0;
    line[0] = '\0';
    appendText(line, index, sizeof(line), "rip=0x");
    appendHex(line, index, sizeof(line), rip);
    font.drawText(fb, 32, 88, line, white);
    if (vector == 14) {
        index = 0;
        line[0] = '\0';
        appendText(line, index, sizeof(line), "cr2=0x");
        appendHex(line, index, sizeof(line), cr2);
        font.drawText(fb, 32, 112, line, white);
    }
    font.drawText(fb, 32, 144,
                  "Please power off. A photo of this screen helps "
                  "diagnosis.",
                  white);
}

extern "C" void idtLoad(IdtPointer* pointer);

#define DECLARE_ISR(n) extern "C" void isr##n()
DECLARE_ISR(0); DECLARE_ISR(1); DECLARE_ISR(2); DECLARE_ISR(3);
DECLARE_ISR(4); DECLARE_ISR(5); DECLARE_ISR(6); DECLARE_ISR(7);
DECLARE_ISR(8); DECLARE_ISR(9); DECLARE_ISR(10); DECLARE_ISR(11);
DECLARE_ISR(12); DECLARE_ISR(13); DECLARE_ISR(14); DECLARE_ISR(15);
DECLARE_ISR(16); DECLARE_ISR(17); DECLARE_ISR(18); DECLARE_ISR(19);
DECLARE_ISR(20); DECLARE_ISR(21); DECLARE_ISR(22); DECLARE_ISR(23);
DECLARE_ISR(24); DECLARE_ISR(25); DECLARE_ISR(26); DECLARE_ISR(27);
DECLARE_ISR(28); DECLARE_ISR(29); DECLARE_ISR(30); DECLARE_ISR(31);
DECLARE_ISR(128);
DECLARE_ISR(255);

#define DECLARE_IRQ(n) extern "C" void irq##n()
DECLARE_IRQ(0); DECLARE_IRQ(1); DECLARE_IRQ(2); DECLARE_IRQ(3);
DECLARE_IRQ(4); DECLARE_IRQ(5); DECLARE_IRQ(6); DECLARE_IRQ(7);
DECLARE_IRQ(8); DECLARE_IRQ(9); DECLARE_IRQ(10); DECLARE_IRQ(11);
DECLARE_IRQ(12); DECLARE_IRQ(13); DECLARE_IRQ(14); DECLARE_IRQ(15);

void setGate(uint8_t index, void (*handler)(), uint8_t flags = 0x8E, uint8_t ist = 0) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(handler);
    g_idt[index] = {
        .base_low = static_cast<uint16_t>(base & 0xFFFF),
        .selector = 0x08,
        .ist = ist,
        .flags = flags,
        .base_middle = static_cast<uint16_t>((base >> 16) & 0xFFFF),
        .base_high = static_cast<uint32_t>(base >> 32),
        .reserved = 0,
    };
}


uintptr_t resumeFrame(InterruptFrame* frame) {
    InterruptFrame* next = reinterpret_cast<InterruptFrame*>(schedule(frame));
    if ((next->cs & 3) == 3) {
        switchToUserGs();
    }
    return reinterpret_cast<uintptr_t>(next);
}

uintptr_t readCr2() {
    uintptr_t value;
    asm volatile("mov %%cr2, %0" : "=r"(value));
    return value;
}

} // namespace

void initializeIdt() {
    void (*isrs[32])() = {
        isr0, isr1, isr2, isr3, isr4, isr5, isr6, isr7,
        isr8, isr9, isr10, isr11, isr12, isr13, isr14, isr15,
        isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
        isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31,
    };
    void (*irqs[16])() = {
        irq0, irq1, irq2, irq3, irq4, irq5, irq6, irq7,
        irq8, irq9, irq10, irq11, irq12, irq13, irq14, irq15,
    };

    for (uint8_t i = 0; i < 32; ++i) {
        // NMI and double fault run on IST1 so a broken kernel stack
        // cannot prevent them from being reported.
        const uint8_t ist = (i == 2 || i == 8) ? 1 : 0;
        setGate(i, isrs[i], 0x8E, ist);
    }
    for (uint8_t i = 0; i < 16; ++i) {
        setGate(32 + i, irqs[i]);
    }
    setGate(0x80, isr128, 0xEE);
    setGate(0xFF, isr255);

    IdtPointer pointer {
        .limit = static_cast<uint16_t>(sizeof(g_idt) - 1),
        .base = reinterpret_cast<uintptr_t>(&g_idt[0]),
    };
    idtLoad(&pointer);
}

void setIrqHandler(uint8_t irq, IrqHandler handler) {
    if (irq < 16) {
        g_irq_handlers[irq] = handler;
    }
}

void setPanicFramebuffer(const FramebufferInfo& info) {
    g_panic_fb = info;
    g_panic_fb_set = framebufferInfoUsable(info);
}

extern "C" uintptr_t interruptDispatch(InterruptFrame* frame) {
    enterKernelGs();
    if (frame->vector == 0x80) {
        SyscallRegisters registers {
            .rax = frame->rax,
            .rbx = frame->rbx,
            .r10 = frame->r10,
            .rdx = frame->rdx,
            .rsi = frame->rsi,
            .rdi = frame->rdi,
            .rbp = frame->rbp,
            .r8 = frame->r8,
            .r9 = frame->r9,
        };
        frame->rax = dispatchSyscall(registers);
        return resumeFrame(frame);
    }

    if (frame->vector >= 32 && frame->vector < 48) {
        const uint8_t irq = static_cast<uint8_t>(frame->vector - 32);
        if (g_irq_handlers[irq] != nullptr) {
            g_irq_handlers[irq]();
        }
        endOfInterrupt(irq);
        return resumeFrame(frame);
    }

    if (frame->vector == 0xFF) {
        return resumeFrame(frame); // APIC spurious interrupt: no EOI
    }

    if (frame->vector < 32) {
        serialWrite("EXCEPTION vector=");
        serialWriteHex(frame->vector);
        serialWrite(" error=");
        serialWriteHex(frame->error);
        serialWrite(" rip=");
        serialWriteHex(frame->rip);
        if (frame->vector == 14) {
            serialWrite(" cr2=");
            serialWriteHex(readCr2());
        }
        serialWrite(" rax=");
        serialWriteHex(frame->rax);
        serialWrite(" rbx=");
        serialWriteHex(frame->rbx);
        serialWrite(" rcx=");
        serialWriteHex(frame->rcx);
        serialWrite(" rdx=");
        serialWriteHex(frame->rdx);
        serialWrite(" rsp=");
        serialWriteHex(frame->rsp);
        serialWrite("\n");
        if ((frame->cs & 3) == 3 && frame->rsp >= 0x10000 &&
            frame->rsp < 0x800000000000ULL) {
            // Return addresses on the user stack name the caller
            // chain of a faulting program (diagnostics only).
            const uint64_t* stack =
                reinterpret_cast<const uint64_t*>(frame->rsp);
            for (int i = 0; i < 24; ++i) {
                serialWrite(" stack[");
                serialWriteHex(static_cast<uint64_t>(i));
                serialWrite("]=");
                serialWriteHex(stack[i]);
                serialWrite("\n");
            }
        }
        if ((frame->cs & 3) == 3) {
            // A faulting user process is terminated; the desktop and
            // other tasks keep running.
            if (UserProcess* current = currentProcess()) {
                markProcessExited(current->pid,
                                  -static_cast<int32_t>(frame->vector));
            }
            return resumeFrame(frame);
        }
        drawPanicScreen(frame->vector, frame->error, frame->rip,
                        frame->vector == 14 ? readCr2() : 0);
        for (;;) {
            asm volatile("cli; hlt");
        }
    }

    return resumeFrame(frame);
}

} // namespace sagami::kernel
