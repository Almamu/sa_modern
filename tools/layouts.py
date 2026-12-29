#!/usr/bin/env python3
"""Writes a build's object layouts by name, next to its exe: gta_sa.layouts.txt.

usage: layouts.py <exe> [--symbols <symbols file>] [-o <file>]

The Windows builds ship gta_sa.pdb next to gta_sa.exe. This reads its type records through the Windows Debug Help
library (dbghelp.dll), so building needs nothing outside Windows and Python, and writes a plain tab-separated file:

    # <symbols file's first line, or a header naming the exe and its sha256>
    # Generated from gta_sa.pdb by tools/layouts.py: fields are byte offsets from the object pointer;
    # a derived class's fields already include its bases; static members and methods are not listed.
    class<TAB>CPed<TAB>2432
    base<TAB>CPed<TAB>CPhysical<TAB>0
    field<TAB>CPed<TAB>m_PedAudioEntity<TAB>400

Members declared in a base class are listed under that base class; readers walk the base lines to find them.
Anonymous and compiler-generated members are left out, as are static members and methods. The output defaults to
<exe without .exe>.layouts.txt; the exit status is 0 only when the file was written.
"""
import argparse
import ctypes
import hashlib
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SYMOPT_DEBUG = 0x80000000
SYMOPT_INCLUDE_32BIT_MODULES = 0x00002000
SymTagData = 7
SymTagUDT = 11
SymTagBaseClass = 18
TI_GET_SYMTAG = 0
TI_GET_SYMNAME = 1
TI_GET_LENGTH = 2
TI_GET_TYPE = 3
TI_FINDCHILDREN = 7
TI_GET_OFFSET = 10
TI_GET_CHILDRENCOUNT = 13


class Failure(Exception):
    pass


class SYMBOL_INFOW(ctypes.Structure):
    _fields_ = [
        ("SizeOfStruct", ctypes.c_ulong),
        ("TypeIndex", ctypes.c_ulong),
        ("Reserved", ctypes.c_ulonglong * 2),
        ("info", ctypes.c_ulong),
        ("Size", ctypes.c_ulong),
        ("ModBase", ctypes.c_ulonglong),
        ("Flags", ctypes.c_ulong),
        ("Value", ctypes.c_ulonglong),
        ("Address", ctypes.c_ulonglong),
        ("Register", ctypes.c_ulong),
        ("Scope", ctypes.c_ulong),
        ("Tag", ctypes.c_ulong),
        ("NameLen", ctypes.c_ulong),
        ("MaxNameLen", ctypes.c_ulong),
        ("Name", ctypes.c_wchar * 1),
    ]


def symbol_name(symbol, address):
    if not symbol.NameLen:
        return ""
    raw = ctypes.wstring_at(address + SYMBOL_INFOW.Name.offset, symbol.NameLen)
    return raw.rstrip("\x00")


def load_dbghelp():
    if os.name != "nt":
        raise Failure("object layouts are read from the Windows PDB through dbghelp.dll, on Windows")
    dbghelp = ctypes.WinDLL("dbghelp", use_last_error=True)
    kernel32 = ctypes.windll.kernel32
    dbghelp.SymSetOptions.argtypes = [ctypes.c_ulong]
    dbghelp.SymSetOptions.restype = ctypes.c_ulong
    dbghelp.SymInitializeW.argtypes = [ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_int]
    dbghelp.SymInitializeW.restype = ctypes.c_int
    dbghelp.SymCleanup.argtypes = [ctypes.c_void_p]
    dbghelp.SymCleanup.restype = ctypes.c_int
    dbghelp.SymLoadModuleExW.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_wchar_p,
                                         ctypes.c_ulonglong, ctypes.c_ulong, ctypes.c_void_p, ctypes.c_ulong]
    dbghelp.SymLoadModuleExW.restype = ctypes.c_ulonglong
    dbghelp.SymEnumTypesW.argtypes = [ctypes.c_void_p, ctypes.c_ulonglong, ctypes.c_void_p, ctypes.c_void_p]
    dbghelp.SymEnumTypesW.restype = ctypes.c_int
    dbghelp.SymGetTypeInfo.argtypes = [ctypes.c_void_p, ctypes.c_ulonglong, ctypes.c_ulong, ctypes.c_ulong,
                                       ctypes.c_void_p]
    dbghelp.SymGetTypeInfo.restype = ctypes.c_int
    return dbghelp, kernel32.GetCurrentProcess()


def pe_identity(data):
    if data[:2] != b"MZ":
        raise Failure("not a PE image")
    pe = struct.unpack_from("<I", data, 0x3c)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise Failure("not a PE image")
    machine = struct.unpack_from("<H", data, pe + 4)[0]
    magic = struct.unpack_from("<H", data, pe + 24)[0]
    base = struct.unpack_from("<Q", data, pe + 24 + 24)[0] if magic == 0x20b else struct.unpack_from(
        "<I", data, pe + 24 + 28)[0]
    arch = {0x14c: "i386", 0x8664: "x86-64", 0xaa64: "arm64"}.get(machine, "machine %#x" % machine)
    return arch, base


def read_types(dbghelp, hprocess, exe, base):
    callback_type = ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.POINTER(SYMBOL_INFOW), ctypes.c_ulong, ctypes.c_void_p)
    types = []

    @callback_type
    def on_type(symbol_ptr, _size, _context):
        symbol = symbol_ptr.contents
        if symbol.Tag != SymTagUDT or symbol.Size == 0:
            return 1
        address = ctypes.cast(symbol_ptr, ctypes.c_void_p).value
        name = symbol_name(symbol, address)
        if name and "\t" not in name and "\n" not in name:
            types.append((symbol.TypeIndex, symbol.Size, name))
        return 1

    if not dbghelp.SymInitializeW(hprocess, None, 0):
        raise Failure("dbghelp could not initialise")
    try:
        if not dbghelp.SymLoadModuleExW(hprocess, None, exe, None, base, 0, None,
                                        SYMOPT_DEBUG | SYMOPT_INCLUDE_32BIT_MODULES):
            raise Failure("dbghelp could not load %s (and its PDB beside it)" % exe)
        if not dbghelp.SymEnumTypesW(hprocess, base, ctypes.cast(on_type, ctypes.c_void_p), None):
            raise Failure("dbghelp could not enumerate the PDB's types")

        def info(type_id, kind, struct_type):
            out = struct_type()
            if not dbghelp.SymGetTypeInfo(hprocess, base, type_id, kind, ctypes.byref(out)):
                return None
            return out.value

        def sym_name(type_id):
            pointer = ctypes.c_wchar_p()
            if not dbghelp.SymGetTypeInfo(hprocess, base, type_id, TI_GET_SYMNAME, ctypes.byref(pointer)):
                return None
            return pointer.value.rstrip("\x00") if pointer.value else None

        def children(type_id):
            count = info(type_id, TI_GET_CHILDRENCOUNT, ctypes.c_ulong)
            if not count:
                return []
            # TI_FINDCHILDREN_PARAMS: Count, Start, then ChildId[count] (each ULONG)
            size = 8 + 4 * count
            buffer = ctypes.create_string_buffer(size)
            ctypes.memmove(buffer, struct.pack("<II", count, 0), 8)
            if not dbghelp.SymGetTypeInfo(hprocess, base, type_id, TI_FINDCHILDREN, buffer):
                return []
            values = struct.unpack_from("<%dI" % count, buffer, 8)
            return list(values)

        # One record per name: the first complete type of that name in type order, as a C++ debugger sees it.
        classes = {}
        for type_id, size, name in sorted(types):
            if name in classes:
                continue
            members = []
            bases = []
            for child in children(type_id):
                tag = info(child, TI_GET_SYMTAG, ctypes.c_ulong)
                if tag == SymTagData:
                    offset = info(child, TI_GET_OFFSET, ctypes.c_ulong)
                    member = sym_name(child)
                    if offset is None or not member:
                        continue
                    if member.startswith("__unnamed") or member.startswith("<unnamed") or member.startswith("~"):
                        continue
                    members.append((member, offset))
                elif tag == SymTagBaseClass:
                    offset = info(child, TI_GET_OFFSET, ctypes.c_ulong) or 0
                    base_name = sym_name(child)
                    if not base_name:
                        base_type = info(child, TI_GET_TYPE, ctypes.c_ulong)
                        base_name = sym_name(base_type) if base_type else None
                    if base_name:
                        bases.append((base_name, offset))
            # a complete record must have a field list (at least one field or base, or methods/static members)
            if not children(type_id) and size > 1:
                continue
            seen = set()
            fields = []
            for member, offset in members:
                if member in seen:
                    continue
                seen.add(member)
                fields.append((member, offset))
            classes[name] = (size, fields, bases)
        return classes
    finally:
        dbghelp.SymCleanup(hprocess)


def write(exe, symbols_path=None, output=None, quiet=False):
    if not os.path.exists(exe):
        raise Failure("no %s" % exe)
    with open(exe, "rb") as f:
        data = f.read()
    arch, base = pe_identity(data)
    output = output or (exe[:-4] + ".layouts.txt" if exe.lower().endswith(".exe") else exe + ".layouts.txt")
    header = None
    if symbols_path and os.path.exists(symbols_path):
        with open(symbols_path, encoding="utf-8", errors="replace") as f:
            header = f.readline().rstrip("\r\n")
    if not header:
        digest = hashlib.sha256(data).hexdigest()
        header = "# %s %s PE, base %#x, sha256 %s" % (os.path.basename(exe), arch, base, digest)
    pdb_name = os.path.basename(exe[:-4] + ".pdb") if exe.lower().endswith(".exe") else os.path.basename(exe)
    dbghelp, hprocess = load_dbghelp()
    classes = read_types(dbghelp, hprocess, exe, base)
    if not classes:
        raise Failure("no class layouts found for %s" % exe)
    with open(output, "w", encoding="utf-8", newline="\n") as out:
        out.write(header + "\n")
        out.write("# Generated from %s by tools/layouts.py: fields are byte offsets from the object pointer;\n" % pdb_name)
        out.write("# a derived class's fields already include its bases; static members and methods are not listed.\n")
        fields_count = bases_count = 0
        for name in sorted(classes):
            size, fields, bases = classes[name]
            out.write("class\t%s\t%d\n" % (name, size))
            for member, offset in fields:
                out.write("field\t%s\t%s\t%d\n" % (name, member, offset))
                fields_count += 1
            for base_name, offset in bases:
                out.write("base\t%s\t%s\t%d\n" % (name, base_name, offset))
                bases_count += 1
    if not quiet:
        print("%s: %d classes, %d fields, %d bases" % (output, len(classes), fields_count, bases_count))
    return output


def run(exe, symbols_path=None, quiet=False):
    """Write exe's layouts file; returns True and has printed why not on failure."""
    try:
        write(exe, symbols_path, quiet=quiet)
        return True
    except (Failure, OSError, struct.error, ValueError) as e:
        print("the layouts file of %s wasn't written: %s" % (exe, e))
        return False


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("exe")
    parser.add_argument("--symbols", help="symbols file of the same build: its first line becomes the header")
    parser.add_argument("-o", "--output")
    parser.add_argument("--quiet", action="store_true")
    args = parser.parse_args()
    try:
        write(args.exe, args.symbols, args.output, args.quiet)
    except (Failure, OSError, struct.error, ValueError) as e:
        sys.exit("the layouts file wasn't written: %s" % e)
    return 0


if __name__ == "__main__":
    sys.exit(main())
