#!/usr/bin/env python3
"""Write the SDK's proposed v1 game manifest for one exact executable.

usage: game_manifest.py <exe> [--map <map>] [--pdb <pdb>] [--debug <dwarf|dSYM>]
       [-o <file>] [--target-triple <triple>] [--source-revision <revision>]
       [--no-debug] [--require-complete]

The default output is <exe without .exe>.modding.txt.  Linker output supplies
symbols and RVAs; an optional PDB or DWARF reader supplies layouts.  Missing
or unsupported debug information produces an honest partial manifest rather
than guessed types, offsets, signatures, or vtable slots.
"""
import argparse
import os
import struct
import sys

from game_manifest_debug import DebugModel, default_stem, load_debug
from game_manifest_image import ImageFailure, collect


GENERATOR_VERSION = "1"


def quote(value):
    """A manifest string, using only the escapes in the v1 specification."""
    text = str(value)
    if any(ord(char) < 0x20 and char not in "\n\t" for char in text) or "\x7f" in text:
        raise ValueError(f"string contains a control character: {text!r}")
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\t", "\\t") + '"'


def boolean(value):
    return "true" if value else "false"


def hexadecimal(value):
    return f"0x{value:x}"


def optional_string(value):
    return quote(value) if value is not None else "-"


def _type_order(item):
    return (not bool(item.get("complete")), item.get("size") is None,
            -len(item.get("fields", ())), -len(item.get("bases", ())),
            -len(item.get("values", ())), item.get("underlying") is None,
            str(item.get("ref") or ""))


def _type_fingerprint(item, identities):
    kind = item.get("kind")
    if kind in ("class", "struct", "union"):
        fields = tuple(sorted(repr((field.get("name"), field.get("offset"), field.get("type"),
                                    field.get("access"), field.get("bit_offset"), field.get("bit_width"),
                                    field.get("anonymous"))) for field in item.get("fields", ())))
        bases = tuple(sorted(repr((identities.get(base.get("ref"), base.get("ref")),
                                   base.get("offset"), base.get("virtual")))
                             for base in item.get("bases", ())))
        return item.get("size"), item.get("align"), fields, bases
    if kind == "enum":
        values = tuple(sorted(repr((value.get("name"), value.get("value")))
                              for value in item.get("values", ())))
        return item.get("size"), item.get("align"), item.get("underlying"), values
    if kind == "typedef":
        return item.get("size"), item.get("align"), item.get("underlying")
    return item.get("size"), item.get("align")


def _function_fingerprint(item):
    return (item.get("owner_ref"), item.get("name"), item.get("access"), item.get("static"),
            item.get("virtual"), item.get("convention"), item.get("return"),
            tuple(item.get("params") or ()), item.get("kind"), item.get("rva"))


def _function_order(item):
    known_vtable = bool(item.get("virtual") and item.get("vtable_ref") and item.get("slot") is not None)
    return (item.get("return") is None, item.get("params") is None, not known_vtable,
            not bool(item.get("virtual")), repr(_function_fingerprint(item)),
            str(item.get("vtable_ref") or ""), item.get("slot") is None,
            item.get("slot") if item.get("slot") is not None else -1)


def _vtable_fingerprint(item):
    slots = tuple(sorted(repr((slot.get("index"), slot.get("symbol"))) for slot in item.get("slots", ())))
    return item.get("for_base_ref"), item.get("complete"), item.get("rtti"), item.get("offset_to_top"), slots


def _vtable_order(item):
    slots = item.get("slots", ())
    return (not bool(item.get("complete")), -len(slots),
            any(slot.get("symbol") == "unknown" for slot in slots),
            item.get("rtti") is None, item.get("offset_to_top") is None,
            repr(_vtable_fingerprint(item)), str(item.get("ref") or ""))


def _canonicalize_debug(debug):
    """Collapse repeated debug definitions and keep all references coherent."""
    if not (debug.types or debug.functions or debug.globals or debug.vtables):
        return
    identities = {item["ref"]: (item.get("kind"), item.get("name")) for item in debug.types}
    groups = {}
    for item in debug.types:
        groups.setdefault((item.get("kind"), item.get("name")), []).append(item)
    type_refs = {}
    types = []
    for (kind, name), group in groups.items():
        canonical = min(group, key=_type_order)
        for item in group:
            type_refs[item["ref"]] = canonical["ref"]
        complete = [item for item in group if item.get("complete")]
        if len(complete) > 1 and len({_type_fingerprint(item, identities) for item in complete}) > 1:
            debug.warn(f"type {name} has conflicting complete definitions; using {canonical['ref']}")
        types.append(canonical)
    debug.types = types

    def type_ref(ref):
        return type_refs.get(ref, ref)

    for item in types:
        for base in item.get("bases", ()):
            base["ref"] = type_ref(base.get("ref"))
    for collection in (debug.functions, debug.globals, debug.vtables):
        for item in collection:
            if item.get("owner_ref") is not None:
                item["owner_ref"] = type_ref(item["owner_ref"])
            if item.get("for_base_ref") is not None:
                item["for_base_ref"] = type_ref(item["for_base_ref"])

    function_groups = {}
    for index, item in enumerate(debug.functions):
        symbol = item.get("symbol")
        key = (symbol, item.get("rva")) if symbol else ("__missing_function__", index)
        function_groups.setdefault(key, []).append(item)
    functions = []
    for symbol, group in function_groups.items():
        canonical = min(group, key=_function_order)
        if len(group) > 1 and len({_function_fingerprint(item) for item in group}) > 1:
            debug.warn(f"function {symbol} has conflicting debug definitions; using one deterministic record")
        functions.append(canonical)
    debug.functions = functions

    global_groups = {}
    for index, item in enumerate(debug.globals):
        symbol = item.get("symbol")
        key = (symbol, item.get("rva")) if symbol else ("__missing_global__", index)
        global_groups.setdefault(key, []).append(item)
    globals_ = []
    for symbol, group in global_groups.items():
        canonical = min(group, key=lambda item: (item.get("type") is None, item.get("size") is None,
                                                 repr((item.get("name"), item.get("owner_ref"), item.get("access")))))
        def fingerprint(item):
            return (item.get("name"), item.get("type"), item.get("size"),
                    item.get("owner_ref"), item.get("access"), item.get("rva"))
        if len(group) > 1 and len({fingerprint(item) for item in group}) > 1:
            debug.warn(f"global {symbol} has conflicting debug definitions; using one deterministic record")
        globals_.append(canonical)
    debug.globals = globals_

    vtable_groups = {}
    for index, item in enumerate(debug.vtables):
        if item.get("owner_ref") is None or item.get("rva") is None or item.get("address_point") is None:
            key = ("__invalid_vtable__", index)
        else:
            key = (item.get("owner_ref"), item.get("rva"), item.get("address_point"), item.get("for_base_ref"))
        vtable_groups.setdefault(key, []).append(item)
    vtable_refs = {}
    vtables = []
    for key, group in vtable_groups.items():
        canonical = min(group, key=_vtable_order)
        for item in group:
            vtable_refs[item["ref"]] = canonical["ref"]
        if len(group) > 1 and len({_vtable_fingerprint(item) for item in group}) > 1:
            debug.warn(f"vtable {canonical['ref']} has conflicting debug definitions; using one deterministic record")
        vtables.append(canonical)
    debug.vtables = vtables
    for function in debug.functions:
        if function.get("vtable_ref") in vtable_refs:
            function["vtable_ref"] = vtable_refs[function["vtable_ref"]]


class ManifestRenderer:
    def __init__(self, image, symbols, debug, target_triple=None, source_revision="unknown",
                 generator_version=GENERATOR_VERSION):
        self.image = image
        self.symbols = symbols
        self._symbols_by_name = {}
        for record in symbols.records:
            self._symbols_by_name.setdefault(record["name"], []).append(record)
        self.debug = debug or DebugModel("none")
        _canonicalize_debug(self.debug)
        self.target_triple = target_triple or image.triple
        self.source_revision = source_revision or "unknown"
        self.generator_version = generator_version
        self.warnings = list(symbols.warnings) + list(self.debug.warnings)
        self.symbols_complete = False
        self.layout_complete = self.debug.kind != "none" and self.debug.complete
        self.type_ids = {}
        self.function_ids = {}
        self.vtable_ids = {}
        self.global_ids = {}
        self.types = []
        self.functions = []
        self.vtables = []
        self.globals = []

    def warn(self, message):
        self.warnings.append(message)
        self.layout_complete = False

    @staticmethod
    def _owner_name(ref, types_by_ref):
        item = types_by_ref.get(ref)
        return item["name"] if item else ""

    def _symbol_for(self, record):
        candidates = list(self._symbols_by_name.get(record["symbol"], ()))
        if len({candidate["rva"] for candidate in candidates}) > 1:
            return None
        if "rva" in record:
            at_address = [r for r in candidates if r["rva"] == record["rva"]]
            if not at_address:
                return None
            candidates = at_address
        if len(candidates) == 1:
            return candidates[0]
        if not candidates:
            return None
        # Conflicting names are retained in [symbols] so consumers can reject
        # the ambiguity.  Do not attach type metadata to every address.
        return None

    def prepare(self):
        if not self.target_triple or self.target_triple == "unknown":
            raise ImageFailure("the target triple is unknown; pass --target-triple")
        valid_types = []
        for item in self.debug.types:
            if item["kind"] in ("enum", "typedef") and not item.get("underlying"):
                self.warn(f"{item['kind']} {item['name']} has no underlying type and was omitted")
                continue
            valid_types.append(item)
        self.debug.types = valid_types
        types_by_ref = {item["ref"]: item for item in self.debug.types}
        self.types = sorted(self.debug.types, key=lambda item: (item["name"], item["kind"], item["ref"]))
        self.type_ids = {item["ref"]: f"t{index}" for index, item in enumerate(self.types)}
        valid_vtables = []
        for item in self.debug.vtables:
            if (item.get("owner_ref") not in self.type_ids or item.get("rva") is None or
                    item.get("address_point") is None or
                    (item.get("for_base_ref") is not None and item["for_base_ref"] not in self.type_ids)):
                self.warn(f"vtable {item['ref']} has an unknown owner, base, or address and was omitted")
                continue
            valid_vtables.append(item)
        self.vtables = sorted(valid_vtables,
                              key=lambda item: (self._owner_name(item.get("owner_ref"), types_by_ref),
                                                item.get("rva", -1), item.get("address_point", -1), item["ref"]))
        self.vtable_ids = {item["ref"]: f"v{index}" for index, item in enumerate(self.vtables)}

        def valid_function(item):
            if item.get("owner_ref") is not None and item["owner_ref"] not in self.type_ids:
                self.warn(f"function {item.get('symbol')} has an unknown owner and was omitted")
                return False
            if not item.get("symbol") or not item.get("return") or item.get("params") is None:
                self.warn(f"function {item.get('symbol')} lacks required fields and was omitted")
                return False
            symbol = self._symbol_for(item)
            if symbol is None or symbol.get("kind") not in ("function", "unknown"):
                self.warn(f"function {item.get('symbol')} has no unambiguous function linker symbol and was omitted")
                return False
            return True

        self.functions = sorted((item for item in self.debug.functions if valid_function(item)),
                                key=lambda item: (self._owner_name(item.get("owner_ref"), types_by_ref),
                                                  item["name"], item["symbol"], item.get("rva", -1), item["return"],
                                                  tuple(item["params"])))
        vtables_by_ref = {item["ref"]: item for item in self.vtables}
        for item in self.functions:
            if not item.get("virtual") or (item.get("vtable_ref") is not None and item.get("slot") is not None):
                continue
            owner = types_by_ref.get(item.get("owner_ref"))
            if owner is not None:
                owner["complete"] = False
            vtable = vtables_by_ref.get(item.get("vtable_ref"))
            if vtable is not None:
                vtable["complete"] = False
        self.function_ids = {item["ref"]: f"f{index}" for index, item in enumerate(self.functions)
                             if "ref" in item}
        # Backends use symbol/owner as their natural function identity.  Add a
        # stable internal ref for the renderer without changing the public model.
        for index, item in enumerate(self.functions):
            item.setdefault("ref", f"function:{item['symbol']}:{item.get('owner_ref')}:{index}")
            self.function_ids[item["ref"]] = f"f{index}"

        def valid_global(item):
            if item.get("owner_ref") is not None and item["owner_ref"] not in self.type_ids:
                self.warn(f"global {item.get('name')} has an unknown owner and was omitted")
                return False
            if not all(item.get(key) is not None for key in ("name", "symbol", "type", "size", "access")):
                self.warn(f"global {item.get('name')} lacks required fields and was omitted")
                return False
            symbol = self._symbol_for(item)
            if symbol is None or symbol.get("kind") not in ("object", "unknown"):
                self.warn(f"global {item.get('name')} has no unambiguous object linker symbol and was omitted")
                return False
            return True

        self.globals = sorted((item for item in self.debug.globals if valid_global(item)),
                              key=lambda item: (item["name"], item["symbol"], item.get("rva", -1)))
        for index, item in enumerate(self.globals):
            item.setdefault("ref", f"global:{item['symbol']}:{item.get('owner_ref')}:{index}")
            self.global_ids[item["ref"]] = f"g{index}"

        # Attach debug type/owner/access information to the exact object symbol
        # when possible, and make function/object kinds explicit.
        for item in self.functions:
            symbol = self._symbol_for(item)
            if symbol and symbol.get("kind") == "unknown":
                symbol["kind"] = "function"
        for item in self.globals:
            symbol = self._symbol_for(item)
            if not symbol:
                continue
            if symbol.get("kind") == "unknown":
                symbol["kind"] = "object"
            symbol["type"] = item["type"]
            symbol["size"] = item["size"]
            symbol["owner"] = self.type_ids.get(item.get("owner_ref"), "-")
            symbol["access"] = item["access"]

        for item in self.types:
            if not item.get("complete", False):
                self.layout_complete = False
            for base in item.get("bases", []):
                if base.get("ref") not in self.type_ids:
                    self.warn(f"type {item['name']} has an unknown base and was omitted")
            if item["kind"] in ("class", "struct", "union") and item.get("size") is None and item.get("complete"):
                self.warn(f"type {item['name']} is complete but has no size")
        for item in self.vtables:
            if item.get("owner_ref") not in self.type_ids:
                self.warn(f"vtable {item['ref']} has an unknown owner and was omitted")
            if not item.get("complete", False):
                self.layout_complete = False
            if item.get("rva") is None or item.get("address_point") is None:
                self.warn(f"vtable {item['ref']} has no complete RVA/address point")

    def _render_symbols(self, lines):
        lines.extend(["", "[symbols]"])
        records = sorted(self.symbols.records, key=lambda r: (r["name"], r["rva"], r.get("kind") or "",
                                                               r.get("section") or ""))
        for record in records:
            parts = ["symbol", f"rva={hexadecimal(record['rva'])}", f"name={quote(record['name'])}",
                     f"kind={record.get('kind') or 'unknown'}"]
            if record.get("size") is not None:
                parts.append(f"size={record['size']}")
            for key in ("binding", "visibility"):
                if record.get(key):
                    parts.append(f"{key}={record[key]}")
            if record.get("section"):
                parts.append(f"section={quote(record['section'])}")
            if record.get("type"):
                parts.append(f"type={quote(record['type'])}")
            if record.get("owner"):
                parts.append(f"owner={record['owner']}")
            if record.get("access"):
                access = "-" if record["access"] == "none" else record["access"]
                parts.append(f"access={access}")
            lines.append(" ".join(parts))

    def _render_types(self, lines):
        types_by_ref = {item["ref"]: item for item in self.types}
        for item in self.types:
            if item["kind"] in ("enum", "typedef") and not item.get("underlying"):
                self.warn(f"{item['kind']} {item['name']} has no underlying type and was omitted")
                continue
            identifier = self.type_ids[item["ref"]]
            lines.extend(["", f"[type {identifier}]", f"kind={item['kind']}", f"name={quote(item['name'])}",
                          f"complete={boolean(item.get('complete', False))}"])
            if item.get("size") is not None:
                lines.append(f"size={item['size']}")
            if item.get("align") is not None:
                lines.append(f"align={item['align']}")
            if item["kind"] in ("class", "struct", "union"):
                bases = sorted(item.get("bases", []), key=lambda base: (base.get("offset") == "unknown",
                                                                       base.get("offset", -1), base["ref"]))
                for base in bases:
                    if base.get("ref") not in self.type_ids:
                        continue
                    offset = "unknown" if base.get("offset") == "unknown" else hexadecimal(base["offset"])
                    lines.append(f"base type={self.type_ids[base['ref']]} offset={offset} "
                                 f"virtual={boolean(base.get('virtual', False))}")
                fields = sorted(item.get("fields", []), key=lambda field: (field["name"], field["offset"]))
                for field in fields:
                    if not all(field.get(key) is not None for key in ("name", "offset", "type", "access")):
                        self.warn(f"field in {item['name']} lacks required fields and was omitted")
                        continue
                    record = (f"field name={quote(field['name'])} offset={hexadecimal(field['offset'])} "
                              f"type={quote(field['type'])} access={field['access']}")
                    if field.get("bit_offset") is not None:
                        record += f" bit_offset={field['bit_offset']}"
                    if field.get("bit_width") is not None:
                        record += f" bit_width={field['bit_width']}"
                    lines.append(record)
            elif item["kind"] == "enum":
                lines.append(f"underlying={quote(item['underlying'])}")
                for value in sorted(item.get("values", []), key=lambda value: (value["value"], value["name"])):
                    lines.append(f"value name={quote(value['name'])} value={value['value']}")
            elif item["kind"] == "typedef":
                lines.append(f"underlying={quote(item['underlying'])}")

    def _render_functions(self, lines):
        for item in self.functions:
            identifier = self.function_ids[item["ref"]]
            owner = self.type_ids.get(item.get("owner_ref"), "-") if item.get("owner_ref") is not None else "-"
            lines.extend(["", f"[function {identifier}]", f"owner={owner}", f"name={quote(item['name'])}",
                          f"symbol={quote(item['symbol'])}", f"access={item['access']}",
                          f"static={boolean(item['static'])}", f"virtual={boolean(item['virtual'])}",
                          f"convention={item.get('convention') or 'default'}", f"return={quote(item['return'])}"])
            for index, parameter in enumerate(item["params"]):
                lines.append(f"param {index}={quote(parameter)}")
            vtable = self.vtable_ids.get(item.get("vtable_ref"), "-") if item.get("vtable_ref") else "-"
            slot = str(item["slot"]) if vtable != "-" and item.get("slot") is not None else "-"
            lines.extend([f"vtable={vtable}", f"slot={slot}", f"thunk={optional_string(item.get('thunk'))}",
                          f"kind={item.get('kind') or 'regular'}"])
            if item["virtual"] and (vtable == "-" or item.get("slot") is None):
                self.warn(f"virtual method {item['symbol']} has no known vtable/slot")

    def _render_vtables(self, lines):
        for item in self.vtables:
            if item.get("owner_ref") not in self.type_ids or item.get("rva") is None or item.get("address_point") is None:
                continue
            identifier = self.vtable_ids[item["ref"]]
            owner = self.type_ids[item["owner_ref"]]
            for_base = self.type_ids.get(item.get("for_base_ref"), "-") if item.get("for_base_ref") else "-"
            lines.extend(["", f"[vtable {identifier}]", f"owner={owner}", f"for_base={for_base}",
                          f"rva={hexadecimal(item['rva'])}", f"address_point={hexadecimal(item['address_point'])}",
                          f"complete={boolean(item.get('complete', False))}",
                          f"rtti={optional_string(item.get('rtti'))}",
                          f"offset_to_top={item['offset_to_top'] if item.get('offset_to_top') is not None else '-'}"])
            for slot in sorted(item.get("slots", []), key=lambda slot: slot["index"]):
                symbol = slot.get("symbol")
                lines.append(f"slot {slot['index']}=unknown" if symbol == "unknown" else
                             f"slot {slot['index']}={quote(symbol)}")

    def _render_globals(self, lines):
        for item in self.globals:
            identifier = self.global_ids[item["ref"]]
            owner = self.type_ids.get(item.get("owner_ref"), "-") if item.get("owner_ref") is not None else "-"
            lines.extend(["", f"[global {identifier}]", f"name={quote(item['name'])}",
                          f"symbol={quote(item['symbol'])}", f"type={quote(item['type'])}",
                          f"size={item['size']}", f"owner={owner}", f"access={item['access']}"])

    def render(self):
        self.prepare()
        debug_info = {"pdb": "pdb", "dwarf": "dwarf"}.get(self.debug.kind, "none")
        symbols_complete = self.symbols.complete and bool(self.symbols.records)
        self.symbols_complete = symbols_complete
        lines = ["[manifest]", "format_version=1", 'generator="sa_modern"',
                 f"generator_version={quote(self.generator_version)}", f"target_triple={quote(self.target_triple)}",
                 f"build_id={quote(self.image.sha256)}",
                 f"source_revision={quote(self.source_revision) if self.source_revision != 'unknown' else 'unknown'}",
                 f"debug_info={debug_info}", f"symbols_complete={boolean(symbols_complete)}",
                 f"layout_complete={boolean(self.layout_complete)}"]
        lines.extend(["", "[abi]", f"os={quote(self.image.os)}", f"arch={quote(self.image.arch)}",
                      f"exe_format={self.image.format}", f"pointer_size={self.image.pointer_size}",
                      f"endian={self.image.endian}", f"bit_order={self.image.bit_order}",
                      f"relocatable={boolean(self.image.relocatable)}", f"image_base={hexadecimal(self.image.base)}",
                      f"c_abi={self.image.c_abi}", f"cpp_abi={self.image.cpp_abi}",
                      f"member_abi={self.image.member_abi}", f"vtable_abi={self.image.vtable_abi}",
                      f"name_mangling={self.image.name_mangling}"])
        self._render_symbols(lines)
        self._render_types(lines)
        self._render_functions(lines)
        self._render_vtables(lines)
        self._render_globals(lines)
        # Rendering can discover a bad optional reference after the header was
        # composed; update the flag in place before returning the text.
        lines[9] = f"layout_complete={boolean(self.layout_complete)}"
        return "\n".join(lines) + "\n"

    @property
    def counts(self):
        return {"symbols": len(self.symbols.records), "types": len(self.types), "functions": len(self.functions),
                "vtables": len(self.vtables), "globals": len(self.globals)}


def render_manifest(image, symbols, debug, **kwargs):
    renderer = ManifestRenderer(image, symbols, debug, **kwargs)
    return renderer.render(), renderer


def default_output(exe, universal=False, arch=None):
    """Keep an app bundle's manifest outside its signed resources."""
    output = default_stem(exe) + ".modding.txt"
    normalized = exe.replace("\\", "/")
    if ".app/" in normalized:
        app_root = normalized.split(".app/", 1)[0] + ".app"
        app_name = os.path.basename(app_root)
        if app_name.endswith(".app"):
            app_name = app_name[:-4]
        output = os.path.join(os.path.dirname(app_root), app_name + ".modding.txt")
    if universal:
        suffix = ".modding.txt"
        if output.endswith(suffix):
            output = output[:-len(suffix)] + f".{arch}" + suffix
        else:
            output += f".{arch}"
    return output


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("exe")
    parser.add_argument("--map", help="the linker's map for a PE executable")
    parser.add_argument("--pdb", help="the PDB for a PE executable")
    parser.add_argument("--debug", help="a DWARF file or dSYM for ELF/Mach-O")
    parser.add_argument("--dsym", help="a dSYM bundle for Mach-O")
    parser.add_argument("-o", "--output", help="output manifest (default: beside the exe, or beside a .app bundle)")
    parser.add_argument("--target-triple", help="explicit target triple when it cannot be inferred")
    parser.add_argument("--source-revision", default="unknown")
    parser.add_argument("--generator-version", default=GENERATOR_VERSION)
    parser.add_argument("--arch", help="architecture slice for a universal Mach-O input")
    parser.add_argument("--no-debug", action="store_true", help="write symbols and ABI only")
    parser.add_argument("--require-complete", action="store_true", help="fail after writing if either completeness flag is false")
    parser.add_argument("--llvm-pdbutil", help="explicit llvm-pdbutil path")
    parser.add_argument("--llvm-dwarfdump", help="explicit llvm-dwarfdump path")
    args = parser.parse_args(argv)
    try:
        image, symbols = collect(args.exe, args.map or default_stem(args.exe) + ".map", args.arch)
        output = args.output or default_output(args.exe, image.universal, image.arch)
        debug = load_debug(image, symbols, pdb=args.pdb, dwarf=args.debug, dsym=args.dsym,
                           no_debug=args.no_debug, pdb_tool=args.llvm_pdbutil, dwarf_tool=args.llvm_dwarfdump)
        text, renderer = render_manifest(image, symbols, debug, target_triple=args.target_triple,
                                         source_revision=args.source_revision,
                                         generator_version=args.generator_version)
        with open(output, "w", encoding="utf-8", newline="\n") as stream:
            stream.write(text)
    except (ImageFailure, OSError, struct.error, ValueError) as error:
        print(f"the manifest of {args.exe} wasn't written: {error}", file=sys.stderr)
        return 1
    counts = renderer.counts
    print(f"{output}: {counts['symbols']} symbols, {counts['types']} types, {counts['functions']} functions, "
          f"{counts['vtables']} vtables, {counts['globals']} globals "
          f"(symbols_complete={renderer.symbols_complete}, layout_complete={renderer.layout_complete})")
    for warning in renderer.warnings[:20]:
        print(f"warning: {warning}", file=sys.stderr)
    if len(renderer.warnings) > 20:
        print(f"warning: {len(renderer.warnings) - 20} more warnings", file=sys.stderr)
    if args.require_complete and not (renderer.symbols_complete and renderer.layout_complete):
        print("the manifest is incomplete; rerun without --require-complete to keep the partial file", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
