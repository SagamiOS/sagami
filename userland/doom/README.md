# DOOM on SagamiOS (doomgeneric port)

Platform layer + minimal libc shim that lets
[doomgeneric](https://github.com/ozkl/doomgeneric) run as a SagamiOS
userland program. The doomgeneric sources themselves are **not** in
this repository; they are fetched at build time (see Licensing).

**Status: runs on SagamiOS in QEMU** in a desktop window, with
keyboard input, SFX and MUS music through `/dev/dsp`, and
config/savegame persistence within the limits described below.
Verified with Freedoom Phase 1 reaching gameplay (boot module WAD,
`/doom.wad` VFS file, `clock_ms` syscall). The sound, mouse and
persistence paths added after that run are host-tested and compile
clean, but still need a QEMU run to confirm on the real kernel.

## Layout

```
userland/doom/
  fetch-doomgeneric.sh      pinned-commit fetch into build/doomgeneric/
  Makefile                  standalone build -> build/userland/doom/doom.elf
  linker.ld                 ELF at 0x40000000, same base as other userland
  platform/
    doomgeneric_sagami.c    DG_* functions + main(), WAD preload,
                            persistence hook, frame pacing
    input_sagami.c/.h       key/mouse translation state machine
                            (pure logic, host-tested)
    sound_sagami.c          DG_sound_module / DG_music_module,
                            /dev/dsp output pacing
    mixer_sagami.c/.h       SFX mixer (resample + pan, host-tested)
    mus_sagami.c/.h         MUS parser + oscillator synth (host-tested)
  shim/
    include/                stdio/stdlib/string/ctype/math/errno/assert/
                            unistd/fcntl/strings/signal/sys/{stat,types,time}
                            + empty SDL_mixer.h stub (see Sound)
    libc.c                  malloc arena, string/ctype, math, env,
                            signal/atexit, misc
    stdio.c                 FILE layer over preloaded + in-memory
                            files, printf/scanf families, persist hook
    sagami_libc.h           platform <-> shim interface
  tests/                    host-side shim + platform tests
```

## Build

```sh
cd userland/doom
./fetch-doomgeneric.sh   # once; needs network and git
make                     # -> build/userland/doom/doom.elf
./tests/run-host-test.sh # shim + input/mixer/MUS host tests
```

The top-level `Makefile` is wired up: `USER_PROGRAM=doom` delegates
to this directory's Makefile and reuses the existing
objcopy-into-`.init_elf` rule. `DOOM_WAD=/path/to.wad` places the
WAD in the ISO and adds a GRUB entry passing it as a module.

Note the embedded-init mechanism means the DOOM ELF ends up inside
the kernel binary. That is fine technically (the 40 MiB heap arena
is `.bss`, so it costs no file size), but see the licensing note
about distributing that combined binary.

## Licensing

- doomgeneric is **GPL-2.0-or-later** (id Software's DOOM source,
  via Chocolate Doom). This repository is Apache-2.0.
- The doomgeneric sources are therefore **not vendored** here.
  `fetch-doomgeneric.sh` clones them at a pinned commit
  (`e257a09527062bfb986b6e5e0780839b6cbd5b71`) into
  `build/doomgeneric/`, which the existing top-level `.gitignore`
  already covers (`/build/`). Reasons, beyond size (~2.2 MB, ~87
  files, ~73k lines): the Apache-2.0 tree stays clean of GPL code,
  the exact upstream revision is reproducible from the pin, and
  opting into DOOM is an explicit act by whoever builds it.
  Downside: building DOOM needs network once, and upstream fixes
  require bumping the pin deliberately.
- The code in this directory (platform layer + shim) is original and
  Apache-2.0 like the rest of the repository. It only calls
  doomgeneric's public `DG_*` interface and its sound/music module
  interface (`i_sound.h`).
- **Distribution caveat:** a kernel/ISO image with the DOOM ELF
  embedded is a combined work containing GPL code. If such an image
  is ever distributed, GPL-2.0 obligations apply to it (source
  availability for the DOOM parts, license text, etc.). Building and
  running it locally has no such obligation. This is a project-level
  decision to make before any release that includes DOOM; the fetch
  script prints the license location when it runs.
- No WAD is bundled, ever. Commercial IWADs are not redistributable.
  Freedoom is freely licensed (BSD-style) but ~28 MiB, so it is also
  left for the user to supply.

## Supplying a WAD

The program opens exactly one path: **`/doom.wad`**. Any IWAD works
(shareware `doom1.wad`, `doom.wad`, `doom2.wad`, Freedoom's
`freedoom1.wad`/`freedoom2.wad`, ...); rename or present it as
`/doom.wad`. Delivery is a Multiboot2 module (the top-level build
does this with `DOOM_WAD=...`):

```
menuentry "SagamiOS (DOOM)" {
    multiboot2 /boot/sagami-os.elf
    module2 /boot/doom.wad doom.wad
    boot
}
```

At startup the platform layer stats `/doom.wad`, reads it fully
into RAM in 4096-byte chunks, and registers it with the shim;
DOOM's `fseek`/`fread` random access then hits memory, so no
`lseek` syscall is needed for the WAD itself.

## Memory budget (66 MiB user window)

| Region | Size |
| --- | --- |
| ELF text+rodata+data | ~0.55 MiB |
| Heap arena (`.bss`, `shim/libc.c`) | 40 MiB |
| — preloaded WAD | 4.2 MiB (shareware) / ~15 MiB (DOOM II) / ~28 MiB (Freedoom) |
| — DOOM zone heap | 6 MiB (upstream default) |
| — `DG_ScreenBuffer` 640x400x4 | ~1 MiB |
| Display backbuffer at `0x43000000` | 640x400x4 = ~1 MiB (native frame, windowed) |

Frames are submitted with the window-frame display command and
composited by the desktop inside the DOOM window; the frontbuffer
is never mapped into user space. Stack is the usual 4 pages.

## Controls

Arrows move/turn, A/D strafe (seeded via `default.cfg` unless a
restored config already binds strafe), Space use, comma/period
strafe, Esc menu, Enter confirm, 1-7 weapons (shifted digits too).
Tab, Shift (run), Ctrl (fire), Alt (strafe modifier), F1-F12,
CapsLock and Home/End/PgUp/PgDn/Ins/Del are mapped and take effect
as soon as the kernel reports those keys (see Kernel work left).

Input records are the kernel's 24-byte `UserInputEvent`
(type/code/value/dx/dy/buttons). `value` 1 = press, 0 = release,
2 = repeat are all handled; until the kernel reports releases, a
release is synthesised 180 ms after the last press/repeat **per
key**, and synthesis stops for a key once it produces a real
release. Left/right modifiers and shifted/unshifted spellings of a
key are reference-counted so they cannot stick or drop early.

Mouse: pointer records become DOOM `ev_mouse` events (buttons
1=left/fire, 2=right/strafe, 4=middle by default; motion scaled
x4/x2, dy negated to DOOM's forward-positive convention). Wheel
steps, if the kernel ever reports them in the pointer record's
`value` field, become next/previous-weapon key taps. The desktop
loop does not route pointer events to the focused client yet, so
this is dormant until it does.

## Sound

Built with `-DFEATURE_SOUND`; `platform/sound_sagami.c` provides
the `DG_sound_module`/`DG_music_module` that `i_sound.c` then
expects, so upstream sources stay unmodified (the empty
`shim/include/SDL_mixer.h` satisfies its include; no SDL is used).

- Output is s16 stereo 48 kHz to `/dev/dsp`, written in chunks of
  at most 4096 bytes (the syscall cap). `sagami_poll()` on the dsp
  fd reports writable bytes in the kernel's 16 KiB ring and paces
  generation; when nothing is playing, nothing is written and the
  ring drains. Audio is also pumped from `DG_SleepMs` so it does
  not depend on the tic rate alone. If `/dev/dsp` cannot be opened,
  initialisation reports failure and DOOM runs silent.
- SFX: DMX lumps (u16 format 3, rate, length, unsigned 8-bit
  samples) are resampled linearly to 48 kHz and mixed on 16
  channels with volume and stereo separation.
- Music: MUS lumps are parsed and synthesised with simple
  oscillator voices (waveform by instrument family, noise bursts
  for percussion; volume/pan/expression/pitch-bend/sustain
  honoured). This is deliberately not an OPL emulation — melody
  and rhythm are right, timbre is approximate. Non-MUS music lumps
  are rejected at registration with a console message.

## Persistence

`default.cfg`, `chocolate-doom.cfg` and `doomsav0.dsg` …
`doomsav5.dsg` are written through the shim's in-memory registry;
on close/flush (and at exit) the platform hook stores them to the
ramfs as `/tmp/doom-<name>` when they fit its 4096-byte per-file
cap, and loads them back at startup. Config fits; savegames
usually exceed 4 KiB and are then kept in memory only, with a
console message saying so — nothing pretends to have saved.
Ramfs contents survive a DOOM restart, not a reboot.

A copy placed on the FAT32 disk as `/disk/<name>` is also loaded
at startup (read-only there). The kernel caps `/disk` reads at
2047 bytes; a short read against the statted size is detected,
reported, and the file ignored rather than silently truncated.
Durable savegames need kernel work (below).

## Kernel work left

Done since the first port: boot module as `/doom.wad`, `clock_ms`
(syscall 23), real `sleep`, windowed frame submission, `/dev/dsp`,
writable ramfs at `/tmp`. Still open, in priority order:

1. **Key release + modifier/function keys.** `/dev/input/event0`
   reports presses only (`value` always 1); Shift/Ctrl/Alt/Tab/
   F1-F12/Home/End/PgUp/PgDn/Ins/Del have no `Key` values.
   `Ps2Keyboard` should return releases (or a press/release flag),
   those keys should be appended to the enum (userland already
   maps the proposed append-only values 105-130: Tab, L/R Shift,
   L/R Ctrl, L/R Alt, F1-F12, CapsLock, Home, End, PgUp, PgDn,
   Ins, Del), and `InputDevice.cpp` should fill `value` with
   1=press / 0=release (2=repeat also understood). The synthetic
   release then disables itself per key.
2. **Mouse routing.** `DesktopLoop` handles pointer events itself
   and never queues them to the focused client. When the client
   window is focused (and ideally pointer-captured), pointer
   records should also go to `userInputQueue()`, with the wheel
   delta in `value` if available.
3. **Durable storage for saves.** FAT32 write support, or a larger
   ramfs file cap, would let savegames persist. A general
   `lseek` syscall would also help future ports avoid preloading.

## Verified / not verified

Verified on the host:

- Full compile + link of doomgeneric + platform + shim with
  `FEATURE_SOUND`: `doom.elf` text ~452 KiB, data ~81 KiB,
  bss ~42 MiB (40 MiB arena). No warnings in this directory's
  code; upstream doomgeneric and `userland/lib/sagami_graphics.h`
  warnings are pre-existing.
- Host tests (`tests/run-host-test.sh`): shim printf/scanf,
  preload and memfile round-trips, malloc, math (incl.
  log/exp/pow), env/signal/strerror, virtual dirs, persist hook;
  input press/release/repeat/synthetic-release/refcount/mouse;
  mixer pan/resample/deactivation; MUS note render, release tail,
  score end and looping. All pass.
- Earlier QEMU run: windowed gameplay with Freedoom Phase 1,
  keyboard input, boot-module WAD.

Not verified:

- Sound/music, mouse, and persistence on the real kernel (needs a
  QEMU run; mouse additionally needs kernel item 2, real key
  release needs item 1).
- Audible quality/latency of the `/dev/dsp` path, stack headroom
  on the 4-page stack with the synth running, frame rate.
