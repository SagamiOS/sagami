#!/usr/bin/env python3
"""List a PE program's imports and diff them against SagamiOS.

Usage:
    tools/pe-imports.py <program.exe> [options]

The program file is only read, never copied into the repository.
Point this at a locally extracted Explorer.exe (see
docs/explorer-compatibility.md) to get the exact list of APIs the
Win32 runtime still has to implement, grouped by DLL.

Options:
    --symbols FILE   symbol table to diff against (repeatable).
                     Default: userland/apps/terminal/win32_symbols.h
                     (implemented) plus the planned registrations
                     in win32_shell.h, reported separately.
    --json           machine-readable output
    --missing-only   only print imports with no implementation
    --fail-on-missing
                     exit 1 when any import is unimplemented

Import names are matched the way the runtime resolves them
(win32_lookup_symbol): DLL name normalised (path/extension/case
stripped, api-ms-win-* treated as kernel32), then an exact
DLL+name match, then a name match in any DLL. Ordinal imports are
always reported missing: the loader stubs them.
"""

import argparse
import json
import os
import re
import struct
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_SYMBOLS = os.path.join(
    REPO, "userland", "apps", "terminal", "win32_symbols.h")
PLANNED_SYMBOLS = os.path.join(
    REPO, "userland", "apps", "terminal", "win32_shell.h")

MACHINES = {0x8664: "x86-64", 0x14C: "x86 (32-bit)", 0xAA64: "ARM64"}
SUBSYSTEMS = {2: "Windows GUI", 3: "Windows CUI (console)"}


class PeError(Exception):
    pass


def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def u32(data, off):
    return struct.unpack_from("<I", data, off)[0]


def u64(data, off):
    return struct.unpack_from("<Q", data, off)[0]


def cstr(data, off):
    end = data.find(b"\0", off)
    if end < 0:
        raise PeError("unterminated string at %#x" % off)
    return data[off:end].decode("ascii", "replace")


class Pe:
    def __init__(self, data):
        self.data = data
        if len(data) < 0x40 or data[:2] != b"MZ":
            raise PeError("not a PE file (missing MZ header)")
        pe_off = u32(data, 0x3C)
        if data[pe_off:pe_off + 4] != b"PE\0\0":
            raise PeError("not a PE file (missing PE signature)")
        coff = pe_off + 4
        self.machine = u16(data, coff)
        section_count = u16(data, coff + 2)
        optional_size = u16(data, coff + 16)
        opt = coff + 20
        self.magic = u16(data, opt)
        if self.magic == 0x20B:
            self.is64 = True
        elif self.magic == 0x10B:
            self.is64 = False
        else:
            raise PeError("unknown optional-header magic %#x" % self.magic)
        self.entry_rva = u32(data, opt + 16)
        self.image_base = u64(data, opt + 24) if self.is64 else u32(
            data, opt + 28)
        self.size_of_image = u32(data, opt + 56)
        self.subsystem = u16(data, opt + 68)
        self.dll_characteristics = u16(data, opt + 70)
        dir_count_off = opt + (108 if self.is64 else 92)
        dirs_off = dir_count_off + 4
        dir_count = u32(data, dir_count_off)
        self.directories = []
        for i in range(min(dir_count, 16)):
            self.directories.append(
                (u32(data, dirs_off + i * 8),
                 u32(data, dirs_off + i * 8 + 4)))
        while len(self.directories) < 16:
            self.directories.append((0, 0))
        self.sections = []
        sec_off = opt + optional_size
        for i in range(section_count):
            off = sec_off + i * 40
            name = data[off:off + 8].split(b"\0")[0].decode(
                "ascii", "replace")
            self.sections.append({
                "name": name,
                "virtual_size": u32(data, off + 8),
                "virtual_address": u32(data, off + 12),
                "raw_size": u32(data, off + 16),
                "raw_offset": u32(data, off + 20),
                "characteristics": u32(data, off + 36),
            })

    def rva_to_off(self, rva):
        for sec in self.sections:
            start = sec["virtual_address"]
            span = max(sec["virtual_size"], sec["raw_size"])
            if start <= rva < start + span:
                return sec["raw_offset"] + (rva - start)
        if rva < self.sections[0]["raw_offset"] if self.sections else False:
            return rva  # inside the headers
        raise PeError("RVA %#x is not inside any section" % rva)

    def imports(self):
        """Return [(dll, [name-or-#ordinal, ...], delay_bool)]."""
        result = []
        thunk_size = 8 if self.is64 else 4
        ordinal_flag = 1 << (63 if self.is64 else 31)

        def read_thunks(lookup_rva):
            names = []
            off = self.rva_to_off(lookup_rva)
            for i in range(8192):
                entry = (u64(self.data, off + i * 8) if self.is64
                         else u32(self.data, off + i * 4))
                if entry == 0:
                    break
                if entry & ordinal_flag:
                    names.append("#%d" % (entry & 0xFFFF))
                else:
                    name_off = self.rva_to_off(entry & 0x7FFFFFFF)
                    names.append(cstr(self.data, name_off + 2))
            return names

        import_rva = self.directories[1][0]
        if import_rva:
            desc = self.rva_to_off(import_rva)
            for d in range(512):
                off = desc + d * 20
                lookup_rva = u32(self.data, off)
                name_rva = u32(self.data, off + 12)
                first_thunk = u32(self.data, off + 16)
                if not name_rva and not first_thunk:
                    break
                dll = cstr(self.data, self.rva_to_off(name_rva))
                result.append(
                    (dll, read_thunks(lookup_rva or first_thunk), False))
        delay_rva = self.directories[13][0]
        if delay_rva:
            desc = self.rva_to_off(delay_rva)
            for d in range(512):
                off = desc + d * 32
                name_rva = u32(self.data, off + 4)
                iat_rva = u32(self.data, off + 12)
                int_rva = u32(self.data, off + 16)
                if not name_rva and not iat_rva:
                    break
                dll = cstr(self.data, self.rva_to_off(name_rva))
                result.append((dll, read_thunks(int_rva), True))
        return result


def normalise_dll(name):
    base = name.replace("\\", "/").rsplit("/", 1)[-1]
    base = base.split(".")[0].lower()
    if base.startswith("api-"):
        return "kernel32"
    return base


def load_symbols(paths):
    """Parse W32_SYM("dll", "name", fn) lines from header files."""
    symbols = set()
    pattern = re.compile(r'W32_SYM\(\s*"([^"]+)"\s*,\s*"([^"]+)"')
    for path in paths:
        try:
            with open(path, "r", encoding="utf-8", errors="replace") as f:
                text = f.read()
        except OSError:
            continue
        for dll, name in pattern.findall(text):
            symbols.add((normalise_dll(dll), name.lower()))
    return symbols


def classify(dll, name, implemented, planned):
    if name.startswith("#"):
        return "missing"  # ordinal imports are stubbed by the loader
    key = (normalise_dll(dll), name.lower())
    if key in implemented or any(n == key[1] for _, n in implemented):
        return "implemented"
    if key in planned or any(n == key[1] for _, n in planned):
        return "planned"
    return "missing"


def main(argv):
    parser = argparse.ArgumentParser(
        description="List PE imports and diff against SagamiOS symbols")
    parser.add_argument("program", help="PE .exe/.dll to inspect (read-only)")
    parser.add_argument("--symbols", action="append", default=[],
                        help="implemented symbol table header (repeatable)")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--missing-only", action="store_true")
    parser.add_argument("--fail-on-missing", action="store_true")
    args = parser.parse_args(argv)

    try:
        with open(args.program, "rb") as f:
            data = f.read()
    except OSError as exc:
        print("pe-imports: %s" % exc, file=sys.stderr)
        return 2
    try:
        pe = Pe(data)
        imports = pe.imports()
    except (PeError, struct.error) as exc:
        print("pe-imports: %s: %s" % (args.program, exc), file=sys.stderr)
        return 2

    implemented = load_symbols(args.symbols or [DEFAULT_SYMBOLS])
    planned = load_symbols([PLANNED_SYMBOLS]) - implemented

    rows = []
    counts = {"implemented": 0, "planned": 0, "missing": 0}
    for dll, names, delay in imports:
        for name in names:
            status = classify(dll, name, implemented, planned)
            counts[status] += 1
            rows.append({"dll": dll, "name": name, "delay": delay,
                         "status": status})

    if args.json:
        print(json.dumps({
            "file": args.program,
            "size": len(data),
            "machine": MACHINES.get(pe.machine, hex(pe.machine)),
            "pe32_plus": pe.is64,
            "subsystem": SUBSYSTEMS.get(pe.subsystem, pe.subsystem),
            "entry_rva": pe.entry_rva,
            "size_of_image": pe.size_of_image,
            "sections": [s["name"] for s in pe.sections],
            "has_resources": pe.directories[2][0] != 0,
            "has_tls": pe.directories[9][0] != 0,
            "is_dotnet": pe.directories[14][0] != 0,
            "counts": counts,
            "imports": rows,
        }, indent=2))
    else:
        print("%s: %d bytes" % (args.program, len(data)))
        print("  machine %s, %s, subsystem %s, entry RVA %#x, "
              "image %d bytes" % (
                  MACHINES.get(pe.machine, hex(pe.machine)),
                  "PE32+" if pe.is64 else "PE32 (32-bit: loader rejects)",
                  SUBSYSTEMS.get(pe.subsystem, pe.subsystem),
                  pe.entry_rva, pe.size_of_image))
        print("  sections: %s" % ", ".join(
            s["name"] for s in pe.sections))
        print("  resources (.rsrc): %s, TLS: %s, .NET: %s" % (
            "yes" if pe.directories[2][0] else "no",
            "yes" if pe.directories[9][0] else "no",
            "yes (loader rejects)" if pe.directories[14][0] else "no"))
        current = None
        for row in rows:
            if args.missing_only and row["status"] == "implemented":
                continue
            header = "%s%s" % (row["dll"],
                               " (delay-load)" if row["delay"] else "")
            if header != current:
                current = header
                print("\n%s" % header)
            mark = {"implemented": "ok     ",
                    "planned": "planned",
                    "missing": "MISSING"}[row["status"]]
            print("  [%s] %s" % (mark, row["name"]))
        total = sum(counts.values())
        print("\n%d imports: %d implemented, %d planned "
              "(win32_shell.h, not yet connected), %d missing" % (
                  total, counts["implemented"], counts["planned"],
                  counts["missing"]))
    if args.fail_on_missing and counts["missing"]:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
