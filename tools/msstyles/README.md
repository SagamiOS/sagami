# msstyles-tool

Windows 7 visual style (`.msstyles`) and `.theme` parser/renderer.
Dependency-free C++17 (`msstyles.hpp` + `main.cpp`).

```bash
g++ -std=c++17 -O2 -Wall -Wextra -o msstyles-tool main.cpp
./msstyles-tool inspect aero.msstyles          # human-readable list
./msstyles-tool inspect aero.msstyles --json   # structured JSON
./msstyles-tool theme aero.theme               # .theme sections/keys
./msstyles-tool render aero.msstyles --image 101 --out part.ppm \
    --width 320 --height 120 --margins 8,8,8,8 \
    --frames 4 --frame 1 --blur 6 --opacity 255
python3 test_msstyles.py ./msstyles-tool       # synthetic fixture test
```

## What it does

- Walks the PE resource directory of a `.msstyles` file
  (type -> name/id -> language) and lists every resource:
  `IMAGE`, `STREAM`, `TEXT`, `COLOR`, `SIZE`, `MARGINS`, etc.
- Detects and decodes `IMAGE` payloads: PNG (own DEFLATE decoder,
  8-bit non-interlaced) and BMP/DIB (24/32bpp uncompressed).
- Parses `.theme` files and INI-like `TEXT` resources
  (UTF-16LE or ASCII) into sections/keys.
- Renders a part image with 9-slice `SIZINGMARGINS` stretching,
  vertical/horizontal state frames (Normal/Hot/Pressed/Disabled
  strips, selected explicitly), alpha compositing, and an
  Aero-style glass backdrop (3-pass box blur approximating
  Gaussian, translucent tint, top highlight).

## Honest limits (undocumented format)

Microsoft does not publish the `.msstyles` binary format. The PE
resource tree, PNG/BMP payloads and `.theme` INI syntax are
standard and are parsed exactly. The internal layout of `STREAM`
property records and the class/part/state -> property mapping
tables are **not** documented, so they are not guessed:
`STREAM`/`COLOR`/`SIZE`/`MARGINS` payloads are exposed
structurally (size, int32 words, printable strings) and marked
`semantics: unknown (undocumented)` in JSON output. Connecting a
specific class/part/state to its image and margins therefore
still needs the mapping from a real file's observable data or
further reverse engineering; the renderer takes image, margins
and frame explicitly instead of inventing them.

No Microsoft theme assets are bundled or redistributed. Supply
your own `.msstyles`/`.theme` files from a licensed Windows
installation. The bundled test uses a synthetic PE fixture with
no Microsoft content.
