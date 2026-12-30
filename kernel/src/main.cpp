#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/Apic.hpp"
#include "sagami/kernel/BootInfo.hpp"
#include "sagami/kernel/BootModule.hpp"
#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/DesktopLoop.hpp"
#include "sagami/kernel/Gdt.hpp"
#include "sagami/kernel/Hardware.hpp"
#include "sagami/kernel/Multiboot.hpp"
#include "sagami/kernel/Network.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Ahci.hpp"
#include "sagami/kernel/Hda.hpp"
#include "sagami/kernel/Smp.hpp"
#include "sagami/kernel/Uhci.hpp"
#include "sagami/kernel/VboxGuest.hpp"
#include "sagami/kernel/VgaText.hpp"
#include "sagami/kernel/VideoDriver.hpp"

#include <stdint.h>

namespace sagami::kernel {
Desktop* g_desktop = nullptr;
}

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

    if (multiboot_magic == kMultiboot2BootloaderMagic) {
        const auto* info = reinterpret_cast<const Multiboot2Info*>(multiboot_info);

        initializePhysicalMemory(info);
        initializeBootModules(info);
        initializeAcpiPower(info);
        initializeInterruptController();
        startApplicationProcessors();
        initializeVideoDriver(info);
        initializeUhci();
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
        initializeHda();
        initializeHardwareDevices();
        initializeNetwork();
        initializeVboxGuest();

        FramebufferInfo fb_info {};
        if (findFramebufferInfo(info, fb_info)) {
            if (videoDriverReady()) {
                fb_info = currentFramebufferInfo();
            }
            runDesktopLoop(fb_info); // does not return on success
        }
    }

    VgaText vga;
    vga.clear();
    vga.writeLine("SagamiOS");
    vga.writeLine("Booted by GRUB on QEMU.");
    vga.writeLine("Framebuffer unavailable; using VGA text fallback.");

    for (;;) {
        asm volatile("hlt");
    }
}
