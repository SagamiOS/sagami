BUILD_DIR := build/kernel
USER_PROGRAM ?= terminal
SAGAMI_RUN_INIT_ELF ?= 1
BOOT_WIDTH ?= 1024
BOOT_HEIGHT ?= 768
ifdef SOURCE_DATE_EPOCH
BUILD_STAMP ?= $(shell date -u -d @$(SOURCE_DATE_EPOCH) +%Y%m%d.%H%M%S 2>/dev/null || echo dev)
else
BUILD_STAMP ?= dev
endif
GRUB_MKRESCUE ?= grub-mkrescue
# Ubuntu 24.04 ships OVMF_CODE_4M.fd; older releases OVMF_CODE.fd.
OVMF_CODE ?= $(firstword $(wildcard /usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/edk2/x64/OVMF_CODE.fd) /usr/share/OVMF/OVMF_CODE.fd)
# Set BIOS_ONLY=1 to build an ISO without the UEFI boot entry.
BIOS_ONLY ?= 0
USERLAND_BUILD_DIR := build/userland/$(USER_PROGRAM)
ISO_DIR := $(BUILD_DIR)/iso
KERNEL := $(BUILD_DIR)/sagami-os.elf
ISO := build/sagami-os.iso
INIT_ELF := $(USERLAND_BUILD_DIR)/$(USER_PROGRAM).elf
INIT_ELF_OBJ := $(BUILD_DIR)/init_elf.o

FONTGEN := build/fontgen
CURSORGEN := build/cursorgen
WALLPAPERGEN := build/wallpapergen
APPGEN := build/appgen
# Bundled tkinter apps: .py sources in userland/python/apps/ are
# embedded into the terminal shell by tools/appgen.cpp and run with
# `python --app <name>` (also from the desktop icons).
PYTHON_APP_NAMES := notepad calculator todo clock files pyqt
PYTHON_APP_LABELS := Notepad Calculator Todo Clock PyFiles PyQtDemo
PYTHON_APP_SOURCES := $(addprefix userland/python/apps/,$(addsuffix .py,$(PYTHON_APP_NAMES)))
GENERATED_PYTHON_APPS_HPP := build/generated/sagami/python_apps.h
# UI font: M PLUS 1 Medium. Console font: Cascadia Mono (closest open
# face to the Consolas font Windows cmd uses). Both are SIL OFL and are
# stored base64-encoded so the repository stays text-only.
UI_FONT_B64 := fonts/MPLUS1-Medium-subset.ttf.b64
CONSOLE_FONT_B64 := fonts/CascadiaMono-subset.ttf.b64
UI_FONT_FILE := build/fonts/MPLUS1-Medium-subset.ttf
CONSOLE_FONT_FILE := build/fonts/CascadiaMono-subset.ttf
WALLPAPER_FILE := wallpaper/wallpaper1.bmp
GENERATED_FONT_HPP := build/generated/sagami/kernel/generated/FontData.hpp
GENERATED_FONT_CPP := build/generated/sagami/kernel/generated/FontData.cpp
GENERATED_FONT_OBJ := $(BUILD_DIR)/FontData.o
GENERATED_CURSOR_CPP := build/generated/sagami/kernel/generated/CursorData.cpp
GENERATED_CURSOR_OBJ := $(BUILD_DIR)/CursorData.o
GENERATED_WALLPAPER_HPP := build/generated/sagami/kernel/generated/WallpaperData.hpp
GENERATED_WALLPAPER_CPP := build/generated/sagami/kernel/generated/WallpaperData.cpp
GENERATED_WALLPAPER_OBJ := $(BUILD_DIR)/WallpaperData.o
APP_SOURCE := apps/$(USER_PROGRAM).c
USERLAND_SOURCE := userland/$(USER_PROGRAM)/main.c

ifeq ($(USER_PROGRAM),terminal)
USER_MAIN_SOURCE := userland/apps/terminal/main.c
else ifneq ($(wildcard $(APP_SOURCE)),)
USER_MAIN_SOURCE := $(APP_SOURCE)
else
USER_MAIN_SOURCE := $(USERLAND_SOURCE)
endif

ifeq ($(USER_PROGRAM),terminal)
USER_LINKER_SCRIPT := userland/apps/terminal/linker.ld
else ifneq ($(wildcard userland/$(USER_PROGRAM)/linker.ld),)
USER_LINKER_SCRIPT := userland/$(USER_PROGRAM)/linker.ld
else
USER_LINKER_SCRIPT := userland/init/linker.ld
endif

USER_MAIN_DEPS := $(USER_MAIN_SOURCE) userland/lib/sagami_syscalls.h userland/apps/terminal/commands.h \
	userland/apps/terminal/python_command.h $(wildcard userland/python/*.h) \
	$(wildcard userland/apps/terminal/win32_*.h) \
	$(GENERATED_PYTHON_APPS_HPP)
ifneq ($(filter $(USER_PROGRAM),terminal swm),)
USER_MAIN_DEPS += userland/apps/terminal/main.c
endif

CXX ?= g++
CC ?= gcc
AS := gcc
OBJCOPY ?= objcopy

CXXFLAGS := -m64 -mcmodel=large -mno-red-zone -O3 -std=c++20 -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector -fno-pic -fno-pie -nostdlib -Wall -Wextra -Werror -MMD -MP -Ikernel/include -Ikernel -Ibuild/generated
CFLAGS := -m64 -mcmodel=large -mno-red-zone -O3 -std=c11 -ffreestanding -fno-stack-protector -fno-pic -fno-pie -nostdlib -Wall -Wextra -Werror -Iuserland/lib -Ibuild/generated
ASFLAGS := -m64 -mcmodel=large -mno-red-zone -ffreestanding -fno-pic -fno-pie
ASFLAGS += -DSAGAMI_BOOT_WIDTH=$(BOOT_WIDTH) -DSAGAMI_BOOT_HEIGHT=$(BOOT_HEIGHT)
CXXFLAGS += -DSAGAMI_BUILD_ID='"prerelease.$(BUILD_STAMP)"'
ifeq ($(USER_PROGRAM),terminal)
CXXFLAGS += -DSAGAMI_INIT_PROGRAM_NAME="\"terminal\""
else ifeq ($(USER_PROGRAM),swm)
CXXFLAGS += -DSAGAMI_INIT_PROGRAM_NAME="\"swm\""
else
CXXFLAGS += -DSAGAMI_INIT_PROGRAM_NAME="\"$(USER_PROGRAM)\""
endif
LDFLAGS := -m elf_x86_64 -z max-page-size=0x1000 -z noexecstack -T kernel/linker.ld -nostdlib

ifeq ($(SAGAMI_RUN_USERMODE_TEST),1)
CXXFLAGS += -DSAGAMI_RUN_USERMODE_TEST=1
endif
ifeq ($(SAGAMI_RUN_INIT_ELF),1)
CXXFLAGS += -DSAGAMI_RUN_INIT_ELF=1
endif
# Opt-in, read-only Intel HD Graphics 620 (8086:5916) MMIO probe.
# Default off: real-hardware MMIO reads stay disabled until a
# builder explicitly asks for them. Toggling this needs a clean
# rebuild (make clean) because flag changes are not tracked.
SAGAMI_INTEL_GPU_MMIO_PROBE ?= 0
ifeq ($(SAGAMI_INTEL_GPU_MMIO_PROBE),1)
CXXFLAGS += -DSAGAMI_INTEL_GPU_MMIO_PROBE=1
endif

KERNEL_ASM_SOURCES := \
	kernel/arch/x86_64/boot.S \
	kernel/arch/x86_64/ap_trampoline.S \
	kernel/arch/x86_64/gdt_load.S \
	kernel/arch/x86_64/interrupts.S \
	kernel/arch/x86_64/syscall.S \
	kernel/arch/x86_64/user_mode.S \
	kernel/arch/x86_64/user_test.S

KERNEL_CXX_SOURCES := \
	kernel/src/Acpi.cpp \
	kernel/src/Apic.cpp \
	kernel/src/BootInfo.cpp \
	kernel/src/BootModule.cpp \
	kernel/src/Desktop.cpp \
	kernel/src/DesktopAbout.cpp \
	kernel/src/DesktopFiles.cpp \
	kernel/src/DesktopMinesweeper.cpp \
	kernel/src/DesktopMonitor.cpp \
	kernel/src/DesktopPaint.cpp \
	kernel/src/DesktopSettings.cpp \
	kernel/src/DesktopIcons.cpp \
	kernel/src/DesktopInput.cpp \
	kernel/src/DesktopLoop.cpp \
	kernel/src/DesktopRender.cpp \
	kernel/src/DesktopTerminal.cpp \
	kernel/src/DesktopWindows.cpp \
	kernel/src/DirtyRegion.cpp \
	kernel/src/DisplayDevice.cpp \
	kernel/src/ElfLoader.cpp \
	kernel/src/File.cpp \
	kernel/src/Font.cpp \
	kernel/src/Framebuffer.cpp \
	kernel/src/GpuInfo.cpp \
	kernel/src/GpuMemory.cpp \
	kernel/src/Gpu2d.cpp \
	kernel/src/BasicDisplay.cpp \
	kernel/src/BasicRender.cpp \
	kernel/src/SagamiVulkan.cpp \
	kernel/SagamiCompositor/compositor/Status.cpp \
	kernel/SagamiCompositor/compositor/Compositor.cpp \
	kernel/SagamiCompositor/compositor/Glass.cpp \
	kernel/SagamiCompositor/surface/Surface.cpp \
	kernel/SagamiCompositor/surface/SurfacePool.cpp \
	kernel/SagamiCompositor/blending/Blending.cpp \
	kernel/SagamiCompositor/blur/Blur.cpp \
	kernel/SagamiCompositor/shadow/Shadow.cpp \
	kernel/SagamiCompositor/backend/Backend.cpp \
	kernel/src/Gdt.cpp \
	kernel/src/Hardware.cpp \
	kernel/src/NvidiaGpu.cpp \
	kernel/src/Idt.cpp \
	kernel/src/InitProcess.cpp \
	kernel/src/InputDevice.cpp \
	kernel/src/InputQueue.cpp \
	kernel/src/LinuxSyscall.cpp \
	kernel/src/LinuxSyscallFs.cpp \
	kernel/src/MaterialIcon.cpp \
	kernel/src/Memory.cpp \
	kernel/src/MemoryObject.cpp \
	kernel/src/Paging.cpp \
	kernel/src/Pci.cpp \
	kernel/src/PhysicalMemory.cpp \
	kernel/src/Pic.cpp \
	kernel/src/Pit.cpp \
	kernel/src/RamFs.cpp \
	kernel/src/Rtc.cpp \
	kernel/src/Scheduler.cpp \
	kernel/src/Serial.cpp \
	kernel/src/Smp.cpp \
	kernel/src/SvgPath.cpp \
	kernel/src/Syscall.cpp \
	kernel/src/UserAccess.cpp \
	kernel/src/UserMode.cpp \
	kernel/src/UserModeTest.cpp \
	kernel/src/UserProcess.cpp \
	kernel/src/Vfs.cpp \
	kernel/src/WindowManager.cpp \
	kernel/src/VgaText.cpp \
	kernel/src/VideoDriver.cpp \
	kernel/src/main.cpp \
	kernel/modules/Audio.cpp \
	kernel/modules/VboxGuest.cpp \
	kernel/modules/VmwareGuest.cpp \
	kernel/drivers/Input/Ps2Controller.cpp \
	kernel/drivers/Input/Ps2Input.cpp \
	kernel/drivers/Input/Ps2Keyboard.cpp \
	kernel/drivers/Input/Ps2Mouse.cpp \
	kernel/drivers/Network/Network.cpp \
	kernel/drivers/Network/Socket.cpp \
	kernel/drivers/Network/NetUtil.cpp \
	kernel/drivers/Network/NetStack.cpp \
	kernel/drivers/Network/Arp.cpp \
	kernel/drivers/Network/Ipv4.cpp \
	kernel/drivers/Network/Icmp.cpp \
	kernel/drivers/Network/Udp.cpp \
	kernel/drivers/Network/Dhcp.cpp \
	kernel/drivers/Network/Dns.cpp \
	kernel/drivers/Network/Tcp.cpp \
	kernel/drivers/Storage/Ata.cpp \
	kernel/drivers/Storage/Fat32.cpp \
	kernel/drivers/Video/Bga.cpp \
	kernel/drivers/Video/IntelGpu.cpp \
	kernel/drivers/Video/IntelGpuInit.cpp \
	kernel/drivers/Usb/Uhci.cpp \
	kernel/drivers/Usb/UsbCore.cpp \
	kernel/drivers/Usb/UsbHid.cpp \
	kernel/drivers/Usb/UsbHub.cpp \
	kernel/drivers/Usb/UsbStorage.cpp \
	kernel/drivers/Usb/UsbSerial.cpp \
	kernel/drivers/Usb/Ehci.cpp \
	kernel/drivers/Usb/Ohci.cpp \
	kernel/drivers/Usb/Xhci.cpp \
	kernel/drivers/Usb/UsbPrinter.cpp \
	kernel/drivers/Storage/Ahci.cpp \
	kernel/drivers/Audio/Hda.cpp

OBJS := \
	$(patsubst %.S,$(BUILD_DIR)/%.o,$(notdir $(KERNEL_ASM_SOURCES))) \
	$(patsubst %.cpp,$(BUILD_DIR)/%.o,$(notdir $(KERNEL_CXX_SOURCES))) \
	$(GENERATED_CURSOR_OBJ) \
	$(GENERATED_WALLPAPER_OBJ) \
	$(GENERATED_FONT_OBJ) \
	$(INIT_ELF_OBJ)

vpath %.S kernel/arch/x86_64
vpath %.cpp kernel/src kernel/modules kernel/drivers/Input kernel/drivers/Network kernel/drivers/Storage kernel/drivers/Video kernel/drivers/Usb kernel/drivers/Audio kernel/SagamiCompositor/compositor kernel/SagamiCompositor/surface kernel/SagamiCompositor/blending kernel/SagamiCompositor/blur kernel/SagamiCompositor/shadow kernel/SagamiCompositor/backend

.PHONY: all iso run-qemu run-qemu-uefi test-qemu test-host-gpu test-host-compositor clean

all: $(KERNEL)

iso: $(ISO)

run-qemu: $(ISO)
	qemu-system-x86_64 -cdrom $(ISO) -m 1G -netdev user,id=net0 -device e1000,netdev=net0 -serial stdio

run-qemu-uefi: $(ISO)
	@test -f "$(OVMF_CODE)" || { echo "OVMF firmware not found: $(OVMF_CODE)"; echo "Install ovmf or set OVMF_CODE=/path/to/OVMF_CODE.fd"; exit 1; }
	@vars="$$(echo "$(OVMF_CODE)" | sed 's/OVMF_CODE/OVMF_VARS/')"; \
	if [ -f "$$vars" ]; then \
		cp "$$vars" build/OVMF_VARS.fd; \
		qemu-system-x86_64 -drive if=pflash,format=raw,readonly=on,unit=0,file="$(OVMF_CODE)" -drive if=pflash,format=raw,unit=1,file=build/OVMF_VARS.fd -cdrom $(ISO) -m 1G -netdev user,id=net0 -device e1000,netdev=net0 -serial stdio; \
	else \
		qemu-system-x86_64 -bios "$(OVMF_CODE)" -cdrom $(ISO) -m 1G -netdev user,id=net0 -device e1000,netdev=net0 -serial stdio; \
	fi

test-qemu:
	./scripts/test-qemu.sh

# Host unit tests for the pure GPU logic (capability parser,
# range allocator, CPU 2D rows, probe preconditions, Vulkan
# skeleton). SAGAMI_HOST_TEST stubs out the kernel-only parts;
# passing here proves the logic, not real GPU hardware.
test-host-gpu:
	mkdir -p build/tests
	g++ -std=c++20 -O2 -Wall -Wextra -Werror -DSAGAMI_HOST_TEST \
		-Ikernel/include \
		tests/gpu/gpu_host_test.cpp \
		kernel/src/GpuInfo.cpp \
		kernel/src/GpuMemory.cpp \
		kernel/src/Gpu2d.cpp \
		kernel/src/BasicDisplay.cpp \
		kernel/src/BasicRender.cpp \
		kernel/src/SagamiVulkan.cpp \
		kernel/drivers/Video/IntelGpuInit.cpp \
		-o build/tests/gpu_host_test
	./build/tests/gpu_host_test

# Host unit tests for the Sagami Compositor foundation
# (premultiplied surfaces, pool, Source Over blending, Z-order,
# dirty regions, box blur, shadows, glass helpers, backend
# selection). Software compositing only; passing here proves
# the logic, not GPU hardware (none is initialised).
test-host-compositor:
	mkdir -p build/tests
	g++ -std=c++20 -O2 -Wall -Wextra -Werror -DSAGAMI_HOST_TEST \
		-Ikernel/include -Ikernel \
		kernel/SagamiCompositor/tests/compositor_host_test.cpp \
		kernel/SagamiCompositor/compositor/Status.cpp \
		kernel/SagamiCompositor/compositor/Compositor.cpp \
		kernel/SagamiCompositor/compositor/Glass.cpp \
		kernel/SagamiCompositor/surface/Surface.cpp \
		kernel/SagamiCompositor/surface/SurfacePool.cpp \
		kernel/SagamiCompositor/blending/Blending.cpp \
		kernel/SagamiCompositor/blur/Blur.cpp \
		kernel/SagamiCompositor/shadow/Shadow.cpp \
		kernel/SagamiCompositor/backend/Backend.cpp \
		kernel/src/DirtyRegion.cpp \
		-o build/tests/compositor_host_test
	./build/tests/compositor_host_test

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

build/generated/sagami/kernel/generated:
	mkdir -p build/generated/sagami/kernel/generated

$(FONTGEN): tools/fontgen.cpp
	@pkg-config --exists freetype2 || { echo "freetype2 development files are missing. Install package: sudo apt install -y libfreetype-dev pkg-config"; exit 1; }
	mkdir -p build
	g++ -std=c++17 tools/fontgen.cpp -o $@ $$(pkg-config --cflags --libs freetype2)

$(CURSORGEN): tools/cursorgen.cpp
	mkdir -p build
	g++ -std=c++17 tools/cursorgen.cpp -o $@

$(WALLPAPERGEN): tools/wallpapergen.cpp
	mkdir -p build
	g++ -std=c++17 tools/wallpapergen.cpp -o $@

$(APPGEN): tools/appgen.cpp
	mkdir -p build
	g++ -std=c++17 -Wall -Wextra -Werror tools/appgen.cpp -o $@

build/generated/sagami:
	mkdir -p build/generated/sagami

$(GENERATED_PYTHON_APPS_HPP): $(APPGEN) $(PYTHON_APP_SOURCES) | build/generated/sagami
	@names="$(PYTHON_APP_NAMES)"; labels="$(PYTHON_APP_LABELS)"; \
	set -- $$labels; args=""; \
	for name in $$names; do args="$$args $$name $$1 userland/python/apps/$$name.py"; shift; done; \
	$(APPGEN) $@ $$args

$(UI_FONT_FILE): $(UI_FONT_B64)
	mkdir -p build/fonts
	base64 -d $(UI_FONT_B64) > $@

$(CONSOLE_FONT_FILE): $(CONSOLE_FONT_B64)
	mkdir -p build/fonts
	base64 -d $(CONSOLE_FONT_B64) > $@

$(GENERATED_FONT_HPP) $(GENERATED_FONT_CPP): $(FONTGEN) $(UI_FONT_FILE) $(CONSOLE_FONT_FILE) | build/generated/sagami/kernel/generated
	$(FONTGEN) $(UI_FONT_FILE) $(CONSOLE_FONT_FILE) $(GENERATED_FONT_HPP) $(GENERATED_FONT_CPP)

$(GENERATED_CURSOR_CPP): $(CURSORGEN) cursors/Normal\ Select.cur cursors/Busy.cur cursors/Working\ In\ Background.cur cursors/Move.cur cursors/Horizontal\ Resize.cur cursors/Vertical\ Resize.cur cursors/Diagonal\ Resize\ 1.cur cursors/Diagonal\ Resize\ 2.cur | build/generated/sagami/kernel/generated
	$(CURSORGEN) $(GENERATED_CURSOR_CPP)

$(GENERATED_WALLPAPER_HPP) $(GENERATED_WALLPAPER_CPP): $(WALLPAPERGEN) $(WALLPAPER_FILE) | build/generated/sagami/kernel/generated
	$(WALLPAPERGEN) $(WALLPAPER_FILE) $(GENERATED_WALLPAPER_HPP) $(GENERATED_WALLPAPER_CPP)

$(USERLAND_BUILD_DIR):
	mkdir -p $(USERLAND_BUILD_DIR)

$(BUILD_DIR)/%.o: %.S | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Font.o: $(GENERATED_FONT_HPP)
$(BUILD_DIR)/Framebuffer.o: $(GENERATED_WALLPAPER_HPP)

$(GENERATED_FONT_OBJ): $(GENERATED_FONT_CPP) $(GENERATED_FONT_HPP) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $(GENERATED_FONT_CPP) -o $@

$(GENERATED_CURSOR_OBJ): $(GENERATED_CURSOR_CPP) kernel/include/sagami/kernel/Cursor.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $(GENERATED_CURSOR_CPP) -o $@

$(GENERATED_WALLPAPER_OBJ): $(GENERATED_WALLPAPER_CPP) $(GENERATED_WALLPAPER_HPP) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $(GENERATED_WALLPAPER_CPP) -o $@

$(USERLAND_BUILD_DIR)/start.o: userland/lib/start.S | $(USERLAND_BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(USERLAND_BUILD_DIR)/main.o: $(USER_MAIN_DEPS) | $(USERLAND_BUILD_DIR)
	$(CC) $(CFLAGS) -Iuserland/lib -c $(USER_MAIN_SOURCE) -o $@

ifeq ($(USER_PROGRAM),doom)
# DOOM is ~90 translation units; its own Makefile builds doom.elf.
# Sources are fetched (GPL, not vendored): userland/doom/README.md.
$(INIT_ELF):
	./userland/doom/fetch-doomgeneric.sh
	$(MAKE) -C userland/doom
else
$(INIT_ELF): $(USERLAND_BUILD_DIR)/start.o $(USERLAND_BUILD_DIR)/main.o $(USER_LINKER_SCRIPT) Makefile
	ld -m elf_x86_64 -z max-page-size=0x1000 -T $(USER_LINKER_SCRIPT) -nostdlib $(USERLAND_BUILD_DIR)/start.o $(USERLAND_BUILD_DIR)/main.o -o $@
endif

$(INIT_ELF_OBJ): $(INIT_ELF) | $(BUILD_DIR)
	$(OBJCOPY) -I binary -O elf64-x86-64 -B i386:x86-64 $(INIT_ELF) $@
	$(OBJCOPY) --add-section .note.GNU-stack=/dev/null \
		--rename-section .data=.init_elf,alloc,load,readonly,data,contents \
		--redefine-sym _binary_build_userland_$(USER_PROGRAM)_$(USER_PROGRAM)_elf_start=sagami_init_elf_start \
		--redefine-sym _binary_build_userland_$(USER_PROGRAM)_$(USER_PROGRAM)_elf_end=sagami_init_elf_end \
		--redefine-sym _binary_build_userland_$(USER_PROGRAM)_$(USER_PROGRAM)_elf_size=sagami_init_elf_size \
		$@


$(KERNEL): $(OBJS)
	ld $(LDFLAGS) $(OBJS) -o $(KERNEL)
	@if command -v grub-file >/dev/null 2>&1; then grub-file --is-x86-multiboot2 $(KERNEL); fi

$(ISO): $(KERNEL) grub/grub.cfg
	@command -v $(firstword $(GRUB_MKRESCUE)) >/dev/null 2>&1 || { echo "grub-mkrescue not found. Install: sudo apt install -y grub-pc-bin grub-efi-amd64-bin xorriso"; echo "Or set GRUB_MKRESCUE=/path/to/grub-mkrescue"; exit 1; }
	@command -v xorriso >/dev/null 2>&1 || { echo "xorriso not found. Install: sudo apt install -y xorriso"; exit 1; }
	@if [ ! -d "/usr/lib/grub/x86_64-efi" ] && [ "$(BIOS_ONLY)" != "1" ]; then \
		echo "Error: /usr/lib/grub/x86_64-efi not found, so the ISO would not boot on UEFI PCs."; \
		echo "Install grub-efi-amd64-bin: sudo apt install -y grub-efi-amd64-bin"; \
		echo "Or build a BIOS-only ISO explicitly with: BIOS_ONLY=1 make iso"; \
		exit 1; \
	fi
	mkdir -p $(ISO_DIR)/boot/grub
	cp $(KERNEL) $(ISO_DIR)/boot/sagami-os.elf
	cp grub/grub.cfg $(ISO_DIR)/boot/grub/grub.cfg
	@if [ -n "$(DOOM_WAD)" ]; then \
		test -f "$(DOOM_WAD)" || { echo "DOOM_WAD not found: $(DOOM_WAD)"; exit 1; }; \
		cp "$(DOOM_WAD)" $(ISO_DIR)/boot/doom.wad; \
		printf '\nmenuentry "SagamiOS (DOOM)" {\n    set gfxmode=auto\n    set gfxpayload=keep\n    multiboot2 /boot/sagami-os.elf\n    module2 /boot/doom.wad doom.wad\n    boot\n}\n' >> $(ISO_DIR)/boot/grub/grub.cfg; \
		sed -i 's/set default=0/set default=1/' $(ISO_DIR)/boot/grub/grub.cfg; \
	fi
	$(GRUB_MKRESCUE) -o $(ISO) $(ISO_DIR)

clean:
	rm -rf build/kernel build/userland build/sagami-os.iso build/fontgen build/cursorgen build/wallpapergen build/appgen build/generated build/fonts
-include $(OBJS:.o=.d)
