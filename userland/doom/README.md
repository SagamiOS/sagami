# DOOM on SagamiOS (doomgeneric port)

Platform layer + minimal libc shim that lets
[doomgeneric](https://github.com/ozkl/doomgeneric) run as a SagamiOS
userland program. The doomgeneric sources themselves are **not** in
this repository; they are fetched at build time (see Licensing).

**Status: runs on SagamiOS in QEMU.** Verified with Freedoom Phase 1
reaching gameplay (boot module WAD, `/doom.wad` VFS file, clock_ms
syscall). Sound, key-release events and save persistence remain
open (K3/K5/K6 below).

## Layout

```
userland/doom/
  fetch-doomgeneric.sh      pinned-commit fetch into build/doomgeneric/
  Makefile                  standalone build -> build/userland/doom/doom.elf
  linker.ld                 ELF at 0x40000000, same base as other userland
  platform/
    doomgeneric_sagami.c    DG_Init/DG_DrawFrame/DG_SleepMs/DG_GetTicksMs/
                            DG_GetKey/DG_SetWindowTitle + main()
  shim/
    include/                stdio/stdlib/string/ctype/math/errno/assert/
                            unistd/fcntl/strings/signal/sys/{stat,types,time}
    libc.c                  malloc arena, string/ctype, math, misc stubs
    stdio.c                 FILE layer, printf/scanf families
    sagami_libc.h           platform <-> shim interface
  tests/                    host-side shim smoke test
```

## Build

```sh
cd userland/doom
./fetch-doomgeneric.sh   # once; needs network and git
make                     # -> build/userland/doom/doom.elf (~595 KiB file)
./tests/run-host-test.sh # optional shim smoke test on the host
```

The top-level `Makefile` is wired up: `USER_PROGRAM=doom` delegates
to this directory's Makefile and reuses the existing
objcopy-into-`.init_elf` rule. `DOOM_WAD=/path/to.wad` places the
WAD in the ISO and adds a GRUB entry passing it as a module.

Note the embedded-init mechanism means the DOOM ELF ends up inside
the kernel binary. That is fine technically (the ELF file is ~595 KiB;
the 40 MiB heap arena is `.bss`, so it costs no file size), but see
the licensing note about distributing that combined binary.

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
  doomgeneric's public `DG_*` interface.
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
`/doom.wad`. The intended delivery is a Multiboot2 module:

```
menuentry "SagamiOS (DOOM)" {
    multiboot2 /boot/sagami-os.elf
    module2 /boot/doom.wad doom.wad
    boot
}
```

with the WAD file placed in the ISO by whoever builds it (or loaded
from disk later, once a real filesystem path exists). The kernel side
of this does not exist yet — see K1. At startup the platform layer
stats `/doom.wad`, reads it fully into RAM in 4096-byte chunks, and
registers it with the shim; DOOM's `fseek`/`fread` random access then
hits memory, so no `lseek` syscall is needed for the WAD itself.
Config and savegames go to an in-memory registry in the shim and can
be read back within the session, but vanish at exit.

## Memory budget (66 MiB user window)

| Region | Size |
| --- | --- |
| ELF text+rodata+data | ~0.55 MiB |
| Heap arena (`.bss`, `shim/libc.c`) | 40 MiB |
| — preloaded WAD | 4.2 MiB (shareware) / ~15 MiB (DOOM II) / ~28 MiB (Freedoom) |
| — DOOM zone heap | 6 MiB (upstream default) |
| — `DG_ScreenBuffer` 640x400x4 | ~1 MiB |
| Display backbuffer at `0x43000000` | 640x400x4 = ~1 MiB (native frame, windowed) |

ELF image ends at ~0x428C8000; the backbuffer mapping starts at
0x43000000 and the window ends at 0x44200000 (1 GiB+66 MiB). Frames
are submitted with the window-frame display command and composited
by the desktop inside the DOOM window; the frontbuffer is never
mapped into user space.
Stack is the usual 4 pages; DOOM's deepest call chains are the
renderer and `P_LoadThings`-style setup — unmeasured, watch for a
guard-page fault on first run.

## Controls (as mapped in the platform layer)

Arrows move/turn, A/D strafe (seeded via in-memory `default.cfg`),
Space use, Ctrl fire, Shift run, Alt strafe-modifier, comma/period
strafe, Esc menu, Enter confirm, 1-7 weapons, Tab map, F2-F12
save/load/quit etc. — the last four groups only once the kernel
reports those keys (K3). Mouse is not wired up: doomgeneric's input
path has no mouse hook, so turning is keyboard-only for now.

## Kernel changes needed

Nothing in `kernel/` or the top-level `Makefile` was changed for this
port. In priority order:

### K1. Expose the boot module as `/doom.wad` (required to start)

- Parse the Multiboot2 module tag (type 3: `mod_start`, `mod_end`,
  command line) — `BootInfo.cpp`/`PhysicalMemory.cpp` already walk
  tags, so this is one more case in each.
- **Reserve the module's physical range** in
  `initializePhysicalMemory` (`markReserved`, same pattern as the
  framebuffer tag). Without this the pages are marked available and
  will be handed out and overwritten.
- Publish it in the VFS as `/doom.wad`: a read-only `File` whose
  `read` copies from `mod_start + offset`, tracking a per-open
  offset. `vfsStat` must report the real size (the platform layer
  sizes its preload buffer from `sagami_stat`). Note the current
  `File` struct has no offset field and device files are shared
  singletons; the module file needs per-open state (a small pool of
  open instances, like `VirtualFileSlot`, or an offset in `File`).
- Also add `doom.wad` to the root directory listing for consistency.

### K2. Millisecond clock + real sleep (required for correct pacing)

Today userland can only read whole seconds (`system_info`) and
`sysSleep` ignores its argument and returns immediately. The
platform layer falls back to calibrating `rdtsc` against the
one-second uptime boundary (blocks ~1-2 s at startup, assumes an
invariant TSC) and busy-waits in `DG_SleepMs`. Proposed instead:

- New syscall **23 `clock_ms`**: returns monotonic milliseconds
  (`timerTicks() * 1000 / 120` at the current 120 Hz tick; ~8.3 ms
  resolution is enough for DOOM's 35 Hz tics). The platform layer
  already probes syscall 23 and prefers it when it succeeds.
- Make syscall 18 `sleep` actually sleep (block the task until the
  deadline; at minimum `hlt`-wait in the kernel). `DG_SleepMs`
  already calls it before busy-waiting the remainder.

### K3. Key release + modifier/function keys (required for playability)

`/dev/input/event0` currently reports presses only: `Ps2Keyboard`
drops releases, Shift/Ctrl/Alt/CapsLock are internal state, and
Tab/F1-F12/Home/End/PgUp/PgDn/Ins/Del have no `Key` values at all.
DOOM needs key-up events (movement/fire stop) and the modifiers.
The platform layer synthesises a release 180 ms after the last
press/repeat as a stopgap (PS/2 typematic repeat keeps held keys
alive), and disables that automatically once real releases appear.
Proper fix:

- `Ps2Keyboard::handleByte` returns release events too (or a
  press/release flag alongside `Key`), and Shift/Ctrl/Alt/Tab/F-keys
  become `Key` values. **Append** to the enum so existing ordinals
  do not move; the platform layer already maps the proposed
  append-only values 105-130 (Tab, L/R Shift, L/R Ctrl, L/R Alt,
  F1-F12, CapsLock, Home, End, PgUp, PgDn, Ins, Del) — adjust the
  table in `doomgeneric_sagami.c` if different values are chosen.
- `InputDevice.cpp` fills `value` with 1=press / 0=release instead
  of always 1.
- Longer term, a shared userland header for the event struct and key
  codes would remove the hand-mirrored table.

### K4. `lseek` syscall (not required for DOOM, useful generally)

The WAD is preloaded, so DOOM does not need it. A general
`lseek(fd, offset, whence)` (proposed number 24) plus per-open
offsets in `File`/`FileOps` would let future ports avoid preloading
and would make `/disk` (FAT32) files usable beyond the current
2048-byte virtual-file cap. Relatedly, the 4096-byte read/write cap
(`kMaxIoLength`) only costs preload time here (a 28 MiB WAD is
~7168 syscalls); raising it or looping in-kernel is a performance
nicety, not a blocker. Audio writes will want the same treatment.

### K5. Sound (deferred)

Built with upstream defaults, `FEATURE_SOUND` is off and DOOM is
silent. Turning it on means reviewing `i_sound.c`'s backend
expectations and writing a mixer that feeds `/dev/dsp`
(s16 stereo 48 kHz, 4096-byte write cap = ~21 ms per write).
Music (MIDI/OPL emulation) is a much larger step; SFX-only is the
realistic first target. Not started.

### K6. Persistence (deferred)

Savegames/config live in shim memory only. Persisting them needs a
writable filesystem path in the VFS (FAT32 write support or similar)
plus `open` flags actually being honoured (`vfsOpen` ignores flags
today).

## Verified / not verified

Verified on the host:

- `fetch-doomgeneric.sh` fetches the pinned commit.
- Full compile + link of doomgeneric (87 files) + platform + shim
  with the freestanding userland flags: `doom.elf`, text 430804,
  data 80536, bss 42218272 bytes; RW segment 0x2857320 bytes
  (under the loader's 64 MiB segment cap, ends below the backbuffer
  address). 114 warnings total: 110 in upstream doomgeneric sources,
  4 pre-existing int/pointer casts in `userland/lib/sagami_graphics.h`,
  none in the new platform/shim code.
- Shim host test (`tests/run-host-test.sh`): printf formats DOOM
  uses, sscanf/fscanf config shapes, preload `fseek`/`fread`,
  memfile write/read-back, malloc churn + 39 MiB allocation,
  sin/tan/atan accuracy. All pass.

Not verified:

- Running on SagamiOS at all (blocked on K1; also needs the
  top-level build integration above).
- Display flip path with a real framebuffer, input feel with
  synthetic releases, TSC calibration on real hardware/QEMU,
  4-page stack headroom, frame rate.
- Any WAD actually loading; Freedoom vs commercial IWAD behaviour.
