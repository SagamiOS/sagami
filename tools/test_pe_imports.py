#!/usr/bin/env python3
"""Tests for tools/pe-imports.py using synthetic PE32+ images.

No Microsoft binaries are involved: every image is assembled here
byte by byte. Covered: normal imports (named + ordinal), delay-load
imports in both RVA-based and legacy VA-based descriptor form,
bound imports, the export table (named, ordinal-only and forwarded
exports), and recursive --dll-dir dependency analysis with a cycle.

Run: python3 tools/test_pe_imports.py
"""

import importlib.util
import os
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "pe_imports", os.path.join(HERE, "pe-imports.py"))
pe_imports = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pe_imports)

IMAGE_BASE = 0x140000000
SECTION_RVA = 0x1000
SECTION_RAW = 0x200
SECTION_SIZE = 0x2000


class Builder:
    """Assemble one PE32+ image with a single .rdata section."""

    def __init__(self, is_dll=False, image_base=IMAGE_BASE):
        self.image_base = image_base
        self.section = bytearray(SECTION_SIZE)
        self.cursor = 0x800  # strings/thunks live past the tables
        self.is_dll = is_dll
        self.directories = [(0, 0)] * 16

    def alloc(self, blob):
        off = self.cursor
        self.section[off:off + len(blob)] = blob
        self.cursor += (len(blob) + 7) & ~7
        return SECTION_RVA + off

    def string(self, text):
        return self.alloc(text.encode("ascii") + b"\0")

    def hint_name(self, name, hint=0):
        return self.alloc(struct.pack("<H", hint) +
                          name.encode("ascii") + b"\0")

    def thunks(self, entries):
        """entries: list of name-or-#ordinal strings."""
        values = []
        for entry in entries:
            if entry.startswith("#"):
                values.append(0x8000000000000000 | int(entry[1:]))
            else:
                values.append(self.hint_name(entry, hint=7))
        values.append(0)
        return self.alloc(b"".join(struct.pack("<Q", v) for v in values))

    def set_directory(self, index, rva, size):
        self.directories[index] = (rva, size)

    def write_at(self, rva, blob):
        off = rva - SECTION_RVA
        self.section[off:off + len(blob)] = blob

    def build(self):
        data = bytearray(SECTION_RAW + SECTION_SIZE)
        data[0:2] = b"MZ"
        struct.pack_into("<I", data, 0x3C, 0x80)
        data[0x80:0x84] = b"PE\0\0"
        coff = 0x84
        struct.pack_into("<H", data, coff, 0x8664)      # machine
        struct.pack_into("<H", data, coff + 2, 1)       # sections
        struct.pack_into("<H", data, coff + 16, 240)    # optional size
        struct.pack_into("<H", data, coff + 18,
                         0x2022 if self.is_dll else 0x0022)
        opt = coff + 20
        struct.pack_into("<H", data, opt, 0x20B)        # PE32+
        struct.pack_into("<I", data, opt + 16, SECTION_RVA)  # entry
        struct.pack_into("<Q", data, opt + 24, self.image_base)
        struct.pack_into("<I", data, opt + 56,
                         SECTION_RVA + SECTION_SIZE)    # size of image
        struct.pack_into("<I", data, opt + 60, SECTION_RAW)
        struct.pack_into("<H", data, opt + 68, 2)       # GUI subsystem
        struct.pack_into("<I", data, opt + 108, 16)     # dir count
        for i, (rva, size) in enumerate(self.directories):
            struct.pack_into("<II", data, opt + 112 + i * 8, rva, size)
        sec = opt + 240
        data[sec:sec + 6] = b".rdata"
        struct.pack_into("<I", data, sec + 8, SECTION_SIZE)
        struct.pack_into("<I", data, sec + 12, SECTION_RVA)
        struct.pack_into("<I", data, sec + 16, SECTION_SIZE)
        struct.pack_into("<I", data, sec + 20, SECTION_RAW)
        data[SECTION_RAW:SECTION_RAW + SECTION_SIZE] = self.section
        return bytes(data)


def make_exe():
    b = Builder(image_base=0x400000)
    # Normal imports: kernel32 (named + ordinal), user32.
    k32_names = b.thunks(["CreateFileW", "#42"])
    k32_iat = b.thunks(["CreateFileW", "#42"])
    u32_names = b.thunks(["CreateWindowExW"])
    u32_iat = b.thunks(["CreateWindowExW"])
    desc_rva = SECTION_RVA + 0x00
    b.write_at(desc_rva, struct.pack(
        "<IIIII", k32_names, 0, 0, b.string("KERNEL32.dll"), k32_iat))
    b.write_at(desc_rva + 20, struct.pack(
        "<IIIII", u32_names, 0, 0, b.string("USER32.dll"), u32_iat))
    b.set_directory(1, desc_rva, 60)
    # Delay-load, RVA-based: shell32.
    sh_names = b.thunks(["SHGetKnownFolderPath"])
    sh_iat = b.thunks(["SHGetKnownFolderPath"])
    delay_rva = SECTION_RVA + 0x100
    b.write_at(delay_rva, struct.pack(
        "<IIIIIIII", 1, b.string("SHELL32.dll"), 0, sh_iat, sh_names,
        0, 0, 0))
    # Delay-load, legacy VA-based: ole32.
    ole_names = b.thunks(["CoInitializeEx"])
    ole_iat = b.thunks(["CoInitializeEx"])
    b.write_at(delay_rva + 32, struct.pack(
        "<IIIIIIII", 0,
        0x400000 + b.string("ole32.dll"), 0,
        0x400000 + ole_iat, 0x400000 + ole_names, 0, 0, 0))
    b.set_directory(13, delay_rva, 96)
    # Bound imports: one module with one forwarder ref.
    bound_rva = SECTION_RVA + 0x200
    name_blob = b"NTDLL.dll\0"
    b.write_at(bound_rva, struct.pack("<IHH", 0x5E2A5A00, 24, 1))
    b.write_at(bound_rva + 8, struct.pack("<IHH", 0x5E2A5A00, 24, 0))
    b.write_at(bound_rva + 24, name_blob)
    b.set_directory(11, bound_rva, 24 + len(name_blob))
    return b.build()


def make_dll():
    b = Builder(is_dll=True)
    # It imports the exe's helper back: a dependency cycle.
    names = b.thunks(["HelperPing"])
    iat = b.thunks(["HelperPing"])
    desc_rva = SECTION_RVA + 0x00
    b.write_at(desc_rva, struct.pack(
        "<IIIII", names, 0, 0, b.string("helper.dll"), iat))
    b.set_directory(1, desc_rva, 40)
    # Exports: named, ordinal-only, forwarded.
    exp_rva = SECTION_RVA + 0x300
    functions = b.alloc(struct.pack(
        "<III", SECTION_RVA + 0x40, SECTION_RVA + 0x50, 0))
    # Third function is a forwarder string inside the export dir;
    # patch it after the directory size is known.
    export_names = b.alloc(struct.pack(
        "<II", b.string("Alpha"), b.string("Forwarded")))
    export_ordinals = b.alloc(struct.pack("<HH", 0, 2))
    dll_name = b.string("helper.dll")
    forwarder = b.string("NTDLL.RtlAllocateHeap")
    # Rebuild the function table with the forwarder RVA; the export
    # directory range must cover it.
    functions = b.alloc(struct.pack(
        "<III", SECTION_RVA + 0x40, SECTION_RVA + 0x50, forwarder))
    size = (forwarder + 32) - exp_rva
    b.write_at(exp_rva, struct.pack(
        "<IIHHIIIIIII", 0, 0, 0, 0, dll_name, 1, 3, 2,
        functions, export_names, export_ordinals))
    b.set_directory(0, exp_rva, size)
    return b.build()


def check(condition, label):
    if not condition:
        print("FAIL: %s" % label)
        sys.exit(1)
    print("ok: %s" % label)


def main():
    exe = pe_imports.Pe(make_exe())
    imports = exe.imports()
    by_dll = {dll.lower(): (names, delay)
              for dll, names, delay in imports}
    check([n for n, _h in by_dll["kernel32.dll"][0]] ==
          ["CreateFileW", "#42"], "normal imports with ordinal")
    check(by_dll["kernel32.dll"][0][0][1] == 7, "hint is reported")
    check(by_dll["shell32.dll"][1] is True and
          by_dll["shell32.dll"][0][0][0] == "SHGetKnownFolderPath",
          "delay-load RVA-based descriptor")
    check(by_dll["ole32.dll"][1] is True and
          by_dll["ole32.dll"][0][0][0] == "CoInitializeEx",
          "delay-load VA-based descriptor")
    check(exe.bound_imports() == ["NTDLL.dll"], "bound imports")

    dll = pe_imports.Pe(make_dll())
    check(dll.is_dll, "DLL characteristic")
    exp = dll.exports()
    check(exp["dll_name"] == "helper.dll" and
          exp["ordinal_base"] == 1, "export directory header")
    entries = {e["ordinal"]: e for e in exp["entries"]}
    check(entries[1]["name"] == "Alpha", "named export")
    check(entries[2]["name"] is None, "ordinal-only export")
    check(entries[3]["forwarder"] == "NTDLL.RtlAllocateHeap",
          "forwarded export")

    classifier = pe_imports.Classifier(
        {("kernel32", "createfilew")}, set())
    check(classifier.classify("KERNEL32.dll", "CreateFileW") ==
          "implemented", "classify implemented")
    check(classifier.classify("api-ms-win-core-file-l1-1-0.dll",
                              "CreateFileW") == "implemented",
          "api-set DLLs normalise to kernel32")
    check(classifier.classify("kernel32.dll", "#42") == "missing",
          "ordinal imports are missing")

    with tempfile.TemporaryDirectory() as tmp:
        # exe imports helper.dll (found), helper imports itself
        # back through the cycle guard.
        b = Builder()
        names = b.thunks(["Alpha"])
        iat = b.thunks(["Alpha"])
        desc_rva = SECTION_RVA
        b.write_at(desc_rva, struct.pack(
            "<IIIII", names, 0, 0, b.string("helper.dll"), iat))
        b.set_directory(1, desc_rva, 40)
        exe_path = os.path.join(tmp, "app.exe")
        with open(exe_path, "wb") as f:
            f.write(b.build())
        with open(os.path.join(tmp, "HELPER.DLL"), "wb") as f:
            f.write(make_dll())
        report = pe_imports.analyse(exe_path, classifier, [tmp], set())
        deps = report["dependencies"]
        check(len(deps) == 1 and deps[0].get("imports"),
              "recursive dependency analysis finds helper.dll")
        inner = deps[0]["dependencies"]
        check(inner and inner[0].get("cycle") is True,
              "dependency cycle is reported, not followed forever")
        flat = pe_imports.flatten(report)
        check(any(row["name"] == "HelperPing" for _o, row in flat),
              "transitive imports are flattened")

    print("all pe-imports tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
