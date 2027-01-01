# Native MSStyles themes

SagamiOS can load a real Windows visual style (`.msstyles`,
selected directly or through a `.theme` file) and apply it to
the actual Win32 windows it runs: the non-client frame,
caption buttons, built-in controls, UxTheme callers such as
Explorer's taskbar and start menu, and the Win32 desktop
background. It is not a preview: the same canvas and
compositor that draw every Win32 window draw the theme parts.

No Microsoft theme assets are bundled or redistributed. Supply
your own `.msstyles`/`.theme` files from a licensed Windows
installation, for example on a FAT32 disk image attached as
the primary ATA disk (mounted at `/disk`):

```bash
# host: build a disk image with your theme files
dd if=/dev/zero of=theme-disk.img bs=1M count=64
mkfs.vfat -F 32 theme-disk.img
mmd -i theme-disk.img ::/themes ::/themes/aero
mcopy -i theme-disk.img aero.theme ::/themes/
mcopy -i theme-disk.img aero.msstyles ::/themes/aero/
```

```text
theme /disk/themes/aero.theme
win32
```

`theme` with no argument shows the current selection,
`theme none` clears it. A `.msstyles` path can be selected
directly. The selection applies to the next Win32 program run
(the runtime heap resets between runs) and stays selected for
later runs in the same terminal session. Existing top-level
windows receive `WM_THEMECHANGED` and are invalidated when
the theme is applied; `SetWindowTheme` posts the same message
as before.

## What is applied

- **Window frame**: `Window` caption (part 1), frame
  left/right/bottom (7/8/9) and minimize/maximize/restore/
  close buttons (15/17/19/18, with glyph images) over the
  Aero glass, so the blurred backdrop still shows through
  translucent pixels. Button geometry and hit testing are
  unchanged (28/28/45 px, 19 px tall). The `.theme`
  `ColorizationColor` tints the glass when `Transparency=1`.
- **Built-in controls**: push button, checkbox, radio and
  edit frame draw their `Button`/`Edit` parts in
  normal/hot/pressed/disabled/defaulted/checked/focused
  states.
- **UxTheme**: `DrawThemeBackground` draws the real part
  (9-slice `TMT_SIZINGMARGINS`, state frame from
  `TMT_IMAGECOUNT`, sizing type honoured). This is the path
  Explorer's taskbar, task buttons and start menu use.
  `GetThemeColor/Int/Bool/EnumValue/Margins/Metric/PartSize`,
  `IsThemePartDefined`,
  `IsThemeBackgroundPartiallyTransparent`, `GetThemeBitmap`
  and `GetCurrentThemeName` answer from the loaded records.
  `DwmGetColorizationColor` returns the `.theme`
  colorization colour.
- **Desktop background**: the `.theme` wallpaper when it
  resolves to a local BMP/PNG file; otherwise a deep shade
  of the colorization colour. A JPEG wallpaper (the stock
  `img0.jpg`) is reported as not decodable instead of being
  faked.
- **Minimized-window taskbar strip**: `TaskBar` background
  and `TaskBand2` button parts.
- **Fallback**: any part the theme does not define keeps the
  standard flat/Aero drawing. A theme that fails to parse
  leaves the standard drawing in place and says so on the
  terminal.

## Format notes

Verified against a real Windows 7 `aero.msstyles` supplied
for local testing:

- Resources: `IMAGE #<id>` (PNG), `CMAP` (UTF-16 class-name
  table; the index is the class id), `VARIANT NORMAL` (the
  property records).
- A record is a 32-byte header of little-endian words
  `{property, type, class, part, state, value_or_id,
  reserved, value_size}` followed by the value padded to an
  8-byte boundary, except filename/font records (types
  206/210) whose value is the header's fifth word — for
  `TMT_IMAGEFILE`/`TMT_GLYPHIMAGEFILE` that word is the
  `IMAGE` resource id. Walking the 5,140 records of the
  test file this way lands exactly on EOF, and the mapping
  matches known parts (Button part 1 → 6-frame push button,
  margins 6,6,5,5; TaskBand2 part 6 → taskbar button face;
  Window parts → caption/frame/buttons).
- State frames stack vertically in the part image;
  `TMT_IMAGECOUNT` says how many, and DrawTheme state N
  selects frame N−1. `TMT_SIZINGMARGINS` values are
  `{left, right, top, bottom}`.

The freestanding engine is
`userland/apps/terminal/win32_msstyles.h` (PE resources,
PNG/BMP decoding ported from `tools/msstyles/`, record
lookup, 9-slice drawing, `.theme` INI). The host tool in
`tools/msstyles/` remains the inspector/preview renderer.

## Limits

- Only the `NORMAL` variant is drawn; `ColorStyle`/`Size`
  are reported by `GetCurrentThemeName` but alternate
  variants are not selected yet.
- JPEG wallpapers are not decoded (BMP/PNG only).
- The native SagamiOS desktop (kernel) is not themed; the
  theme applies to the Win32 desktop surface and windows.
  Explorer's own Progman desktop, when it is generated,
  paints through the same UxTheme path.
- Font settings are read from the `.theme` file when present
  as text and reported through `GetThemeFont`; text still
  renders with the runtime font.
- GPU acceleration: part drawing goes through the existing
  compositor surface/blend path; there is no separate GPU
  theme path to switch to yet.

## Verification

```bash
scripts/verify-win32-qemu.py --tests msstyles_theme_test \
    --disk /tmp/theme-disk.img \
    --pre "theme /disk/themes/aero.theme"
```

The test checks `GetCurrentThemeName`, Button part
properties, draws real parts in four states plus a taskbar
background, receives `WM_THEMECHANGED`, and moves/resizes
its themed window. Screenshots are QEMU screendumps.

Verified in QEMU with a real Windows 7 `aero.msstyles`
supplied locally on a FAT32 disk (not bundled):
`msstyles_theme_test: PASS (exit code 0)` and
`coop_thread_test: PASS (exit code 0)`. The captured frame
shows the themed caption and caption buttons, built-in
themed button/checkbox/edit controls, Button parts in four
states, a TaskBar part, `WM_THEMECHANGED` received, and the
window after a move/resize. The real Windows 7 Explorer in
shell mode loads the same theme
(`classes=257 images=600 records=5140`), opens
`TaskBar2Composited::TaskBar`, and paints its taskbar band
and clock; its Progman desktop and Cabinet file manager are
still not created (see `docs/explorer-compatibility.md`).
