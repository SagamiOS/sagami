#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/Ahci.hpp"
#include "sagami/kernel/Apic.hpp"
#include "sagami/kernel/BootInfo.hpp"
#include "sagami/kernel/BootModule.hpp"
#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/DesktopLoop.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/Gdt.hpp"
#include "sagami/kernel/Hardware.hpp"
#include "sagami/kernel/Hda.hpp"
#include "sagami/kernel/Idt.hpp"
#include "sagami/kernel/IntelGpu.hpp"
#include "sagami/kernel/Multiboot.hpp"
#include "sagami/kernel/Network.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Smp.hpp"
#include "sagami/kernel/Uhci.hpp"
#include "sagami/kernel/VboxGuest.hpp"
#include "sagami/kernel/VgaText.hpp"
#include "sagami/kernel/VideoDriver.hpp"

#include <stdint.h>

namespace sagami::kernel {
Desktop* g_desktop = nullptr;

namespace {

// Minimal boot-progress screen drawn straight into the firmware
// framebuffer. On a real PC there is usually no serial console, so
// if a driver hangs during initialisation the last stage shown is
// the main diagnostic. The desktop overwrites it on success.
struct BootScreen {
    FramebufferInfo info {};
    bool active = false;
    int32_t y = 64;

    void init(const FramebufferInfo& fb_info) {
        info = fb_info;
        active = framebufferInfoUsable(info);
        if (!active) {
            return;
        }
        Framebuffer fb {info};
        fb.clear(Rgba {24, 28, 36, 255});
        BitmapFont font;
        font.drawText(fb, 32, 32, "SagamiOS", Rgba {255, 255, 255, 255});
        y = 64;
    }

    void stage(const char* text) {
        serialWrite("boot: ");
        serialWrite(text);
        serialWrite("\n");
        if (!active) {
            return;
        }
        Framebuffer fb {info};
        BitmapFont font;
        font.drawText(fb, 32, y, text, Rgba {200, 210, 220, 255});
        y += 24;
    }

    void error(const char* text) {
        serialWrite("boot error: ");
        serialWrite(text);
        serialWrite("\n");
        if (!active) {
            return;
        }
        Framebuffer fb {info};
        fb.clear(Rgba {96, 16, 16, 255});
        BitmapFont font;
        font.drawText(fb, 32, 32, "SagamiOS could not start the desktop",
                      Rgba {255, 255, 255, 255});
        font.drawText(fb, 32, 64, text, Rgba {255, 255, 255, 255});
        font.drawText(fb, 32, 96,
                      "Try the 1024x768 entry in the GRUB menu, or "
                      "another display output.",
                      Rgba {255, 255, 255, 255});
    }
};

} // namespace
} // namespace sagami::kernel

extern "C" void kernel_main(uintptr_t multiboot_magic, uintptr_t multiboot_info) {
    using namespace sagami::kernel;

    asm volatile("cli");
    initializeSerial();
    serialWrite("SagamiOS kernel_main\n");
    initializeGdt();

    // Run static constructors explicitly; the boot stub does not.
    extern void (*__init_array_start[])();
    extern void (*__init_array_end[])();
    for (auto* ctor = __init_array_start; ctor < __init_array_end; ++ctor) {
        (*ctor)();
    }

    BootScreen boot;
    if (multiboot_magic == kMultiboot2BootloaderMagic) {
        const auto* info = reinterpret_cast<const Multiboot2Info*>(multiboot_info);

        FramebufferInfo fb_info {};
        const bool have_fb = findFramebufferInfo(info, fb_info);
        if (have_fb) {
            boot.init(fb_info);
            setPanicFramebuffer(fb_info);
        }

        boot.stage("Memory and ACPI");
        initializePhysicalMemory(info);
        // Intel GPU detection is PCI-config only (no MMIO), so it
        // is safe this early, and it must be: probing reserves
        // the firmware stolen-memory range in the frame allocator
        // before any driver allocation can be handed those frames.
        // initializeHardwareDevices() re-runs the scan later for
        // the device list; probing is idempotent.
        initializeIntelGpus();
        initializeBootModules(info);
        initializeAcpiPower(info);
        boot.stage("Interrupt controller and processors");
        initializeInterruptController();
        startApplicationProcessors();
        boot.stage("Display");
        initializeVideoDriver(info);
        if (videoDriverReady()) {
            fb_info = currentFramebufferInfo();
            boot.init(fb_info);
            setPanicFramebuffer(fb_info);
        } else if (videoModeSettingSupported() &&
                   setVideoMode(1024, 768, 32)) {
            // Firmware handed over no usable framebuffer, but a
            // BGA/VMware adapter can still set a mode itself.
            fb_info = currentFramebufferInfo();
            boot.init(fb_info);
            setPanicFramebuffer(fb_info);
        }
        boot.stage("USB");
        initializeUhci();
        boot.stage("Storage");
        initializeAhci();
        if (ahciFirstDiskPort() >= 0) {
            uint8_t sector[512] {};
            if (ahciReadSector(static_cast<uint8_t>(ahciFirstDiskPort()), 0, sector)) {
                serialWrite(sector[510] == 0x55 && sector[511] == 0xAA
                                ? "ahci: LBA0 signature 55AA ok\n"
                                : "ahci: LBA0 read ok (no 55AA signature)\n");
            } else {
                serialWrite("ahci: LBA0 read failed\n");
            }
        }
        boot.stage("Audio and network");
        initializeHda();
        initializeHardwareDevices();
        initializeNetwork();
        initializeVboxGuest();

        if (framebufferInfoUsable(fb_info)) {
            boot.stage("Desktop");
            runDesktopLoop(fb_info); // does not return on success
            boot.error("The desktop loop exited (display mode or "
                       "memory allocation failed).");
        } else {
            boot.error("No usable 32-bit framebuffer was provided "
                       "by the firmware.");
        }
    } else {
        serialWrite("boot error: not a Multiboot2 boot\n");
    }

    // VGA text only where firmware says a VGA adapter exists (or
    // ACPI said nothing): on GOP-only machines 0xB8000 is not a
    // display, and writing there shows nothing.
    if (!boot.active &&
        (!acpiBootArchKnown() ||
         (acpiBootArchFlags() & kAcpiBootArchNoVga) == 0)) {
        VgaText vga;
        vga.clear();
        vga.writeLine("SagamiOS");
        vga.writeLine("Framebuffer unavailable; desktop cannot start.");
        vga.writeLine("Try the 1024x768 entry in the GRUB menu.");
    }

    for (;;) {
        asm volatile("cli; hlt");
    }
}
