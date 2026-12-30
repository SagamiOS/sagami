# Standalone build for the DOOM userland program.
#
# This is deliberately not wired into the top-level Makefile yet: that
# Makefile builds exactly one main.c per USER_PROGRAM, while DOOM is
# ~90 translation units. Until it learns multi-object user programs,
# build here and embed the resulting ELF the same way the top-level
# build embeds build/userland/<program>/<program>.elf (objcopy into
# .init_elf). See README.md for the integration notes.
#
#   ./fetch-doomgeneric.sh   # once, needs network
#   make                     # -> build/userland/doom/doom.elf

REPO_ROOT := $(abspath $(CURDIR)/../..)
DOOM_SRC := $(REPO_ROOT)/build/doomgeneric/doomgeneric
BUILD_DIR := $(REPO_ROOT)/build/userland/doom

CC ?= gcc
AS := gcc

# Same freestanding flags as the top-level userland build, plus the
# shim headers ahead of any system headers and doomgeneric's defines.
# FEATURE_SOUND is enabled: platform/sound_sagami.c provides the
# DG_sound_module/DG_music_module that i_sound.c then expects,
# feeding /dev/dsp. FEATURE_MULTIPLAYER stays off.
CFLAGS := -m64 -mcmodel=large -mno-red-zone -O2 -std=c11 \
	-ffreestanding -fno-stack-protector -fno-pic -fno-pie -nostdlib \
	-fno-builtin -Wall -Wextra \
	-DNORMALUNIX -DLINUX -DFEATURE_SOUND \
	-Ishim/include -I$(DOOM_SRC) -I$(REPO_ROOT)/userland/lib -Ishim
ASFLAGS := -m64 -mcmodel=large -mno-red-zone -ffreestanding -fno-pic -fno-pie

# Source list mirrors doomgeneric's own Makefile (SRC_DOOM) with the
# platform file swapped for doomgeneric_sagami.c.
DOOM_SOURCES := dummy.c am_map.c doomdef.c doomstat.c dstrings.c \
	d_event.c d_items.c d_iwad.c d_loop.c d_main.c d_mode.c d_net.c \
	f_finale.c f_wipe.c g_game.c hu_lib.c hu_stuff.c info.c \
	i_cdmus.c i_endoom.c i_joystick.c i_scale.c i_sound.c \
	i_system.c i_timer.c memio.c m_argv.c m_bbox.c m_cheat.c \
	m_config.c m_controls.c m_fixed.c m_menu.c m_misc.c m_random.c \
	p_ceilng.c p_doors.c p_enemy.c p_floor.c p_inter.c p_lights.c \
	p_map.c p_maputl.c p_mobj.c p_plats.c p_pspr.c p_saveg.c \
	p_setup.c p_sight.c p_spec.c p_switch.c p_telept.c p_tick.c \
	p_user.c r_bsp.c r_data.c r_draw.c r_main.c r_plane.c r_segs.c \
	r_sky.c r_things.c sha1.c sounds.c statdump.c st_lib.c \
	st_stuff.c s_sound.c tables.c v_video.c wi_stuff.c \
	w_checksum.c w_file.c w_main.c w_wad.c z_zone.c w_file_stdc.c \
	i_input.c i_video.c doomgeneric.c

DOOM_OBJECTS := $(addprefix $(BUILD_DIR)/,$(DOOM_SOURCES:.c=.o))
LOCAL_OBJECTS := $(BUILD_DIR)/doomgeneric_sagami.o \
	$(BUILD_DIR)/input_sagami.o $(BUILD_DIR)/sound_sagami.o \
	$(BUILD_DIR)/mixer_sagami.o $(BUILD_DIR)/mus_sagami.o \
	$(BUILD_DIR)/libc.o $(BUILD_DIR)/stdio.o $(BUILD_DIR)/start.o

.PHONY: all clean check-sources
all: $(BUILD_DIR)/doom.elf

# Rebuild everything when flags in this file change (object rules do
# not track header/flag changes otherwise).
$(DOOM_OBJECTS) $(LOCAL_OBJECTS): Makefile

check-sources:
	@test -f "$(DOOM_SRC)/doomgeneric.h" || { \
		echo "doomgeneric sources not found in $(DOOM_SRC)"; \
		echo "Run ./fetch-doomgeneric.sh first (needs network)."; \
		exit 1; }

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: $(DOOM_SRC)/%.c | $(BUILD_DIR) check-sources
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/doomgeneric_sagami.o: platform/doomgeneric_sagami.c platform/input_sagami.h | $(BUILD_DIR) check-sources
	$(CC) $(CFLAGS) -Iplatform -c $< -o $@

$(BUILD_DIR)/input_sagami.o: platform/input_sagami.c platform/input_sagami.h | $(BUILD_DIR) check-sources
	$(CC) $(CFLAGS) -Iplatform -c $< -o $@

$(BUILD_DIR)/sound_sagami.o: platform/sound_sagami.c platform/mixer_sagami.h platform/mus_sagami.h | $(BUILD_DIR) check-sources
	$(CC) $(CFLAGS) -Iplatform -c $< -o $@

$(BUILD_DIR)/mixer_sagami.o: platform/mixer_sagami.c platform/mixer_sagami.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Iplatform -c $< -o $@

$(BUILD_DIR)/mus_sagami.o: platform/mus_sagami.c platform/mus_sagami.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Iplatform -c $< -o $@

$(BUILD_DIR)/libc.o: shim/libc.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/stdio.o: shim/stdio.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/start.o: $(REPO_ROOT)/userland/lib/start.S | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/doom.elf: $(DOOM_OBJECTS) $(LOCAL_OBJECTS) linker.ld
	ld -m elf_x86_64 -z max-page-size=0x1000 -z noexecstack \
		-T linker.ld -nostdlib \
		$(BUILD_DIR)/start.o \
		$(filter-out $(BUILD_DIR)/start.o,$(LOCAL_OBJECTS)) \
		$(DOOM_OBJECTS) -o $@
	@echo "Built $@"
	@size $@ 2>/dev/null || true

clean:
	rm -rf $(BUILD_DIR)
