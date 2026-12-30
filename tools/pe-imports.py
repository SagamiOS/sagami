#!/usr/bin/env python3
"""List a PE program's imports and diff them against SagamiOS.

Usage:
    tools/pe-imports.py <program.exe> [options]

The program file is only read, never copied into the repository.
Point this at a locally extracted Explorer.exe (see
docs/explorer-compatibility.md) to get the exact list of APIs the
Win32 runtime still has to implement, grouped by DLL.

What is parsed (steps 1-4 of the Explorer bring-up plan):
  * the normal import table (per-DLL, with hints and ordinals)
  * the delay-load import table, both RVA-based descriptors
    (attributes bit 0 set, what current linkers emit) and the
    legacy VA-based form
  * the bound-import table (DLLs the image was bound against)
  * the export table (for analysing a DLL: names, ordinals and
    forwarded exports such as ``NTDLL.RtlFoo``)
  * optionally, with --dll-dir, the transitive dependency graph:
    imported DLLs found in the given directories (your own
    extracted copies, read-only) are parsed recursively, so the
    full set of required DLLs and APIs is listed, not just the
    first level. Cycles are reported, not followed forever.

Options:
    --symbols FILE   symbol table to diff against (repeatable).
                     Default: userland/apps/terminal/win32_symbols.h
                     (implemented) plus any registrations still
                     only present in win32_shell.h, reported as
                     "planned" separately.
    --dll-dir DIR    directory searched (case-insensitively) for
                     imported DLLs to analyse recursively
                     (repeatable). Files are only read.
    --exports        also list this file's exports
    --summary        per-DLL counts only, no per-function list
    --markdown       Markdown report (missing APIs as a table)
    --json           machine-readable output
    --missing-only   only print imports with no implementation
    --fail-on-missing
                     exit 1 when any import is unimplemented

Import names are matched the way the runtime resolves them
(win32_lookup_symbol): DLL name normalised (path/extension/case
stripped, api-ms-win-*/ext-ms-win-* treated as kernel32), then an
exact DLL+name match, then a name match in any DLL. Ordinal
imports are always reported missing: the loader stubs them.

Note the limit of this analysis: resolving every import does not
mean the program runs. COM registration, the registry, the shell
namespace, window management, GDI and the process model all have
to behave like Windows too; see docs/explorer-compatibility.md.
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
DIRECTORY_NAMES = [
    "export", "import", "resource", "exception", "certificate",
    "relocation", "debug", "architecture", "global-ptr", "tls",
    "load-config", "bound-import", "iat", "delay-import",
    "clr", "reserved",
]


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
        self.characteristics = u16(data, coff + 18)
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
        self.size_of_headers = u32(data, opt + 60)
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

    @property
    def is_dll(self):
        return bool(self.characteristics & 0x2000)

    def rva_to_off(self, rva):
        for sec in self.sections:
            start = sec["virtual_address"]
            span = max(sec["virtual_size"], sec["raw_size"])
            if start <= rva < start + span:
                return sec["raw_offset"] + (rva - start)
        if self.sections and rva < self.sections[0]["raw_offset"]:
            return rva  # inside the headers
        raise PeError("RVA %#x is not inside any section" % rva)

    def _read_thunks(self, lookup_rva):
        """[(name-or-#ordinal, hint-or-None), ...] for one thunk table."""
        names = []
        ordinal_flag = 1 << (63 if self.is64 else 31)
        off = self.rva_to_off(lookup_rva)
        for i in range(16384):
            entry = (u64(self.data, off + i * 8) if self.is64
                     else u32(self.data, off + i * 4))
            if entry == 0:
                break
            if entry & ordinal_flag:
                names.append(("#%d" % (entry & 0xFFFF), None))
            else:
                name_off = self.rva_to_off(entry & 0x7FFFFFFF)
                names.append((cstr(self.data, name_off + 2),
                              u16(self.data, name_off)))
        return names

    def imports(self):
        """[(dll, [(name, hint), ...], delay_bool), ...].

        Normal imports first, then delay-load imports. Delay-load
        descriptors whose attributes bit 0 is clear store virtual
        addresses instead of RVAs; those are converted with the
        preferred image base, exactly like the loader must.
        """
        result = []
        import_rva = self.directories[1][0]
        if import_rva:
            desc = self.rva_to_off(import_rva)
            for d in range(1024):
                off = desc + d * 20
                lookup_rva = u32(self.data, off)
                name_rva = u32(self.data, off + 12)
                first_thunk = u32(self.data, off + 16)
                if not name_rva and not first_thunk:
                    break
                dll = cstr(self.data, self.rva_to_off(name_rva))
                result.append(
                    (dll, self._read_thunks(lookup_rva or first_thunk),
                     False))
        delay_rva = self.directories[13][0]
        if delay_rva:
            desc = self.rva_to_off(delay_rva)
            for d in range(1024):
                off = desc + d * 32
                attributes = u32(self.data, off)
                name_field = u32(self.data, off + 4)
                iat_field = u32(self.data, off + 12)
                int_field = u32(self.data, off + 16)
                if not name_field and not iat_field:
                    break

                def to_rva(field):
                    if attributes & 1:
                        return field
                    return field - self.image_base

                dll = cstr(self.data,
                           self.rva_to_off(to_rva(name_field)))
                result.append(
                    (dll, self._read_thunks(to_rva(int_field)), True))
        return result

    def bound_imports(self):
        """[dll, ...] from the bound-import directory (may be empty)."""
        rva, _size = self.directories[11]
        if not rva:
            return []
        # Bound-import descriptors live in the headers; their module
        # name offsets are relative to the directory start.
        base = self.rva_to_off(rva)
        result = []
        off = base
        for _ in range(1024):
            _timestamp = u32(self.data, off)
            name_off = u16(self.data, off + 4)
            forwarders = u16(self.data, off + 6)
            if name_off == 0 and forwarders == 0:
                break
            result.append(cstr(self.data, base + name_off))
            off += 8 + forwarders * 8
        return result

    def exports(self):
        """Export table: {dll_name, ordinal_base, entries}.

        Each entry is {name-or-None, ordinal, rva, forwarder-or-None}.
        A forwarder is a string like "NTDLL.RtlAllocateHeap" stored
        inside the export directory range instead of code.
        """
        rva, size = self.directories[0]
        if not rva:
            return None
        off = self.rva_to_off(rva)
        name_rva = u32(self.data, off + 12)
        ordinal_base = u32(self.data, off + 16)
        function_count = u32(self.data, off + 20)
        name_count = u32(self.data, off + 24)
        functions_rva = u32(self.data, off + 28)
        names_rva = u32(self.data, off + 32)
        ordinals_rva = u32(self.data, off + 36)
        names = {}
        if names_rva and ordinals_rva:
            names_off = self.rva_to_off(names_rva)
            ordinals_off = self.rva_to_off(ordinals_rva)
            for i in range(min(name_count, 65536)):
                entry_name = cstr(
                    self.data,
                    self.rva_to_off(u32(self.data, names_off + i * 4)))
                index = u16(self.data, ordinals_off + i * 2)
                names[index] = entry_name
        entries = []
        if functions_rva:
            functions_off = self.rva_to_off(functions_rva)
            for i in range(min(function_count, 65536)):
                func_rva = u32(self.data, functions_off + i * 4)
                forwarder = None
                if rva <= func_rva < rva + size:
                    forwarder = cstr(self.data,
                                     self.rva_to_off(func_rva))
                entries.append({
                    "name": names.get(i),
                    "ordinal": ordinal_base + i,
                    "rva": func_rva,
                    "forwarder": forwarder,
                })
        return {
            "dll_name": (cstr(self.data, self.rva_to_off(name_rva))
                         if name_rva else None),
            "ordinal_base": ordinal_base,
            "entries": entries,
        }


def normalise_dll(name):
    base = name.replace("\\", "/").rsplit("/", 1)[-1]
    base = base.split(".")[0].lower()
    if base.startswith("api-") or base.startswith("ext-"):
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


class Classifier:
    def __init__(self, implemented, planned):
        self.implemented = implemented
        self.planned = planned
        self.implemented_names = {n for _, n in implemented}
        self.planned_names = {n for _, n in planned}

    def classify(self, dll, name):
        # Ordinal imports resolve through "#<ordinal>" symbol
        # registrations in the loader, like named imports.
        key = (normalise_dll(dll), name.lower())
        if key in self.implemented or key[1] in self.implemented_names:
            return "implemented"
        if key in self.planned or key[1] in self.planned_names:
            return "planned"
        return "missing"


def analyse(path, classifier, dll_dirs, seen, depth=0):
    """Analyse one PE file and, with dll_dirs, its dependencies.

    Returns a report dict. `seen` holds normalised DLL names already
    analysed in this run, so dependency cycles terminate and are
    reported as such instead of recursing forever.
    """
    with open(path, "rb") as f:
        data = f.read()
    pe = Pe(data)
    rows = []
    counts = {"implemented": 0, "planned": 0, "missing": 0}
    for dll, names, delay in pe.imports():
        for name, hint in names:
            status = classifier.classify(dll, name)
            counts[status] += 1
            rows.append({"dll": dll, "name": name, "hint": hint,
                         "delay": delay, "status": status})
    report = {
        "file": path,
        "size": len(data),
        "machine": MACHINES.get(pe.machine, hex(pe.machine)),
        "pe32_plus": pe.is64,
        "is_dll": pe.is_dll,
        "subsystem": SUBSYSTEMS.get(pe.subsystem, pe.subsystem),
        "entry_rva": pe.entry_rva,
        "image_base": pe.image_base,
        "size_of_image": pe.size_of_image,
        "sections": [s["name"] for s in pe.sections],
        "directories": {
            DIRECTORY_NAMES[i]: bool(pe.directories[i][0])
            for i in range(16)
        },
        "bound_imports": pe.bound_imports(),
        "counts": counts,
        "imports": rows,
        "exports": pe.exports(),
        "dependencies": [],
    }
    if dll_dirs:
        wanted = []
        for dll, _names, _delay in pe.imports():
            key = dll.replace("\\", "/").rsplit("/", 1)[-1].lower()
            if key not in wanted:
                wanted.append(key)
        for key in wanted:
            found = None
            for directory in dll_dirs:
                try:
                    entries = os.listdir(directory)
                except OSError:
                    continue
                for entry in entries:
                    if entry.lower() == key:
                        found = os.path.join(directory, entry)
                        break
                if found:
                    break
            if not found:
                report["dependencies"].append(
                    {"dll": key, "found": False})
            elif key in seen:
                report["dependencies"].append(
                    {"dll": key, "found": True, "cycle": True,
                     "file": found})
            else:
                seen.add(key)
                try:
                    child = analyse(found, classifier, dll_dirs,
                                    seen, depth + 1)
                    child["dll"] = key
                    child["found"] = True
                    report["dependencies"].append(child)
                except (OSError, PeError, struct.error) as exc:
                    report["dependencies"].append(
                        {"dll": key, "found": True, "file": found,
                         "error": str(exc)})
    return report


def flatten(report, prefix=""):
    """All (owner, row) pairs including transitive dependencies."""
    out = [(prefix or os.path.basename(report["file"]), row)
           for row in report["imports"]]
    for dep in report["dependencies"]:
        if dep.get("imports") is not None:
            out.extend(flatten(dep, dep["dll"]))
    return out


def print_text(report, args, depth=0):
    indent = "  " * depth
    print("%s%s: %d bytes" % (indent, report["file"], report["size"]))
    print("%s  machine %s, %s%s, subsystem %s, entry RVA %#x, "
          "image %d bytes" % (
              indent, report["machine"],
              "PE32+" if report["pe32_plus"]
              else "PE32 (32-bit: loader rejects)",
              " DLL" if report["is_dll"] else "",
              report["subsystem"], report["entry_rva"],
              report["size_of_image"]))
    print("%s  sections: %s" % (indent, ", ".join(report["sections"])))
    dirs = report["directories"]
    print("%s  resources (.rsrc): %s, TLS: %s, .NET: %s" % (
        indent, "yes" if dirs["resource"] else "no",
        "yes" if dirs["tls"] else "no",
        "yes (loader rejects)" if dirs["clr"] else "no"))
    if report["bound_imports"]:
        print("%s  bound imports: %s" % (
            indent, ", ".join(report["bound_imports"])))
    if args.exports and report["exports"]:
        exp = report["exports"]
        print("%s  exports of %s (ordinal base %d):" % (
            indent, exp["dll_name"], exp["ordinal_base"]))
        for entry in exp["entries"]:
            label = entry["name"] or "(ordinal only)"
            extra = (" -> %s" % entry["forwarder"]
                     if entry["forwarder"] else "")
            print("%s    [%d] %s%s" % (indent, entry["ordinal"],
                                       label, extra))
    if args.summary:
        per_dll = {}
        for row in report["imports"]:
            bucket = per_dll.setdefault(
                (row["dll"], row["delay"]),
                {"implemented": 0, "planned": 0, "missing": 0})
            bucket[row["status"]] += 1
        for (dll, delay), bucket in per_dll.items():
            print("%s  %-28s%s %4d ok, %d planned, %d MISSING" % (
                indent, dll, " (delay)" if delay else "       ",
                bucket["implemented"], bucket["planned"],
                bucket["missing"]))
    else:
        current = None
        for row in report["imports"]:
            if args.missing_only and row["status"] == "implemented":
                continue
            header = "%s%s" % (row["dll"],
                               " (delay-load)" if row["delay"] else "")
            if header != current:
                current = header
                print("\n%s%s" % (indent, header))
            mark = {"implemented": "ok     ",
                    "planned": "planned",
                    "missing": "MISSING"}[row["status"]]
            print("%s  [%s] %s" % (indent, mark, row["name"]))
    counts = report["counts"]
    total = sum(counts.values())
    print("\n%s%d imports: %d implemented, %d planned, %d missing" % (
        indent, total, counts["implemented"], counts["planned"],
        counts["missing"]))
    for dep in report["dependencies"]:
        if not dep.get("found"):
            print("%s  dependency %s: not found in --dll-dir "
                  "(system DLL, reimplemented or missing)" % (
                      indent, dep["dll"]))
        elif dep.get("cycle"):
            print("%s  dependency %s: already analysed (cycle)" % (
                indent, dep["dll"]))
        elif dep.get("error"):
            print("%s  dependency %s: %s" % (indent, dep["dll"],
                                             dep["error"]))
        else:
            print("")
            print_text(dep, args, depth + 1)


def print_markdown(report, args):
    flat = flatten(report)
    counts = {"implemented": 0, "planned": 0, "missing": 0}
    dlls = {}
    for _owner, row in flat:
        counts[row["status"]] += 1
        bucket = dlls.setdefault(
            row["dll"], {"implemented": 0, "planned": 0, "missing": 0,
                         "delay": row["delay"]})
        bucket[row["status"]] += 1
        bucket["delay"] = bucket["delay"] or row["delay"]
    print("# PE import analysis: %s" % os.path.basename(report["file"]))
    print("")
    print("%d imports (including transitive dependencies): "
          "%d implemented, %d planned, %d missing." % (
              sum(counts.values()), counts["implemented"],
              counts["planned"], counts["missing"]))
    print("")
    print("| DLL | Delay-load | Implemented | Planned | Missing |")
    print("| --- | --- | ---: | ---: | ---: |")
    for dll in sorted(dlls):
        b = dlls[dll]
        print("| %s | %s | %d | %d | %d |" % (
            dll, "yes" if b["delay"] else "no",
            b["implemented"], b["planned"], b["missing"]))
    missing = [(owner, row) for owner, row in flat
               if row["status"] != "implemented"]
    if missing:
        print("")
        print("## Not yet implemented")
        print("")
        print("| Needed by | DLL | Function | Delay-load | Status |")
        print("| --- | --- | --- | --- | --- |")
        for owner, row in missing:
            print("| %s | %s | %s | %s | %s |" % (
                owner, row["dll"], row["name"],
                "yes" if row["delay"] else "no", row["status"]))


def main(argv):
    parser = argparse.ArgumentParser(
        description="List PE imports and diff against SagamiOS symbols")
    parser.add_argument("program", help="PE .exe/.dll to inspect (read-only)")
    parser.add_argument("--symbols", action="append", default=[],
                        help="implemented symbol table header (repeatable)")
    parser.add_argument("--dll-dir", action="append", default=[],
                        help="directory with locally extracted DLLs "
                             "to analyse recursively (repeatable)")
    parser.add_argument("--exports", action="store_true",
                        help="also list the export table")
    parser.add_argument("--summary", action="store_true",
                        help="per-DLL counts only")
    parser.add_argument("--markdown", action="store_true")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--missing-only", action="store_true")
    parser.add_argument("--fail-on-missing", action="store_true")
    args = parser.parse_args(argv)

    implemented = load_symbols(args.symbols or [DEFAULT_SYMBOLS])
    planned = load_symbols([PLANNED_SYMBOLS]) - implemented
    classifier = Classifier(implemented, planned)
    try:
        report = analyse(args.program, classifier, args.dll_dir, set())
    except OSError as exc:
        print("pe-imports: %s" % exc, file=sys.stderr)
        return 2
    except (PeError, struct.error) as exc:
        print("pe-imports: %s: %s" % (args.program, exc), file=sys.stderr)
        return 2

    if args.json:
        print(json.dumps(report, indent=2))
    elif args.markdown:
        print_markdown(report, args)
    else:
        print_text(report, args)
        if args.dll_dir:
            flat = flatten(report)
            missing = sum(1 for _o, r in flat
                          if r["status"] == "missing")
            print("\ntransitive total: %d imports, %d missing" % (
                len(flat), missing))
    flat = flatten(report)
    if args.fail_on_missing and any(
            r["status"] == "missing" for _o, r in flat):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
