"""Read an executable's identity and linker symbols for the game manifest.

This module deliberately does not use linksymbols.py's output filters.  The
manifest describes the symbols available in the executable, while the older
symbols file remains a smaller, compatibility-oriented list.  All addresses
stored in records are RVAs; the image base is kept separately.
"""
import hashlib
import os
import re
import struct

import linksymbols


class ImageFailure(Exception):
    pass


def _bytes_text(data):
    """Decode a linker name without silently replacing invalid UTF-8."""
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError as error:
        raise ImageFailure(f"symbol name is not UTF-8: {error}")


def _c_string(data, offset):
    if offset < 0 or offset >= len(data):
        raise ImageFailure("string offset is outside the file")
    end = data.find(b"\0", offset)
    if end < 0:
        raise ImageFailure("unterminated string in the file")
    return _bytes_text(data[offset:end])


def _default_triple(fmt, arch):
    if fmt == "PE":
        return {"i386": "i386-pc-windows-msvc", "x86-64": "x86_64-pc-windows-msvc",
                "arm64": "aarch64-pc-windows-msvc"}.get(arch, "unknown")
    if fmt == "Mach-O":
        return {"x86-64": "x86_64-apple-macos", "arm64": "aarch64-apple-macos"}.get(arch, "unknown")
    return {"i386": "i386-pc-linux-gnu", "x86-64": "x86_64-pc-linux-gnu",
            "arm64": "aarch64-pc-linux-gnu"}.get(arch, "unknown")


def _abi(fmt, arch, pointer_size):
    """The ABI identifiers which can be established from the image format."""
    if fmt == "PE":
        c_abi = {4: "msvc-x86", 8: "msvc-x64"}.get(pointer_size, "msvc-arm64")
        return c_abi, "msvc", c_abi, "msvc", "msvc"
    c_abi = {"i386": "sysv-i386", "x86-64": "sysv-amd64", "arm64": "aapcs64"}.get(arch, "unknown")
    return c_abi, "itanium", c_abi, "itanium", "itanium"


class Image:
    def __init__(self, data, fmt, arch, pointer_size, base, relocatable):
        self.data = data
        self.sha256 = hashlib.sha256(data).hexdigest()
        self.format = fmt
        self.arch = arch
        self.pointer_size = pointer_size
        self.endian = "little"
        self.bit_order = "lsb0"
        self.base = base
        self.relocatable = relocatable
        self.os = {"PE": "windows", "Mach-O": "macos"}.get(fmt, "linux")
        self.triple = _default_triple(fmt, arch)
        (self.c_abi, self.cpp_abi, self.member_abi, self.vtable_abi,
         self.name_mangling) = _abi(fmt, arch, pointer_size)
        self.sections = []
        self.universal = False


class SymbolTable:
    """A collection of exact names and RVAs, with conservative lookup helpers."""

    def __init__(self):
        self.records = []
        self.complete = False
        self.warnings = []
        self._by_key = {}
        self._by_name = {}
        self._by_form = {}
        self._by_rva = {}

    def _index(self, record):
        self._by_name.setdefault(record["name"], []).append(record)
        self._by_form.setdefault(self._form(record["name"]), []).append(record)
        self._by_rva.setdefault(record["rva"], []).append(record)

    def warn(self, message):
        self.warnings.append(message)
        self.complete = False

    def add(self, name, rva, kind="unknown", size=None, binding=None, visibility=None, section=None):
        if not name or rva < 0:
            self.warn(f"skipped an invalid symbol {name!r} at {rva:#x}")
            return None
        # The v1 string syntax has no escape for the remaining control
        # characters.  LINK can emit pseudo-symbols with control bytes; keep
        # the manifest buildable and mark the symbol set incomplete rather than
        # changing the exact name.
        if any((ord(char) < 0x20 and char not in "\n\t") or ord(char) == 0x7f for char in name):
            self.warn(f"skipped a symbol with a control character {name!r}")
            return None
        key = (name, rva)
        record = self._by_key.get(key)
        if record is None:
            record = {"name": name, "rva": rva, "kind": kind, "size": size,
                      "binding": binding, "visibility": visibility, "section": section}
            self._by_key[key] = record
            self.records.append(record)
            self._index(record)
        else:
            # A map and a PDB can describe the same symbol.  Keep the known
            # metadata from either source, but never overwrite it with unknown.
            for field, value in (("kind", kind), ("size", size), ("binding", binding),
                                 ("visibility", visibility), ("section", section)):
                if record.get(field) in (None, "unknown") and value not in (None, "unknown"):
                    record[field] = value
        return record

    @staticmethod
    def _form(name):
        # COFF's C underscore and Mach-O's leading underscore are not part of
        # the source-level name.  Itanium names have the same issue.  Keep the
        # exact name in the record; this is only for matching debug records.
        while name.startswith("__Z"):
            name = name[1:]
        if name.startswith("_Z"):
            return name[1:]
        if name.startswith("_") and not name.startswith("?"):
            return name[1:]
        return name

    @staticmethod
    def _decorated(name):
        return name.startswith(("?", "_Z", "__Z")) or name.startswith("??")

    def resolve(self, name, kind=None, rva=None):
        """Resolve a debug name, returning None for absent or ambiguous names."""
        candidates = list(self._by_name.get(name, ()))
        if not candidates:
            form = self._form(name)
            candidates = list(self._by_form.get(form, ()))
        if kind is not None:
            compatible = [r for r in candidates if r["kind"] in (kind, "unknown")]
            if len(compatible) != len(candidates):
                return None
            candidates = compatible
        if not candidates:
            return None
        addresses = {r["rva"] for r in candidates}
        if len(addresses) != 1:
            return None
        if rva is not None:
            candidates = [r for r in candidates if r["rva"] == rva]
            if not candidates:
                return None
        # Aliases at one address are all valid.  Prefer a decorated linker name
        # over a source-level PDB name, then use lexical order for determinism.
        candidates.sort(key=lambda r: (not self._decorated(r["name"]), r["name"]))
        return candidates[0]

    def at_rva(self, rva, kind=None):
        candidates = list(self._by_rva.get(rva, ()))
        if kind is not None:
            compatible = [r for r in candidates if r["kind"] in (kind, "unknown")]
            if len(compatible) != len(candidates):
                return None
            candidates = compatible
        if not candidates:
            return None
        candidates.sort(key=lambda r: (not self._decorated(r["name"]), r["name"]))
        return candidates[0]

    def at_rva_unique(self, rva, kind=None):
        """Return an address match only when no alias or kind is ambiguous."""
        candidates = list(self._by_rva.get(rva, ()))
        if kind is not None:
            compatible = [r for r in candidates if r["kind"] in (kind, "unknown")]
            if len(compatible) != len(candidates):
                return None
            candidates = compatible
        return candidates[0] if len(candidates) == 1 else None


def _pe_sections(data, pe):
    count = struct.unpack_from("<H", data, pe + 6)[0]
    optional_size = struct.unpack_from("<H", data, pe + 20)[0]
    at = pe + 24 + optional_size
    result = []
    for index in range(count):
        offset = at + index * 40
        name = data[offset:offset + 8].split(b"\0", 1)[0].decode("ascii", "replace")
        virtual_size, rva = struct.unpack_from("<II", data, offset + 8)
        raw_size, raw_offset = struct.unpack_from("<II", data, offset + 16)
        result.append({"number": index + 1, "name": name, "rva": rva, "size": virtual_size,
                       "raw_size": raw_size, "raw_offset": raw_offset})
    return result


def read_rva(image, rva, size):
    """Read bytes at an RVA from a PE section, or return None if unmapped."""
    if image.format != "PE":
        return None
    for section in image.sections:
        if "raw_offset" not in section:
            continue
        start = section["rva"]
        if start <= rva and rva + size <= start + section["raw_size"]:
            offset = section["raw_offset"] + rva - start
            return image.data[offset:offset + size]
    return None


def _pe(data, map_path):
    arch, base, moves = linksymbols.pe_identity(data)
    pointer_size = 8 if struct.unpack_from("<H", data, struct.unpack_from("<I", data, 0x3c)[0] + 24)[0] == 0x20b else 4
    image = Image(data, "PE", arch, pointer_size, base, moves)
    pe = struct.unpack_from("<I", data, 0x3c)[0]
    image.sections = _pe_sections(data, pe)
    by_number = {section["number"]: section for section in image.sections}
    table = SymbolTable()
    if not map_path or not os.path.exists(map_path):
        table.warn(f"no {map_path or 'map'}, the link's map, to read the symbols from")
        return image, table
    found = 0
    with open(map_path, errors="replace") as stream:
        for line in stream:
            match = linksymbols.MSVC_LINE.match(line.rstrip())
            if not match or match[1] == "0000" or match[5].startswith("<"):
                continue
            address = int(match[4], 16)
            rva = address - base
            if rva < 0:
                table.warn(f"map symbol {match[3]} is below the image base")
                continue
            section = by_number.get(int(match[1], 16), {}).get("name")
            # The manifest uses the map's exact COFF linker name.  The legacy
            # symbols file's source-level underscore normalization is not an
            # identity and must not be mixed with raw PDB names.
            table.add(match[3], rva, section=section)
            found += 1
    table.complete = found != 0 and not table.warnings
    if not found:
        table.warn(f"no symbols found in {map_path}")
    return image, table


def _elf(data):
    if data[:4] != b"\x7fELF" or data[5] != 1 or data[4] not in (1, 2):
        raise ImageFailure("not a little-endian ELF file")
    wide = data[4] == 2
    header = "<HHIQQQIHHHHHH" if wide else "<HHIIIIIHHHHHH"
    (kind, machine, _, _, phoff, shoff, _, _, phentsize, phnum, shentsize,
     shnum, shstrndx) = struct.unpack_from(header, data, 16)
    arch = {3: "i386", 62: "x86-64", 183: "arm64"}.get(machine, f"machine {machine}")
    loads = []
    for index in range(phnum):
        at = phoff + index * phentsize
        if wide:
            p_type, _, _, vaddr = struct.unpack_from("<IIQQ", data, at)
        else:
            p_type, _, vaddr = struct.unpack_from("<III", data, at)
        if p_type == 1:
            loads.append(vaddr)
    base = min(loads) if loads else 0
    sections = []
    for index in range(shnum):
        at = shoff + index * shentsize
        if wide:
            values = struct.unpack_from("<IIQQQQIIQQ", data, at)
        else:
            values = struct.unpack_from("<IIIIIIIIII", data, at)
        sections.append({"name_offset": values[0], "type": values[1], "offset": values[4],
                         "size": values[5], "link": values[6], "entsize": values[9]})
    if shstrndx < len(sections):
        strings = sections[shstrndx]
        for section in sections:
            section["name"] = _c_string(data, strings["offset"] + section["name_offset"])
    else:
        for section in sections:
            section["name"] = ""
    image = Image(data, "ELF", arch, 8 if wide else 4, base, kind == 3)
    image.sections = sections
    table = SymbolTable()
    tables = [section for section in sections if section["type"] in (2, 11)]
    if not tables:
        table.warn("the ELF has no symbol table (stripped?)")
        return image, table
    bad = False
    found = 0
    for section in tables:
        if section["link"] >= len(sections) or not section["entsize"]:
            table.warn("an ELF symbol table has no string table or entries")
            bad = True
            continue
        strings = sections[section["link"]]
        for at in range(section["offset"] + section["entsize"], section["offset"] + section["size"],
                        section["entsize"]):
            try:
                if wide:
                    name_offset, info, other, shndx, value, size = struct.unpack_from("<IBBHQQ", data, at)
                else:
                    name_offset, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", data, at)
                if shndx == 0 or shndx >= 0xff00:
                    continue
                name = _c_string(data, strings["offset"] + name_offset)
                if not name:
                    continue
                symbol_type = info & 0xf
                if symbol_type == 6:  # STT_TLS: st_value is a TLS offset, not an image RVA
                    table.warn(f"TLS symbol {name} has no ordinary image RVA and was skipped")
                    bad = True
                    continue
                kind_name = {0: "unknown", 1: "object", 2: "function", 3: "section",
                             10: "function"}.get(symbol_type)
                if kind_name is None:
                    # File and other non-address records are not manifest symbols.
                    if symbol_type in (4, 5):
                        continue
                    bad = True
                    continue
                rva = value - base
                if rva < 0:
                    bad = True
                    continue
                binding = {0: "local", 1: "global", 2: "weak"}.get(info >> 4, "unknown")
                visibility = {0: "default", 1: "hidden", 2: "internal"}.get(other & 3, "unknown")
                section_name = sections[shndx]["name"] if shndx < len(sections) else None
                table.add(name, rva, kind_name, size, binding, visibility, section_name)
                found += 1
            except (ImageFailure, struct.error, IndexError):
                bad = True
    table.complete = found != 0 and not bad and not table.warnings
    if not found:
        table.warn("no address-bearing symbols found in the ELF")
    elif bad:
        table.warn("some ELF symbols could not be represented")
    return image, table


def _arch_matches(wanted, actual):
    aliases = {"x86_64": "x86-64", "amd64": "x86-64", "x86": "i386", "aarch64": "arm64"}
    return aliases.get(wanted, wanted) == actual


def _fat_macho(data, wanted_arch):
    is64 = data[:4] in (b"\xca\xfe\xba\xbf", b"\xbf\xba\xfe\xca")
    endian = ">" if data[0] == 0xca else "<"
    count = struct.unpack_from(endian + "I", data, 4)[0]
    entry_size = 32 if is64 else 20
    candidates = []
    for index in range(count):
        at = 8 + index * entry_size
        if at + entry_size > len(data):
            raise ImageFailure("the universal Mach-O architecture table is truncated")
        if is64:
            cpu, _, offset, size, _, _ = struct.unpack_from(endian + "IIQQII", data, at)
        else:
            cpu, _, offset, size, _ = struct.unpack_from(endian + "IIIII", data, at)
        arch = {7: "i386", 0x01000007: "x86-64", 12: "arm64", 0x0100000c: "arm64"}.get(cpu, f"CPU {cpu}")
        if wanted_arch is None or _arch_matches(wanted_arch, arch):
            candidates.append((arch, offset, size))
    if not candidates:
        raise ImageFailure(f"the universal Mach-O has no architecture matching {wanted_arch or 'any'}")
    if wanted_arch is None and len(candidates) != 1:
        raise ImageFailure("a universal Mach-O needs --arch; each slice gets its own manifest")
    arch, offset, size = candidates[0]
    if offset < 0 or size < 0 or offset + size > len(data):
        raise ImageFailure("the universal Mach-O slice is outside the file")
    image, table = _macho(data[offset:offset + size], arch)
    image.universal = True
    # Both slice manifests identify the exact universal executable, while
    # target_triple/arch distinguish the slice and its symbol addresses.
    image.sha256 = hashlib.sha256(data).hexdigest()
    return image, table


def _macho(data, wanted_arch=None):
    magics = {b"\xce\xfa\xed\xfe": ("<", False), b"\xcf\xfa\xed\xfe": ("<", True),
              b"\xfe\xed\xfa\xce": (">", False), b"\xfe\xed\xfa\xcf": (">", True)}
    if data[:4] in (b"\xca\xfe\xba\xbe", b"\xbe\xba\xfe\xca",
                    b"\xca\xfe\xba\xbf", b"\xbf\xba\xfe\xca"):
        return _fat_macho(data, wanted_arch)
    if data[:4] not in magics:
        raise ImageFailure("not a Mach-O file")
    endian, wide = magics[data[:4]]
    if endian != "<":
        raise ImageFailure("only little-endian Mach-O is supported")
    fields = struct.unpack_from(endian + ("IIIIIII" if wide else "IIIIII"), data, 4)
    cpu, _, _, ncmds, _, flags = fields[:6]
    cpu = {7: "i386", 0x01000007: "x86-64", 12: "arm64", 0x0100000c: "arm64"}.get(cpu, f"CPU {cpu}")
    if wanted_arch and not _arch_matches(wanted_arch, cpu):
        raise ImageFailure(f"Mach-O architecture {cpu} does not match {wanted_arch}")
    header_size = 32 if wide else 28
    image = Image(data, "Mach-O", cpu, 8 if wide else 4, 0, bool(flags & 0x200000))
    table = SymbolTable()
    sections = []
    load_addresses = []
    text_addresses = []
    symtab = None
    at = header_size
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from(endian + "II", data, at)
        if cmdsize < 8 or at + cmdsize > len(data):
            raise ImageFailure("invalid Mach-O load command")
        if cmd in (1, 0x19):
            segment_name = data[at + 8:at + 24].split(b"\0", 1)[0].decode("ascii", "replace")
            is64 = cmd == 0x19
            if is64:
                vmaddr = struct.unpack_from(endian + "Q", data, at + 24)[0]
                nsects = struct.unpack_from(endian + "I", data, at + 64)[0]
                section_at = at + 72
                section_size = 80
            else:
                vmaddr = struct.unpack_from(endian + "I", data, at + 24)[0]
                nsects = struct.unpack_from(endian + "I", data, at + 48)[0]
                section_at = at + 56
                section_size = 68
            load_addresses.append(vmaddr)
            if segment_name == "__TEXT":
                text_addresses.append(vmaddr)
            for index in range(nsects):
                section_offset = section_at + index * section_size
                name = data[section_offset:section_offset + 16].split(b"\0", 1)[0].decode("ascii", "replace")
                address = struct.unpack_from(endian + ("Q" if is64 else "I"), data, section_offset + 32)[0]
                section_flags = struct.unpack_from(endian + "I", data, section_offset + (64 if is64 else 56))[0]
                sections.append({"name": name, "address": address, "flags": section_flags})
        elif cmd == 2:
            symtab = struct.unpack_from(endian + "IIII", data, at + 8)
        at += cmdsize
    # __PAGEZERO is not part of the link-time image base.  PIE Mach-O images
    # commonly have it at zero while __TEXT starts at 0x100000000.
    image.base = min(text_addresses) if text_addresses else (min(load_addresses) if load_addresses else 0)
    image.sections = sections
    if symtab is None:
        table.warn("the Mach-O has no symbol table")
        return image, table
    symoff, nsyms, stroff, strsize = symtab
    found = 0
    bad = False
    entry_size = 16 if wide else 12
    for index in range(nsyms):
        at = symoff + index * entry_size
        try:
            if wide:
                name_offset, n_type, n_sect, n_desc, value = struct.unpack_from(endian + "IBBHQ", data, at)
            else:
                name_offset, n_type, n_sect, n_desc, value = struct.unpack_from(endian + "IBBHI", data, at)
            if n_type & 0x0e != 0x0e or n_sect == 0:
                continue
            name = _c_string(data, stroff + name_offset)
            if not name:
                continue
            rva = value - image.base
            if rva < 0:
                bad = True
                continue
            section = sections[n_sect - 1] if n_sect <= len(sections) else None
            instructional = section and section["flags"] & 0x80000400
            kind = "function" if instructional else "object"
            binding = "global" if n_type & 1 else "local"
            if n_desc & 0xc0:
                binding = "weak"
            table.add(name, rva, kind, binding=binding, section=section["name"] if section else None)
            found += 1
        except (ImageFailure, struct.error, IndexError):
            bad = True
    table.complete = found != 0 and not bad and not table.warnings
    if not found:
        table.warn("no address-bearing symbols found in the Mach-O")
    elif bad:
        table.warn("some Mach-O symbols could not be represented")
    return image, table


def collect(path, map_path=None, wanted_arch=None):
    """Return (Image, SymbolTable) for an executable, without writing anything."""
    with open(path, "rb") as stream:
        data = stream.read()
    if data[:4] == b"\x7fELF":
        image, table = _elf(data)
    elif data[:2] == b"MZ":
        image, table = _pe(data, map_path)
    else:
        image, table = _macho(data, wanted_arch)
    image.path = os.path.abspath(path)
    return image, table
