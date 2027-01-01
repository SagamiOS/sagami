#!/usr/bin/env python3
"""Synthetic .msstyles fixture test: builds a minimal PE32+ with
named IMAGE/STREAM/TEXT/COLOR resources (no Microsoft assets),
then checks inspect --json, theme parsing and 9-slice render."""
import json, struct, subprocess, sys, zlib, os, tempfile

def png_rgba(w, h, px):
    raw = b"".join(b"\0" + b"".join(bytes(px(x, y)) for x in range(w))
                   for y in range(h))
    def chunk(t, d):
        c = t + d
        return struct.pack(">I", len(d)) + c + struct.pack(">I", zlib.crc32(c))
    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))

def build_pe(resources):
    # resources: list of (type_name, name, data)
    # Layout: headers 0x200, .rsrc raw at 0x200, RVA 0x1000.
    types = {}
    for t, n, d in resources:
        types.setdefault(t, []).append((n, d))
    strings, blob = [], bytearray()
    def add_string(s):
        off = None
        for o, v in strings:
            if v == s: return o
        # placeholder, fixed after sizes known
        strings.append([None, s]); return len(strings) - 1
    # Compute directory size: root + type dirs + name dirs + entries
    dir_bytes = 16 + 8 * len(types)
    for t, items in types.items():
        dir_bytes += 16 + 8 * len(items)          # name dir
        dir_bytes += len(items) * (16 + 8)        # lang dir
        dir_bytes += len(items) * 16              # data entries
    # string table after directories
    string_offsets, pos = {}, dir_bytes
    for t, items in types.items():
        for s in [t] + [n for n, _ in items]:
            if s not in string_offsets:
                string_offsets[s] = pos
                pos += 2 + 2 * len(s)
    data_start = pos
    payload, data_offsets = bytearray(), {}
    for t, items in types.items():
        for n, d in items:
            data_offsets[(t, n)] = data_start + len(payload)
            payload += d
            while len(payload) % 4: payload.append(0)
    rsrc = bytearray(data_start + len(payload))
    def put_dir(off, entries):
        named = sum(1 for name, _ in entries if isinstance(name, str))
        struct.pack_into("<IIHHHH", rsrc, off, 0, 0, 0, 0, named,
                         len(entries) - named)
        for i, (name, target) in enumerate(entries):
            field = (0x80000000 | string_offsets[name]) if isinstance(name, str) else name
            struct.pack_into("<II", rsrc, off + 16 + i * 8, field, target)
    cursor = 16 + 8 * len(types)
    root_entries = []
    for t, items in types.items():
        name_dir = cursor; cursor += 16 + 8 * len(items)
        name_entries = []
        for n, d in items:
            lang_dir = cursor; cursor += 16 + 8
            data_entry = cursor; cursor += 16
            put_dir(lang_dir, [(1033, data_entry)])
            struct.pack_into("<IIII", rsrc, data_entry,
                             0x1000 + data_offsets[(t, n)], len(d), 0, 0)
            name_entries.append((n, 0x80000000 | lang_dir))
        put_dir(name_dir, name_entries)
        root_entries.append((t, 0x80000000 | name_dir))
    put_dir(0, root_entries)
    for s, off in string_offsets.items():
        struct.pack_into("<H", rsrc, off, len(s))
        rsrc[off + 2:off + 2 + 2 * len(s)] = s.encode("utf-16le")
    rsrc[data_start:data_start + len(payload)] = payload
    headers = bytearray(0x200)
    headers[0:2] = b"MZ"
    struct.pack_into("<I", headers, 0x3C, 0x80)
    headers[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", headers, 0x84, 0x8664, 1, 0, 0, 0, 240, 0x2022)
    opt = 0x98
    struct.pack_into("<H", headers, opt, 0x20B)
    struct.pack_into("<I", headers, opt + 108, 16)      # num dirs (PE32+)
    struct.pack_into("<II", headers, opt + 112 + 16, 0x1000, len(rsrc))
    sec = opt + 240
    headers[sec:sec + 8] = b".rsrc\0\0\0"
    struct.pack_into("<IIII", headers, sec + 8, len(rsrc), 0x1000,
                     len(rsrc), 0x200)
    return bytes(headers) + bytes(rsrc)

def main():
    tool = sys.argv[1] if len(sys.argv) > 1 else "/tmp/msstyles-tool"
    # 12x12 button-ish image, 4 vertical states of 12x3
    img = png_rgba(12, 12, lambda x, y: (x * 20, y * 20, 200, 255))
    text = "[Button]\r\nSIZINGMARGINS=3,3,3,3\r\n".encode("utf-16le")
    stream = "Button\0PushButton\0".encode("utf-16le") + struct.pack("<4i", 1, 2, 3, 4)
    pe = build_pe([("IMAGE", "101", img), ("TEXT", "1", text),
                   ("STREAM", "1", stream),
                   ("COLOR", "1", struct.pack("<3i", 10, 20, 30))])
    with tempfile.TemporaryDirectory() as td:
        ms = os.path.join(td, "synthetic.msstyles")
        open(ms, "wb").write(pe)
        out = subprocess.check_output([tool, "inspect", ms, "--json"])
        doc = json.loads(out)
        by = {(r["type"], r["name"]): r for r in doc["resources"]}
        assert by[("IMAGE", "101")]["detected"] == "png", by
        assert by[("IMAGE", "101")]["width"] == 12
        assert by[("TEXT", "1")]["sections"] == ["Button"]
        assert "PushButton" in by[("STREAM", "1")]["strings"]
        assert by[("COLOR", "1")]["int32"] == [10, 20, 30]
        ppm = os.path.join(td, "out.ppm")
        subprocess.check_call([tool, "render", ms, "--image", "101",
                               "--out", ppm, "--width", "80", "--height", "40",
                               "--margins", "3,1,3,1", "--frames", "4",
                               "--frame", "1", "--blur", "2"])
        data = open(ppm, "rb").read()
        assert data.startswith(b"P6\n80 40\n255\n") and len(data) > 80 * 40 * 3
        theme = os.path.join(td, "synthetic.theme")
        open(theme, "w").write("[VisualStyles]\nPath=C:\\Themes\\Aero\\aero.msstyles\n")
        out = subprocess.check_output([tool, "theme", theme]).decode()
        assert "aero.msstyles" in out
    print("msstyles synthetic test: PASS")

if __name__ == "__main__":
    main()
