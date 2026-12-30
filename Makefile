BUILD_DIR := build/kernel
USER_PROGRAM ?= terminal
SAGAMI_RUN_INIT_ELF ?= 1
BOOT_WIDTH ?= 1024
BOOT_HEIGHT ?= 768
BUILD_STAMP ?= $(shell date +%Y%m%d.%H%M%S)
$(info USER_PROGRAM at top: $(USER_PROGRAM))
USERLAND_BUILD_DIR := build/userland/$(USER_PROGRAM)
ISO_DIR := $(BUILD_DIR)/iso
KERNEL := $(BUILD_DIR)/sagami-os.elf
ISO := build/sagami-os.iso
INIT_ELF := $(USERLAND_BUILD_DIR)/$(USER_PROGRAM).elf
INIT_ELF_OBJ := $(BUILD_DIR)/init_elf.o

FONTGEN := build/fontgen
CURSORGEN := build/cursorgen
WALLPAPERGEN := build/wallpapergen
FONT_FILE := fonts/DejaVuSansMono.ttf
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

USER_MAIN_DEPS := $(USER_MAIN_SOURCE) userland/lib/sagami_syscalls.h
ifneq ($(filter $(USER_PROGRAM),terminal swm),)
USER_MAIN_DEPS += userland/apps/terminal/main.c
endif

CXX ?= g++
CC ?= gcc
AS := gcc
OBJCOPY ?= objcopy

CXXFLAGS := -m64 -mcmodel=large -mno-red-zone -O3 -std=c++20 -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector -fno-pic -fno-pie -nostdlib -Wall -Wextra -Ikernel/include -Ibuild/generated
CFLAGS := -m64 -mcmodel=large -mno-red-zone -O3 -std=c11 -ffreestanding -fno-stack-protector -fno-pic -fno-pie -nostdlib -Wall -Wextra -Iuserland/lib -Ibuild/generated
ASFLAGS := -m64 -mcmodel=large -mno-red-zone -ffreestanding -fno-pic -fno-pie
ASFLAGS += -DSAGAMI_BOOT_WIDTH=$(BOOT_WIDTH) -DSAGAMI_BOOT_HEIGHT=$(BOOT_HEIGHT)
CXXFLAGS += -DSAGAMI_BUILD_ID='"prerelease.$(BUILD_STAMP)"'
$(info USER_PROGRAM is $(USER_PROGRAM))
ifeq ($(USER_PROGRAM),terminal)
CXXFLAGS += -DSAGAMI_INIT_PROGRAM_NAME="\"terminal\""
$(info Setting init program to terminal)
else ifeq ($(USER_PROGRAM),swm)
CXXFLAGS += -DSAGAMI_INIT_PROGRAM_NAME="\"swm\""
$(info Setting init program to swm)
else
CXXFLAGS += -DSAGAMI_INIT_PROGRAM_NAME="\"$(USER_PROGRAM)\""
$(info Setting init program to $(USER_PROGRAM))
endif
LDFLAGS := -m elf_x86_64 -z max-page-size=0x1000 -T kernel/linker.ld -nostdlib
USER_LDFLAGS := -m elf_x86_64 -z max-page-size=0x1000 -T userland/$(USER_PROGRAM)/linker.ld -nostdlib

ifeq ($(SAGAMI_RUN_USERMODE_TEST),1)
CXXFLAGS += -DSAGAMI_RUN_USERMODE_TEST=1
endif
ifeq ($(SAGAMI_RUN_INIT_ELF),1)
CXXFLAGS += -DSAGAMI_RUN_INIT_ELF=1
endif

OBJS := \
	$(BUILD_DIR)/boot.o \
	$(BUILD_DIR)/gdt_load.o \
	$(BUILD_DIR)/interrupts.o \
	$(BUILD_DIR)/syscall.o \
	$(BUILD_DIR)/user_mode.o \
	$(BUILD_DIR)/user_test.o \
	$(BUILD_DIR)/Acpi.o \
	$(BUILD_DIR)/Apic.o \
	$(BUILD_DIR)/Audio.o \
	$(BUILD_DIR)/Bga.o \
	$(BUILD_DIR)/main.o \
	$(BUILD_DIR)/BootInfo.o \
	$(GENERATED_CURSOR_OBJ) \
	$(GENERATED_WALLPAPER_OBJ) \
	$(BUILD_DIR)/Desktop.o \
	$(BUILD_DIR)/DesktopLoop.o \
	$(BUILD_DIR)/DirtyRegion.o \
	$(BUILD_DIR)/DisplayDevice.o \
	$(BUILD_DIR)/File.o \
	$(BUILD_DIR)/Framebuffer.o \
	$(BUILD_DIR)/Font.o \
	$(GENERATED_FONT_OBJ) \
	$(BUILD_DIR)/Gdt.o \
	$(BUILD_DIR)/Hardware.o \
	$(BUILD_DIR)/Idt.o \
	$(BUILD_DIR)/InitProcess.o \
	$(BUILD_DIR)/InputQueue.o \
	$(BUILD_DIR)/InputDevice.o \
	$(BUILD_DIR)/MemoryObject.o \
	$(BUILD_DIR)/Network.o \
	$(BUILD_DIR)/Pic.o \
	$(BUILD_DIR)/Pci.o \
	$(BUILD_DIR)/Paging.o \
	$(BUILD_DIR)/PhysicalMemory.o \
	$(BUILD_DIR)/Pit.o \
	$(BUILD_DIR)/Rtc.o \
	$(BUILD_DIR)/Ps2Controller.o \
	$(BUILD_DIR)/Ps2Input.o \
	$(BUILD_DIR)/Ps2Keyboard.o \
	$(BUILD_DIR)/Ps2Mouse.o \
	$(BUILD_DIR)/Serial.o \
	$(BUILD_DIR)/Socket.o \
	$(BUILD_DIR)/Syscall.o \
	$(BUILD_DIR)/UserAccess.o \
	$(BUILD_DIR)/ElfLoader.o \
	$(BUILD_DIR)/UserProcess.o \
	$(BUILD_DIR)/UserMode.o \
	$(BUILD_DIR)/UserModeTest.o \
	$(BUILD_DIR)/Scheduler.o \
	$(BUILD_DIR)/Memory.o \
	$(BUILD_DIR)/VideoDriver.o \
	$(BUILD_DIR)/VboxGuest.o \
	$(BUILD_DIR)/VmwareGuest.o \
	$(BUILD_DIR)/UsbHci.o \
	$(BUILD_DIR)/Vfs.o \
	$(BUILD_DIR)/Ata.o \
	$(BUILD_DIR)/Fat32.o \
	$(INIT_ELF_OBJ) \
	$(BUILD_DIR)/VgaText.o

.PHONY: all iso run-qemu run-qemu-uefi clean FORCE

all: $(KERNEL)

iso: $(ISO)

run-qemu: $(ISO)
	qemu-system-x86_64 -cdrom $(ISO) -m 1G -netdev user,id=net0 -device e1000,netdev=net0 -serial stdio

run-qemu-uefi: $(ISO)
	qemu-system-x86_64 -bios /usr/share/OVMF/OVMF_CODE.fd -cdrom $(ISO) -m 1G -netdev user,id=net0 -device e1000,netdev=net0 -serial stdio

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

$(GENERATED_FONT_HPP) $(GENERATED_FONT_CPP): $(FONTGEN) $(FONT_FILE) | build/generated/sagami/kernel/generated
	$(FONTGEN) $(FONT_FILE) $(GENERATED_FONT_HPP) $(GENERATED_FONT_CPP)

$(GENERATED_CURSOR_CPP): $(CURSORGEN) cursors/Normal\ Select.cur cursors/Busy.cur cursors/Working\ In\ Background.cur cursors/Move.cur cursors/Horizontal\ Resize.cur cursors/Vertical\ Resize.cur cursors/Diagonal\ Resize\ 1.cur cursors/Diagonal\ Resize\ 2.cur | build/generated/sagami/kernel/generated
	$(CURSORGEN) $(GENERATED_CURSOR_CPP)

$(GENERATED_WALLPAPER_HPP) $(GENERATED_WALLPAPER_CPP): $(WALLPAPERGEN) $(WALLPAPER_FILE) | build/generated/sagami/kernel/generated
	$(WALLPAPERGEN) $(WALLPAPER_FILE) $(GENERATED_WALLPAPER_HPP) $(GENERATED_WALLPAPER_CPP)

$(USERLAND_BUILD_DIR):
	mkdir -p $(USERLAND_BUILD_DIR)

$(BUILD_DIR)/boot.o: kernel/arch/x86/boot.S | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/gdt_load.o: kernel/arch/x86/gdt_load.S | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/interrupts.o: kernel/arch/x86/interrupts.S | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/syscall.o: kernel/arch/x86/syscall.S | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/user_mode.o: kernel/arch/x86/user_mode.S | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/user_test.o: kernel/arch/x86/user_test.S | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/Acpi.o: kernel/src/Acpi.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Apic.o: kernel/src/Apic.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Audio.o: kernel/modules/Audio.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Bga.o: kernel/drivers/Video/Bga.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/main.o: kernel/src/main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/BootInfo.o: kernel/src/BootInfo.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/DesktopLoop.o: kernel/src/DesktopLoop.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/DirtyRegion.o: kernel/src/DirtyRegion.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Desktop.o: kernel/src/Desktop.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/DisplayDevice.o: kernel/src/DisplayDevice.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/File.o: kernel/src/File.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/VgaText.o: kernel/src/VgaText.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Framebuffer.o: kernel/src/Framebuffer.cpp $(GENERATED_WALLPAPER_HPP) FORCE | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Font.o: kernel/src/Font.cpp $(GENERATED_FONT_HPP) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(GENERATED_FONT_OBJ): $(GENERATED_FONT_CPP) $(GENERATED_FONT_HPP) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $(GENERATED_FONT_CPP) -o $@

$(GENERATED_CURSOR_OBJ): $(GENERATED_CURSOR_CPP) kernel/include/sagami/kernel/Cursor.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $(GENERATED_CURSOR_CPP) -o $@

$(GENERATED_WALLPAPER_OBJ): $(GENERATED_WALLPAPER_CPP) $(GENERATED_WALLPAPER_HPP) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $(GENERATED_WALLPAPER_CPP) -o $@

$(BUILD_DIR)/Gdt.o: kernel/src/Gdt.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Hardware.o: kernel/src/Hardware.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Idt.o: kernel/src/Idt.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/InitProcess.o: kernel/src/InitProcess.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/InputQueue.o: kernel/src/InputQueue.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/InputDevice.o: kernel/src/InputDevice.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/MemoryObject.o: kernel/src/MemoryObject.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Network.o: kernel/drivers/Network/Network.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Pic.o: kernel/src/Pic.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Pci.o: kernel/src/Pci.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Paging.o: kernel/src/Paging.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/PhysicalMemory.o: kernel/src/PhysicalMemory.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Pit.o: kernel/src/Pit.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Rtc.o: kernel/src/Rtc.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Ps2Controller.o: kernel/drivers/Input/Ps2Controller.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Ps2Input.o: kernel/drivers/Input/Ps2Input.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Ps2Keyboard.o: kernel/drivers/Input/Ps2Keyboard.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Ps2Mouse.o: kernel/drivers/Input/Ps2Mouse.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Serial.o: kernel/src/Serial.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Socket.o: kernel/drivers/Network/Socket.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Syscall.o: kernel/src/Syscall.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/UserAccess.o: kernel/src/UserAccess.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/ElfLoader.o: kernel/src/ElfLoader.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/UserProcess.o: kernel/src/UserProcess.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/UserMode.o: kernel/src/UserMode.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/UserModeTest.o: kernel/src/UserModeTest.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Vfs.o: kernel/src/Vfs.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Memory.o: kernel/src/Memory.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Ata.o: kernel/drivers/Storage/Ata.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Fat32.o: kernel/drivers/Storage/Fat32.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/VideoDriver.o: kernel/src/VideoDriver.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/UsbHci.o: kernel/src/UsbHci.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/VboxGuest.o: kernel/modules/VboxGuest.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/VmwareGuest.o: kernel/modules/VmwareGuest.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/Scheduler.o: kernel/src/Scheduler.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(USERLAND_BUILD_DIR)/start.o: userland/lib/start.S | $(USERLAND_BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(USERLAND_BUILD_DIR)/main.o: $(USER_MAIN_DEPS) | $(USERLAND_BUILD_DIR)
	$(CC) $(CFLAGS) -Iuserland/lib -c $(USER_MAIN_SOURCE) -o $@

$(INIT_ELF): $(USERLAND_BUILD_DIR)/start.o $(USERLAND_BUILD_DIR)/main.o $(USER_LINKER_SCRIPT) Makefile
	ld -m elf_x86_64 -z max-page-size=0x1000 -T $(USER_LINKER_SCRIPT) -nostdlib $(USERLAND_BUILD_DIR)/start.o $(USERLAND_BUILD_DIR)/main.o -o $@

$(INIT_ELF_OBJ): $(INIT_ELF) | $(BUILD_DIR)
	$(OBJCOPY) -I binary -O elf64-x86-64 -B i386:x86-64 $(INIT_ELF) $@
	$(OBJCOPY) \
		--rename-section .data=.init_elf,alloc,load,readonly,data,contents \
		--redefine-sym _binary_build_userland_$(USER_PROGRAM)_$(USER_PROGRAM)_elf_start=sagami_init_elf_start \
		--redefine-sym _binary_build_userland_$(USER_PROGRAM)_$(USER_PROGRAM)_elf_end=sagami_init_elf_end \
		--redefine-sym _binary_build_userland_$(USER_PROGRAM)_$(USER_PROGRAM)_elf_size=sagami_init_elf_size \
		$@


$(KERNEL): $(OBJS)
	ld $(LDFLAGS) $(OBJS) -o $(KERNEL)
	@if command -v grub-file >/dev/null 2>&1; then grub-file --is-x86-multiboot2 $(KERNEL); fi

$(ISO): $(KERNEL) grub/grub.cfg
	@if [ ! -d "/usr/lib/grub/x86_64-efi" ]; then \
		echo "Warning: /usr/lib/grub/x86_64-efi not found. UEFI boot will not be supported in the generated ISO."; \
		echo "To support UEFI, please install grub-efi-amd64-bin: sudo apt install -y grub-efi-amd64-bin"; \
	fi
	mkdir -p $(ISO_DIR)/boot/grub
	cp $(KERNEL) $(ISO_DIR)/boot/sagami-os.elf
	cp grub/grub.cfg $(ISO_DIR)/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) $(ISO_DIR)

clean:
	rm -rf build/kernel build/userland build/sagami-os.iso build/fontgen build/cursorgen build/wallpapergen build/generated