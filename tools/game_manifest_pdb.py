"""Read the manifest's structured records from llvm-pdbutil's CodeView dump."""
import re

from game_manifest_debug import Backend, DebugModel, DebugUnavailable, run_tool
from game_manifest_image import read_rva


TYPE_HEAD = re.compile(r"^\s+(0x[0-9A-Fa-f]+) \| (LF_[A-Z0-9_]+) \[size = \d+\](?: `(.*)`)?\s*$")
SYMBOL_HEAD = re.compile(r"^\s+(\d+) \| (S_[A-Z0-9_]+) \[size = \d+\](?: `(.*)`)?\s*$")
REF = re.compile(r"0x[0-9A-Fa-f]+")


def _backtick(text, key):
    match = re.search(re.escape(key) + r"\s*=\s*`([^`]*)`", text)
    return match.group(1) if match else None


def _value(lines, key):
    # Most attributes start a line.  CodeView also prints several on one line
    # (for example `return type = ..., param list = ...` and the class's
    # `vtable/base list/field list` line).  Stop at the next named attribute,
    # not at the end of the whole line.
    delimiter = r"(?=,\s*[A-Za-z_][A-Za-z0-9_ ]*\s*(?:=|:)|$)"
    pattern = re.compile(r"^\s*" + re.escape(key) + r"\s*(?:=|:)\s*(.*?)" + delimiter)
    embedded = re.compile(r"(?:^|,)\s*" + re.escape(key) + r"\s*(?:=|:)\s*(.*?)" + delimiter)
    for line in lines:
        match = pattern.match(line) or embedded.search(line)
        if match:
            return match.group(1).strip()
    return None


def _type_ref(text):
    """Return (type-record reference, displayed type expression), if present."""
    if not text:
        return None, None
    text = text.strip().strip("`").strip()
    match = REF.search(text)
    if not match:
        return None, None
    ref = match.group(0)
    start = text.find("(", match.end())
    if start < 0:
        return ref, None
    depth = 0
    for index in range(start, len(text)):
        if text[index] == "(":
            depth += 1
        elif text[index] == ")":
            depth -= 1
            if depth == 0:
                return ref, text[start + 1:index]
    return ref, None


def _ref_after(lines, key):
    value = _value(lines, key)
    if value is None:
        return None, None
    return _type_ref(value)


def _integer(text, key):
    if not text:
        return None
    match = re.search(re.escape(key) + r"(?:\s*=\s*|\s+)(-?(?:0x[0-9A-Fa-f]+|\d+))", text)
    if not match:
        return None
    value = match.group(1)
    return int(value, 0)


def _access(text):
    if not text:
        return None
    for access in ("public", "protected", "private"):
        if re.search(r"\b" + access + r"\b", text):
            return access
    return None


def _addr(lines):
    value = _value(lines, "addr")
    if not value:
        return None
    match = re.search(r"([0-9A-Fa-f]{4}):([0-9A-Fa-f]+)", value)
    return (int(match.group(1), 16), int(match.group(2), 16)) if match else None


def _vtable_owner(name):
    match = re.match(r"^\?\?_7(.+)@@6B@$", name or "")
    if not match:
        return None
    # MSVC decorates a qualified name from the innermost name outwards.
    return "::".join(reversed(match.group(1).split("@")))


def _vtable_ref(symbol):
    return f"pdb-vtable:{symbol['name']}:{symbol['rva']:x}"


def _static_candidates(static_members, record_name, type_ref=None, canonical=None):
    # A short name and a type are not owner evidence: an unqualified C global
    # can have the same spelling as a class's static data member.
    return [member for member in static_members if member["qualified"] == record_name]


def _shape_count(record):
    if not record or record["kind"] != "LF_VTSHAPE":
        return None
    chunks = []
    for line in record["lines"]:
        if "|" not in line:
            continue
        left = line.split("|", 1)[0]
        match = re.search(r":\s+([0-9A-Fa-f ]+)$", left)
        if match:
            chunks.append(match.group(1).replace(" ", ""))
    try:
        raw = bytes.fromhex("".join(chunks))
    except ValueError:
        return None
    # LF_VTSHAPE: leaf, record length, then a 16-bit method count.
    return int.from_bytes(raw[4:6], "little") if len(raw) >= 6 else None


def _slot_targets(image, symbols, rva, count, pointer_size):
    result = []
    for index in range(count):
        data = read_rva(image, rva + index * pointer_size, pointer_size)
        if data is None or len(data) != pointer_size:
            result.append("unknown")
            continue
        address = int.from_bytes(data, "little")
        if address < image.base:
            result.append("unknown")
            continue
        symbol = symbols.at_rva(address - image.base)
        result.append(symbol["name"] if symbol else "unknown")
    return result


def _parse_records(text):
    records = []
    section = None
    current = None
    for line in text.splitlines():
        if "Types (TPI Stream)" in line:
            section = "types"
            current = None
            continue
        if "Global Symbols" in line:
            section = "globals"
            current = None
            continue
        if "Public Symbols" in line:
            section = "publics"
            current = None
            continue
        if line.strip() == "Symbols" or line.startswith("Mod "):
            section = "symbols"
            current = None
            if line.startswith("Mod "):
                continue
        match = TYPE_HEAD.match(line) if section == "types" else None
        if match:
            current = {"kind": match.group(2), "ref": match.group(1), "name": match.group(3),
                       "lines": [], "section": section}
            records.append(current)
            continue
        match = SYMBOL_HEAD.match(line) if section in ("globals", "publics", "symbols") else None
        if match:
            current = {"kind": match.group(2), "ref": match.group(1), "name": match.group(3),
                       "lines": [], "section": section}
            records.append(current)
            continue
        if current is not None:
            current["lines"].append(line)
    return records


class PDBBackend(Backend):
    def run(self, path):
        tool = self.tool
        if not tool:
            raise DebugUnavailable("llvm-pdbutil is not available")
        text = run_tool(tool, ["dump", "--types", "--type-data", "--symbols", "--globals", "--publics", path])
        records = _parse_records(text)
        return self._model(records)

    def _model(self, records):
        model = DebugModel("pdb")
        types = [r for r in records if r["section"] == "types"]
        symbols = [r for r in records if r["section"] != "types"]
        by_ref = {r["ref"].lower(): r for r in types}
        forward = {}
        for record in types:
            options = _value(record["lines"], "options") or ""
            match = re.search(r"forward ref \(->\s*(0x[0-9A-Fa-f]+)\)", options)
            if match:
                forward[record["ref"].lower()] = match.group(1).lower()

        def canonical(ref):
            if not ref:
                return None
            ref = ref.lower()
            seen = set()
            while ref in forward and ref not in seen:
                seen.add(ref)
                ref = forward[ref]
            return ref

        def display_type(ref, displayed=None, seen=None):
            if displayed and displayed not in ("<no type>", "unknown"):
                return displayed
            ref = canonical(ref)
            if not ref:
                return None
            seen = set() if seen is None else seen
            if ref in seen:
                return None
            seen.add(ref)
            record = by_ref.get(ref)
            if record is None:
                return None
            kind = record["kind"]
            if record["name"] and kind not in ("LF_POINTER", "LF_PROCEDURE", "LF_MFUNCTION", "LF_ARGLIST"):
                return record["name"]
            lines = record["lines"]
            if kind == "LF_POINTER":
                referent, _ = _ref_after(lines, "referent")
                base = display_type(referent, seen=seen)
                if not base:
                    return None
                opts = _value(lines, "opts") or ""
                if "const" in opts:
                    base = "const " + base
                if "volatile" in opts:
                    base = "volatile " + base
                return base + " *"
            if kind in ("LF_PROCEDURE", "LF_MFUNCTION"):
                return_ref, _ = _ref_after(lines, "return type")
                return_type = display_type(return_ref, seen=seen)
                args_ref, _ = _ref_after(lines, "param list")
                params = self._parameters(args_ref, by_ref, canonical, display_type)
                if return_type is None or params is None:
                    return None
                return return_type + " (" + ", ".join(params) + ")"
            if kind == "LF_ARGLIST":
                params = self._parameters(record["ref"], by_ref, canonical, display_type)
                return "(" + ", ".join(params or []) + ")" if params is not None else None
            if kind == "LF_MODIFIER":
                referenced, _ = _ref_after(lines, "type")
                base = display_type(referenced, seen=seen)
                if not base:
                    return None
                opts = _value(lines, "opts") or ""
                return ("const " if "const" in opts else "") + ("volatile " if "volatile" in opts else "") + base
            if kind == "LF_ARRAY":
                element, _ = _ref_after(lines, "element type")
                base = display_type(element, seen=seen)
                count = _integer("\n".join(lines), "count")
                return f"{base}[{count}]" if base and count is not None else None
            return record["name"]

        # CodeView's simple type IDs are standardized by LLVM's TypeIndex.h.
        # They let global records retain their byte size even when the dump
        # does not print a separate size for a primitive type.
        primitive_sizes = {
            0x0003: 0, 0x0010: 1, 0x0020: 1, 0x0070: 1, 0x0071: 2,
            0x007a: 2, 0x007b: 4, 0x007c: 1, 0x0068: 1, 0x0069: 1,
            0x0011: 2, 0x0021: 2, 0x0072: 2, 0x0073: 2,
            0x0012: 4, 0x0022: 4, 0x0074: 4, 0x0075: 4,
            0x0013: 8, 0x0023: 8, 0x0076: 8, 0x0077: 8,
            0x0014: 16, 0x0024: 16, 0x0078: 16, 0x0079: 16,
            0x0046: 2, 0x0040: 4, 0x0045: 4, 0x0041: 8, 0x0043: 16,
            0x0030: 1, 0x0031: 2, 0x0032: 4, 0x0033: 8, 0x0034: 16,
        }

        def type_size(ref, seen=None):
            ref = canonical(ref)
            if not ref:
                return None
            try:
                number = int(ref, 16)
            except ValueError:
                return None
            if number < 0x1000:
                mode = number & 0x700
                if mode:
                    return {0x400: 4, 0x500: 6, 0x600: 8, 0x700: 16}.get(mode)
                return primitive_sizes.get(number & 0xff)
            record = by_ref.get(ref)
            if not record:
                return None
            seen = set() if seen is None else seen
            if ref in seen:
                return None
            seen.add(ref)
            options = _value(record["lines"], "options") or ""
            size = _integer(options, "sizeof")
            if size is not None:
                return size
            if record["kind"] == "LF_POINTER":
                return self.image.pointer_size
            if record["kind"] == "LF_MODIFIER":
                referenced, _ = _ref_after(record["lines"], "type")
                return type_size(referenced, seen)
            if record["kind"] == "LF_TYPEDEF":
                referenced, _ = _ref_after(record["lines"], "type")
                return type_size(referenced, seen)
            if record["kind"] == "LF_ARRAY":
                element, _ = _ref_after(record["lines"], "element type")
                count = _integer("\n".join(record["lines"]), "count")
                element_size = type_size(element, seen)
                return element_size * count if element_size is not None and count is not None else None
            return None

        # Index method metadata before making types or functions.  A method's
        # CodeView type record distinguishes overloads; its field-list entry
        # supplies access, static/virtual and the vtable offset.
        methods = {}
        static_members = []
        for record in types:
            if record["kind"] not in ("LF_CLASS", "LF_STRUCTURE", "LF_UNION"):
                continue
            if record["ref"].lower() in forward:
                continue
            field_ref, _ = _ref_after(record["lines"], "field list")
            field_record = by_ref.get(canonical(field_ref))
            if not field_record:
                continue
            class_ref = canonical(record["ref"])
            class_name = record["name"]
            for index, line in enumerate(field_record["lines"]):
                stripped = line.strip()
                if stripped.startswith("- LF_ONEMETHOD"):
                    name = _backtick(stripped, "name")
                    following = field_record["lines"][index + 1] if index + 1 < len(field_record["lines"]) else ""
                    type_text = _value([following], "type")
                    type_ref, _ = _type_ref(type_text)
                    attrs = _value([following], "attrs")
                    if name and type_ref:
                        metadata = {"owner_ref": class_ref, "type_ref": canonical(type_ref), "name": name,
                                    "access": _access(attrs), "static": "static" in (attrs or ""),
                                    "virtual": "virtual" in (attrs or ""),
                                    "vftable_offset": _integer(following, "vftable offset")}
                        methods[(class_ref, canonical(type_ref))] = metadata
                elif stripped.startswith("- LF_STMEMBER"):
                    name = _backtick(stripped, "name")
                    type_ref, _ = _type_ref(stripped)
                    if name and type_ref:
                        static_members.append({"owner_ref": class_ref, "owner_name": class_name, "name": name,
                                               "qualified": class_name + "::" + name if class_name else name,
                                               "type_ref": canonical(type_ref), "access": _access(stripped)})

        # Types: only named, representable records are emitted.  Forward
        # declarations without a definition remain honest opaque types.
        for record in types:
            kind = record["kind"]
            if kind not in ("LF_CLASS", "LF_STRUCTURE", "LF_UNION", "LF_ENUM", "LF_TYPEDEF"):
                continue
            if not record["name"]:
                model.warn(f"unnamed {kind} {record['ref']} was omitted")
                continue
            if record["ref"].lower() in forward and canonical(record["ref"]) != record["ref"].lower():
                continue
            ref = canonical(record["ref"])
            if ref != record["ref"].lower() and ref in by_ref:
                record = by_ref[ref]
            options = _value(record["lines"], "options") or ""
            size = _integer(options, "sizeof")
            align = _integer("\n".join(record["lines"]), "alignment")
            if kind in ("LF_CLASS", "LF_STRUCTURE", "LF_UNION"):
                item = {"ref": ref, "kind": {"LF_CLASS": "class", "LF_STRUCTURE": "struct",
                                               "LF_UNION": "union"}[kind],
                        "name": record["name"], "complete": size is not None and "forward ref" not in options,
                        "size": size, "align": align, "bases": [], "fields": []}
                field_ref, _ = _ref_after(record["lines"], "field list")
                field_record = by_ref.get(canonical(field_ref))
                if field_record:
                    lines = field_record["lines"]
                    for index, line in enumerate(lines):
                        stripped = line.strip()
                        if stripped.startswith("- LF_MEMBER"):
                            name = _backtick(stripped, "name")
                            type_ref, displayed = _type_ref(stripped)
                            offset = _integer(stripped, "offset")
                            access = _access(stripped)
                            expression = display_type(type_ref, displayed)
                            if not name or offset is None or not access or not expression:
                                model.warn(f"field in {record['name']} has no complete layout and was omitted")
                                continue
                            item["fields"].append({"name": name, "offset": offset, "type": expression,
                                                   "access": access})
                        elif stripped == "- LF_BCLASS" and index + 1 < len(lines):
                            following = lines[index + 1]
                            base_ref, _ = _type_ref(_value([following], "type"))
                            offset = _integer(following, "offset")
                            if not base_ref or offset is None:
                                model.warn(f"base in {record['name']} has no complete layout and was omitted")
                                continue
                            item["bases"].append({"ref": canonical(base_ref), "offset": offset,
                                                  "virtual": "virtual" in following})
                item["vtable_shape_ref"], _ = _ref_after(record["lines"], "vtable")
                if size is None:
                    model.warn(f"{record['name']} has no known size")
                model.types.append(item)
            elif kind == "LF_ENUM":
                underlying_ref, displayed = _ref_after(record["lines"], "underlying type")
                if not underlying_ref:
                    underlying_ref, displayed = _ref_after(record["lines"], "type")
                underlying = display_type(underlying_ref, displayed)
                values = []
                field_ref, _ = _ref_after(record["lines"], "field list")
                field_record = by_ref.get(canonical(field_ref))
                if field_record:
                    for line in field_record["lines"]:
                        if "LF_ENUMERATE" not in line:
                            continue
                        name = _backtick(line, "name")
                        value = _integer(line, "value")
                        if name is not None and value is not None:
                            values.append({"name": name, "value": value})
                model.types.append({"ref": ref, "kind": "enum", "name": record["name"], "complete": True,
                                    "size": size, "align": align, "underlying": underlying, "values": values})
                if not underlying:
                    model.warn(f"enum {record['name']} has no known underlying type")
            else:
                underlying_ref, displayed = _ref_after(record["lines"], "type")
                underlying = display_type(underlying_ref, displayed)
                model.types.append({"ref": ref, "kind": "typedef", "name": record["name"], "complete": True,
                                    "size": size, "align": align, "underlying": underlying})
                if not underlying:
                    model.warn(f"typedef {record['name']} has no known underlying type")

        # Section RVAs come from the PE headers.  The PDB's S_SECTION records
        # are a fallback for readers which do not expose them through Image.
        section_rvas = {s["number"]: s["rva"] for s in self.image.sections if "number" in s}
        for record in symbols:
            if record["kind"] == "S_SECTION":
                lines = record["lines"]
                number = _integer("\n".join(lines), "section #")
                rva = _integer("\n".join(lines), "rva")
                if number is not None and rva is not None:
                    section_rvas[number] = rva

        def rva_of(record):
            address = _addr(record["lines"])
            if not address:
                return None
            number, offset = address
            if number not in section_rvas:
                return None
            return section_rvas[number] + offset

        # Add exact public/data names which are present only in the PDB.  A
        # source-level S_GDATA32 name is not itself an exact linker name, so it
        # is used for matching, not emitted as a new symbol.
        for record in symbols:
            if record["kind"] not in ("S_PUB32", "S_GDATA32", "S_LDATA32", "S_GPROC32", "S_LPROC32", "S_PROC32"):
                continue
            rva = rva_of(record)
            if rva is None or not record["name"]:
                continue
            lines = record["lines"]
            if record["kind"] == "S_PUB32":
                flags = _value(lines, "flags") or ""
                kind = "function" if "function" in flags else "unknown"
                self.symbols.add(record["name"], rva, kind)
                model.symbols_added += 1
            elif record["name"].startswith(("?", "_Z", "__Z")):
                kind = "function" if record["kind"] in ("S_GPROC32", "S_LPROC32", "S_PROC32") else "object"
                size = _integer("\n".join(lines), "code size")
                self.symbols.add(record["name"], rva, kind, size=size)
                model.symbols_added += 1

        # Functions from procedure records and their CodeView signatures.
        for record in symbols:
            if record["kind"] not in ("S_GPROC32", "S_LPROC32", "S_PROC32"):
                continue
            rva = rva_of(record)
            type_ref, _ = _ref_after(record["lines"], "type")
            if rva is None or not type_ref:
                model.warn(f"function {record['name']} has no usable address or signature and was omitted")
                continue
            type_ref = canonical(type_ref)
            signature = by_ref.get(type_ref)
            if not signature:
                model.warn(f"function {record['name']} has an unknown signature and was omitted")
                continue
            return_ref, return_display = _ref_after(signature["lines"], "return type")
            return_type = display_type(return_ref, return_display)
            args_ref, _ = _ref_after(signature["lines"], "param list")
            params = self._parameters(args_ref, by_ref, canonical, display_type)
            owner_ref = None
            metadata = None
            if signature["kind"] == "LF_MFUNCTION":
                owner_ref, _ = _ref_after(signature["lines"], "class type")
                owner_ref = canonical(owner_ref)
                metadata = methods.get((owner_ref, type_ref))
            else:
                candidates = [m for (owner, method_type), m in methods.items() if method_type == type_ref]
                if len(candidates) == 1:
                    metadata = candidates[0]
                    owner_ref = metadata["owner_ref"]
            if params is None:
                model.warn(f"function {record['name']} has an incomplete signature and was omitted")
                continue
            symbol = self.symbols.resolve(record["name"], "function", rva)
            if not symbol:
                symbol = self.symbols.at_rva_unique(rva, "function")
            if not symbol:
                model.warn(f"function {record['name']} has no exact linker symbol and was omitted")
                continue
            if symbol.get("size") is None:
                symbol["size"] = _integer("\n".join(record["lines"]), "code size")
            short_name = record["name"].rsplit("::", 1)[-1]
            if metadata:
                short_name = metadata["name"]
            access = metadata["access"] if metadata else ("none" if owner_ref is None else None)
            if owner_ref is not None and not access:
                model.warn(f"method {record['name']} has unknown access and was omitted")
                continue
            if owner_ref is not None and metadata is None:
                model.warn(f"method {record['name']} has unknown static/virtual properties and was omitted")
                continue
            is_static = False if owner_ref is None else (metadata["static"] if metadata else signature["kind"] == "LF_PROCEDURE")
            is_virtual = False if owner_ref is None else metadata["virtual"]
            kind = "regular"
            if short_name.startswith("~"):
                kind = "destructor"
            elif short_name.startswith("operator"):
                kind = "operator"
            elif owner_ref is not None and short_name == (by_ref.get(owner_ref, {}).get("name", "").rsplit("::", 1)[-1]):
                kind = "constructor"
            if return_type is None:
                if kind in ("constructor", "destructor"):
                    return_type = "void"
                else:
                    model.warn(f"function {record['name']} has an incomplete signature and was omitted")
                    continue
            model.functions.append({"owner_ref": owner_ref, "name": short_name, "symbol": symbol["name"], "rva": rva,
                                    "access": access, "static": is_static, "virtual": is_virtual,
                                    "convention": "default", "return": return_type, "params": params,
                                    "vtable_ref": None, "slot": None, "thunk": None, "kind": kind,
                                    "vtable_offset": metadata.get("vftable_offset") if metadata else None})

        # Global and static data.  Match source-level PDB names to the exact
        # linker symbol at the same RVA, then attach owner/access when known.
        for record in symbols:
            if record["kind"] not in ("S_GDATA32", "S_LDATA32"):
                continue
            rva = rva_of(record)
            type_ref, displayed = _ref_after(record["lines"], "type")
            if rva is None or not type_ref:
                model.warn(f"data {record['name']} has no usable address or type and was omitted")
                continue
            symbol = self.symbols.resolve(record["name"], "object", rva)
            if not symbol:
                symbol = self.symbols.at_rva_unique(rva, "object")
            if not symbol:
                model.warn(f"data {record['name']} has no exact linker symbol and was omitted")
                continue
            expression = display_type(type_ref, displayed)
            size = symbol.get("size")
            if size is None:
                size = type_size(type_ref)
            if size is None:
                size = _integer("\n".join(record["lines"]), "size")
            candidates = _static_candidates(static_members, record["name"], type_ref, canonical)
            if len(candidates) == 1:
                owner_ref = candidates[0]["owner_ref"]
                access = candidates[0]["access"]
                name = candidates[0]["qualified"]
                expression = expression or display_type(candidates[0]["type_ref"])
            else:
                if len(candidates) > 1:
                    model.warn(f"data {record['name']} has an ambiguous static owner and was omitted")
                    continue
                short_name = record["name"].rsplit("::", 1)[-1]
                if (symbol["name"].startswith(("?", "_Z", "__Z", "??")) and
                        any(member["name"] == short_name for member in static_members)):
                    model.warn(f"data {record['name']} has an ambiguous static owner and was omitted")
                    continue
                owner_ref = None
                access = "none"
                name = record["name"]
            if not expression or size is None or (owner_ref is not None and not access):
                model.warn(f"data {record['name']} has an incomplete type or owner and was omitted")
                continue
            if symbol.get("size") is None:
                symbol["size"] = size
            model.globals.append({"name": name, "symbol": symbol["name"], "rva": rva, "type": expression, "size": size,
                                  "owner_ref": owner_ref, "access": access})

        # MSVC vftable symbols point at the address point.  LF_VTSHAPE gives
        # the slot count and the final PE bytes give each pointer-sized target;
        # a linker thunk without an exact symbol stays unknown.
        types_by_ref = {item["ref"]: item for item in model.types}
        class_by_name = {item["name"]: item["ref"] for item in model.types
                         if item["kind"] in ("class", "struct", "union")}
        vtable_by_owner = {}
        for symbol in self.symbols.records:
            owner_name = _vtable_owner(symbol["name"])
            if not owner_name:
                continue
            owner_ref = class_by_name.get(owner_name)
            if owner_ref is None:
                model.warn(f"vtable {symbol['name']} has no matching class and was omitted")
                continue
            item = types_by_ref[owner_ref]
            shape = by_ref.get(canonical(item.get("vtable_shape_ref")))
            count = _shape_count(shape)
            if count is None:
                model.warn(f"vtable {symbol['name']} has no known shape and was omitted")
                item["complete"] = False
                continue
            targets = _slot_targets(self.image, self.symbols, symbol["rva"], count, self.image.pointer_size)
            complete = count > 0 and all(target != "unknown" for target in targets)
            record = {"ref": _vtable_ref(symbol), "owner_ref": owner_ref, "for_base_ref": None,
                      "rva": symbol["rva"], "address_point": symbol["rva"], "complete": complete,
                      "rtti": None, "offset_to_top": None,
                      "slots": [{"index": index, "symbol": target} for index, target in enumerate(targets)]}
            model.vtables.append(record)
            vtable_by_owner[owner_ref] = record
            if not complete:
                model.warn(f"vtable {symbol['name']} has missing or unknown slots")
                item["complete"] = False
        for item in model.types:
            if item.get("vtable_shape_ref") and item["ref"] not in vtable_by_owner:
                item["complete"] = False
                model.warn(f"{item['name']} has no complete vtable symbol/layout")
        for function in model.functions:
            if not function["virtual"]:
                continue
            owner_ref = function.get("owner_ref")
            offset = function.get("vtable_offset")
            vtable = vtable_by_owner.get(owner_ref)
            if (vtable is not None and offset is not None and offset >= 0 and
                    offset % self.image.pointer_size == 0):
                slot = offset // self.image.pointer_size
                if slot < len(vtable["slots"]):
                    function["vtable_ref"] = vtable["ref"]
                    function["slot"] = slot
            if function.get("vtable_ref") is None:
                model.warn(f"virtual method {function['symbol']} has no known vtable/slot; vtable=- and slot=-")

        if not model.types and not model.functions and not model.globals:
            model.warn("the PDB contains no usable manifest records")
        return model

    @staticmethod
    def _parameters(ref, by_ref, canonical, display_type):
        record = by_ref.get(canonical(ref))
        if not record or record["kind"] != "LF_ARGLIST":
            return None
        result = []
        for line in record["lines"]:
            stripped = line.strip()
            if not stripped.startswith("0x"):
                continue
            ref_text, displayed = _type_ref(stripped)
            expression = display_type(ref_text, displayed)
            if not expression:
                return None
            result.append(expression)
        return result
