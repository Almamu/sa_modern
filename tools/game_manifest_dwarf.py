"""Read structured game-manifest records from llvm-dwarfdump's DIE output."""
import json
import os
import re

from game_manifest_debug import Backend, DebugModel, DebugUnavailable, run_tool_lines


DIE_HEAD = re.compile(r"^0x([0-9A-Fa-f]+):(\s+)(DW_TAG_[A-Za-z0-9_]+|NULL)(?:\s+(.*))?$")
ATTR = re.compile(r"^\s+(DW_AT_[A-Za-z0-9_]+)\s+(.*)$")
REF = re.compile(r"0x[0-9A-Fa-f]+")


def _string(text):
    match = re.search(r'"(?:\\.|[^"\\])*"', text or "")
    if not match:
        return None
    try:
        return json.loads(match.group(0))
    except (ValueError, TypeError):
        return match.group(0)[1:-1].replace('\\"', '"').replace("\\\\", "\\")


def _ref(text):
    match = REF.search(text or "")
    return f"0x{int(match.group(0), 16):x}" if match else None


def _display(text):
    return _string(text)


def _type_ref(text):
    return _ref(text), _display(text)


def _integer(text):
    if not text:
        return None
    # LLVM prints addresses and sizes as 0x... and counts/locations often as
    # decimal.  Some location expressions use a bare hexadecimal byte such as
    # (0c), so a non-decimal token is interpreted as hexadecimal.
    match = re.search(r"\(\s*(0x[0-9A-Fa-f]+|-?[0-9A-Fa-f]+)\s*\)", text)
    if match:
        value = match.group(1)
        base = 16 if value.lower().startswith("0x") or not re.fullmatch(r"-?[0-9]+", value) else 10
    else:
        match = re.search(r"\b(-?\d+)\b", text)
        if not match:
            return None
        value = match.group(1)
        base = 10
    try:
        return int(value, base)
    except ValueError:
        return None


def _boolean(text):
    return text is not None and ("true" in text or "1" in text)


def _access(text):
    if not text:
        return None
    for access in ("public", "protected", "private"):
        if access in text:
            return access
    return None


def _parse_dies(text):
    dies = []
    by_ref = {}
    stack = []
    current = None
    for line in text.splitlines():
        match = DIE_HEAD.match(line)
        if match:
            offset = int(match.group(1), 16)
            depth = max(0, (len(match.group(2)) - 1) // 2)
            tag = match.group(3)
            while stack and stack[-1]["depth"] >= depth:
                stack.pop()
            if tag == "NULL":
                current = None
                continue
            parent = stack[-1] if stack else None
            die = {"offset": offset, "ref": f"0x{offset:x}", "tag": tag, "depth": depth,
                   "attrs": {}, "children": [], "parent": parent}
            if parent is not None:
                parent["children"].append(die)
            dies.append(die)
            by_ref[die["ref"]] = die
            stack.append(die)
            current = die
            continue
        match = ATTR.match(line)
        if match and current is not None:
            current["attrs"][match.group(1)] = match.group(2).strip()
    return dies, by_ref


# These tags describe code generation details rather than the game's ABI.  In
# particular, inline instances repeat entire function bodies and parameter
# lists.  They are not needed when the corresponding linker symbol is present.
_FILTER_TAGS = frozenset({
    "DW_TAG_GNU_template_parameter_pack", "DW_TAG_array_type", "DW_TAG_base_type",
    "DW_TAG_class_type", "DW_TAG_compile_unit", "DW_TAG_const_type",
    "DW_TAG_enumeration_type", "DW_TAG_enumerator", "DW_TAG_formal_parameter",
    "DW_TAG_inheritance", "DW_TAG_member", "DW_TAG_namespace", "DW_TAG_pointer_type",
    "DW_TAG_ptr_to_member_type", "DW_TAG_reference_type", "DW_TAG_restrict_type",
    "DW_TAG_rvalue_reference_type", "DW_TAG_structure_type", "DW_TAG_subprogram",
    "DW_TAG_subrange_type", "DW_TAG_subroutine_type", "DW_TAG_template_type_parameter",
    "DW_TAG_template_value_parameter", "DW_TAG_typedef", "DW_TAG_union_type",
    "DW_TAG_unspecified_type", "DW_TAG_variable", "DW_TAG_volatile_type",
})


def _references(attrs):
    for attribute in ("DW_AT_specification", "DW_AT_abstract_origin"):
        ref = _ref(attrs.get(attribute, ""))
        if ref:
            yield ref


def _linkage(attrs):
    for attribute in ("DW_AT_linkage_name", "DW_AT_MIPS_linkage_name"):
        value = _string(attrs.get(attribute))
        if value:
            return value
    return None


def _wanted_debug(die, symbols, image_base, kind):
    """Whether a DIE can contribute a record with an exact linker symbol."""
    attrs = die["attrs"]
    linkage = _linkage(attrs)
    if linkage and symbols.resolve(linkage, kind):
        return True
    low_pc = _integer(attrs.get("DW_AT_low_pc"))
    if low_pc is not None:
        rva = low_pc - image_base
        if rva >= 0 and symbols.at_rva_unique(rva, kind):
            return True
    # llvm-dwarfdump includes the target's display name in specification and
    # abstract-origin attributes.  It lets us retain a declaration even when
    # the declaration itself has no linkage-name attribute.
    for attribute in ("DW_AT_specification", "DW_AT_abstract_origin"):
        displayed = _string(attrs.get(attribute))
        if displayed and symbols.resolve(displayed, kind):
            return True
    return False


def _find_needed_refs(lines, symbols, image_base, skipped_functions=None):
    """Find declarations needed by wanted definitions before building a tree.

    The first pass deliberately keeps only two small maps.  A definition can
    refer to a declaration which in turn refers to another declaration, so the
    references are closed transitively rather than assuming one hop.
    """
    wanted = set()
    references = {}
    current = None

    def finish():
        nonlocal current
        if current is None:
            return
        die = current
        current = None
        refs = list(_references(die["attrs"]))
        if refs:
            references[die["ref"]] = refs
        kind = "function" if die["tag"] == "DW_TAG_subprogram" else "object"
        wanted_debug = _wanted_debug(die, symbols, image_base, kind)
        virtual_method = (kind == "function" and
                          ("DW_AT_virtuality" in die["attrs"] or "DW_AT_vtable_elem_location" in die["attrs"]))
        if wanted_debug or virtual_method:
            wanted.add(die["ref"])
        elif (skipped_functions is not None and kind == "function" and
              "DW_AT_low_pc" in die["attrs"] and _boolean(die["attrs"].get("DW_AT_external"))):
            skipped_functions.append(die)

    for line in lines:
        match = DIE_HEAD.match(line)
        if match:
            finish()
            tag = match.group(3)
            if tag in ("DW_TAG_subprogram", "DW_TAG_variable"):
                offset = int(match.group(1), 16)
                current = {"offset": offset, "ref": f"0x{offset:x}", "tag": tag, "attrs": {}}
            continue
        match = ATTR.match(line)
        if match and current is not None:
            current["attrs"][match.group(1)] = match.group(2).strip()
    finish()

    needed = set(wanted)
    pending = []
    for ref in wanted:
        pending.extend(references.get(ref, ()))
    while pending:
        ref = pending.pop()
        if ref in needed:
            continue
        needed.add(ref)
        pending.extend(references.get(ref, ()))
    return needed


def _parse_dies_filtered(lines, symbols, image_base, needed_refs, enum_conflicts=None):
    """Build only symbol-bearing records and their layout dependencies.

    A DIE's attributes precede its children.  Candidates are therefore kept
    uncommitted until the next DIE header; if they are rejected, their whole
    subtree can be skipped before any child dictionaries are allocated.
    """
    dies = []
    by_ref = {}
    stack = []  # [depth, committed DIE or None]
    current = None
    current_entry = None
    suppressed_depth = None
    seen_enums = {}
    enum_records = {}
    duplicate_enums = []

    def qualified(die):
        source = die
        seen = set()
        while source is not None and source["ref"] not in seen:
            seen.add(source["ref"])
            name = _string(source["attrs"].get("DW_AT_name"))
            if name:
                break
            next_ref = next(iter(_references(source["attrs"])), None)
            source = by_ref.get(next_ref) if next_ref else None
        else:
            source = None
        name = _string(source["attrs"].get("DW_AT_name")) if source is not None else None
        if not name:
            return None
        parts = [name]
        parent = source.get("parent")
        while parent is not None:
            if parent["tag"] in ("DW_TAG_namespace", "DW_TAG_class_type", "DW_TAG_structure_type",
                                 "DW_TAG_union_type", "DW_TAG_subprogram"):
                parent_name = _string(parent["attrs"].get("DW_AT_name"))
                if parent_name:
                    parts.insert(0, parent_name)
            parent = parent.get("parent")
        return "::".join(parts)

    def enum_complete(die):
        return (not _boolean(die["attrs"].get("DW_AT_declaration")) and
                _integer(die["attrs"].get("DW_AT_byte_size")) is not None)

    def enum_fingerprint(die):
        underlying = _display(die["attrs"].get("DW_AT_type")) or _ref(die["attrs"].get("DW_AT_type", ""))
        values = tuple(sorted(repr((_string(child["attrs"].get("DW_AT_name")),
                                    _integer(child["attrs"].get("DW_AT_const_value"))))
                              for child in die["children"] if child["tag"] == "DW_TAG_enumerator"))
        return _integer(die["attrs"].get("DW_AT_byte_size")), underlying, values

    def keep(die):
        tag = die["tag"]
        parent = die["parent"]
        parent_tag = parent["tag"] if parent is not None else None
        if tag in ("DW_TAG_subprogram", "DW_TAG_variable"):
            if tag == "DW_TAG_subprogram" and (
                    "DW_AT_virtuality" in die["attrs"] or "DW_AT_vtable_elem_location" in die["attrs"]):
                return True
            if die["ref"] in needed_refs:
                return True
            kind = "function" if tag == "DW_TAG_subprogram" else "object"
            if tag == "DW_TAG_variable" and parent_tag in (
                    "DW_TAG_subprogram", "DW_TAG_lexical_block", "DW_TAG_inlined_subroutine"):
                return False
            return _wanted_debug(die, symbols, image_base, kind)
        if tag == "DW_TAG_enumeration_type":
            name = qualified(die)
            if not name:
                return True
            key = (tag, name)
            die["enum_key"] = key
            enum_records.setdefault(key, []).append(die)
            previous = seen_enums.get(key)
            if previous is None:
                seen_enums[key] = die
                return True
            # Headers emit the same large enums in many compile units.  Keep
            # the first complete definition and compare later complete copies
            # before aliasing them; a declaration never hides a definition.
            if enum_complete(previous) and enum_complete(die):
                die["duplicate_of"] = previous
                return True
            if enum_complete(previous) or not enum_complete(die):
                die["alias"] = previous
                return False
            seen_enums[key] = die
            return True
        if tag == "DW_TAG_enumerator":
            return parent_tag == "DW_TAG_enumeration_type"
        if tag == "DW_TAG_formal_parameter":
            return parent_tag in ("DW_TAG_subprogram", "DW_TAG_subroutine_type")
        if tag == "DW_TAG_member":
            return parent_tag in ("DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type")
        if tag == "DW_TAG_inheritance":
            return parent_tag in ("DW_TAG_class_type", "DW_TAG_structure_type")
        if tag == "DW_TAG_subrange_type":
            return parent_tag == "DW_TAG_array_type"
        return True

    def finish():
        nonlocal current, current_entry, suppressed_depth
        if current is None:
            return
        die = current
        if keep(die):
            parent = die["parent"]
            duplicate_root = die
            while duplicate_root is not None and not duplicate_root.get("duplicate_of"):
                duplicate_root = duplicate_root.get("parent")
            if duplicate_root is not None:
                if duplicate_root is die:
                    duplicate_enums.append(die)
                    by_ref[die["ref"]] = die["duplicate_of"]
                elif parent is not None:
                    parent["children"].append(die)
            else:
                if parent is not None:
                    parent["children"].append(die)
                dies.append(die)
                by_ref[die["ref"]] = die
            if current_entry is not None:
                current_entry[1] = die
        else:
            if current_entry is not None:
                current_entry[1] = None
            alias = die.get("alias")
            if alias is not None:
                by_ref[die["ref"]] = alias
            suppressed_depth = die["depth"]
        current = None
        current_entry = None

    for line in lines:
        match = DIE_HEAD.match(line)
        if match:
            finish()
            depth = max(0, (len(match.group(2)) - 1) // 2)
            while stack and stack[-1][0] >= depth:
                stack.pop()
            tag = match.group(3)
            if tag == "NULL":
                if suppressed_depth is not None and depth <= suppressed_depth:
                    suppressed_depth = None
                continue
            if suppressed_depth is not None:
                if depth > suppressed_depth:
                    stack.append((depth, None))
                    continue
                suppressed_depth = None
            parent = next((entry[1] for entry in reversed(stack) if entry[1] is not None), None)
            if tag not in _FILTER_TAGS:
                stack.append((depth, None))
                suppressed_depth = depth
                continue
            offset = int(match.group(1), 16)
            die = {"offset": offset, "ref": f"0x{offset:x}", "tag": tag, "depth": depth,
                   "attrs": {}, "children": [], "parent": parent}
            entry = [depth, None]
            stack.append(entry)
            current = die
            current_entry = entry
            continue
        match = ATTR.match(line)
        if match and current is not None:
            current["attrs"][match.group(1)] = match.group(2).strip()
    finish()
    reported = set()
    for duplicate in duplicate_enums:
        key = duplicate["enum_key"]
        canonical = seen_enums.get(key)
        if canonical is None or canonical is duplicate or key in reported:
            continue
        if enum_fingerprint(canonical) != enum_fingerprint(duplicate):
            reported.add(key)
            for record in enum_records.get(key, ()):
                record["enum_conflict"] = True
            if enum_conflicts is not None:
                enum_conflicts.append((key, canonical, duplicate))
    return dies, by_ref


def _dwarf_path(path):
    """Use the DWARF file inside a conventional single-file dSYM bundle."""
    if not os.path.isdir(path):
        return path
    folder = os.path.join(path, "Contents", "Resources", "DWARF")
    if not os.path.isdir(folder):
        return path
    files = sorted(os.path.join(folder, name) for name in os.listdir(folder)
                   if os.path.isfile(os.path.join(folder, name)))
    return files[0] if len(files) == 1 else path


class DWARFBackend(Backend):
    def run(self, path):
        if not self.tool:
            raise DebugUnavailable("llvm-dwarfdump is not available")
        path = _dwarf_path(path)
        arguments = ["--debug-info"]
        if getattr(self.image, "universal", False):
            architecture = {"x86-64": "x86_64", "arm64": "arm64", "aarch64": "aarch64"}.get(
                self.image.arch, self.image.arch)
            arguments.append(f"--arch={architecture}")
        arguments.append(path)
        skipped_functions = []
        needed_refs = _find_needed_refs(run_tool_lines(self.tool, arguments), self.symbols, self.image.base,
                                        skipped_functions)
        enum_conflicts = []
        dies, by_ref = _parse_dies_filtered(run_tool_lines(self.tool, arguments), self.symbols,
                                            self.image.base, needed_refs, enum_conflicts)
        if not dies:
            raise DebugUnavailable("the debug file contains no DWARF DIEs")
        model = self._model(dies, by_ref)
        reported_functions = set()
        for die in skipped_functions:
            name = _linkage(die["attrs"]) or _string(die["attrs"].get("DW_AT_name")) or die["ref"]
            low_pc = _integer(die["attrs"].get("DW_AT_low_pc"))
            rva = low_pc - self.image.base if low_pc is not None else None
            key = (name, rva)
            if key in reported_functions:
                continue
            reported_functions.add(key)
            location = f" at RVA {rva:#x}" if rva is not None else ""
            model.warn(f"function {name}{location} has no unambiguous linker symbol and was omitted")
        for key, _, _ in enum_conflicts:
            model.warn(f"enum {key[1]} has conflicting complete definitions and was omitted")
        return model

    def _model(self, dies, by_ref):
        model = DebugModel("dwarf")

        attr_cache = {}
        semantic_cache = {}
        name_cache = {}
        qualified_cache = {}
        parent_cache = {}

        def followed(die, attr):
            if die is None:
                return None
            key = (die["ref"], attr)
            if key in attr_cache:
                return attr_cache[key]
            seen = set()
            result = None
            while die is not None and die["ref"] not in seen:
                seen.add(die["ref"])
                if attr in die["attrs"]:
                    result = die["attrs"][attr]
                    break
                next_ref = _ref(die["attrs"].get("DW_AT_specification", "") or
                                die["attrs"].get("DW_AT_abstract_origin", ""))
                die = by_ref.get(next_ref) if next_ref else None
            attr_cache[key] = result
            return result

        def attr(die, name):
            return followed(die, name)

        def linkage_name(die):
            for attribute in ("DW_AT_linkage_name", "DW_AT_MIPS_linkage_name"):
                value = _string(attr(die, attribute))
                if value:
                    return value
            return None

        def semantic(die):
            if die is None:
                return None
            if die["ref"] in semantic_cache:
                return semantic_cache[die["ref"]]
            seen = set()
            result = die
            while result is not None and result["ref"] not in seen:
                seen.add(result["ref"])
                next_ref = _ref(result["attrs"].get("DW_AT_specification", "") or
                                result["attrs"].get("DW_AT_abstract_origin", ""))
                if not next_ref or next_ref not in by_ref:
                    break
                result = by_ref[next_ref]
            semantic_cache[die["ref"]] = result
            return result

        def name_die(die):
            if die is None:
                return None
            original = die
            if original["ref"] in name_cache:
                return name_cache[original["ref"]]
            seen = set()
            result = None
            while die is not None and die["ref"] not in seen:
                seen.add(die["ref"])
                if "DW_AT_name" in die["attrs"]:
                    result = die
                    break
                next_ref = _ref(die["attrs"].get("DW_AT_specification", "") or
                                die["attrs"].get("DW_AT_abstract_origin", ""))
                die = by_ref.get(next_ref) if next_ref else None
            name_cache[original["ref"]] = result
            return result

        def ref_attr(die, name):
            return _ref(attr(die, name))

        def vtable_slot(die):
            text = attr(die, "DW_AT_vtable_elem_location") or ""
            match = re.search(r"DW_OP_const[us]\s+(0x[0-9A-Fa-f]+|-?\d+)", text)
            if not match:
                return None
            value = match.group(1)
            return int(value, 16 if value.lower().startswith("0x") else 10)

        def parent_of(die, tags):
            if die is None:
                return None
            key = (die["ref"], tuple(tags))
            if key in parent_cache:
                return parent_cache[key]
            die = semantic(die)
            parent = die.get("parent") if die is not None else None
            result = None
            while parent is not None:
                if parent["tag"] in tags:
                    result = parent
                    break
                parent = parent.get("parent")
            parent_cache[key] = result
            return result

        def qualified(die):
            if die is None:
                return None
            if die["ref"] in qualified_cache:
                return qualified_cache[die["ref"]]
            source = name_die(die)
            name = _string(source["attrs"].get("DW_AT_name")) if source is not None else None
            result = None
            if name:
                parts = [name]
                parent = source.get("parent")
                while parent is not None:
                    if parent["tag"] in ("DW_TAG_namespace", "DW_TAG_class_type", "DW_TAG_structure_type",
                                         "DW_TAG_union_type", "DW_TAG_subprogram"):
                        parent_name = _string(attr(parent, "DW_AT_name"))
                        if parent_name:
                            parts.insert(0, parent_name)
                    parent = parent.get("parent")
                result = "::".join(parts)
            qualified_cache[die["ref"]] = result
            return result

        def short_name(die):
            source = name_die(die)
            name = _string(source["attrs"].get("DW_AT_name")) if source is not None else None
            return name.rsplit("::", 1)[-1] if name else None

        def default_access(die):
            die = semantic(die)
            if die is None:
                return None
            if die["tag"] in ("DW_TAG_structure_type", "DW_TAG_union_type"):
                return "public"
            if die["tag"] == "DW_TAG_class_type":
                return "private"
            return None

        def type_expr(die_or_ref, displayed=None, seen=None):
            if isinstance(die_or_ref, dict):
                die = die_or_ref
            else:
                die = by_ref.get(_ref(die_or_ref))
            if displayed and displayed not in ("<no type>", "unknown"):
                return displayed
            if die is None:
                return None
            seen = set() if seen is None else seen
            if die["ref"] in seen:
                return None
            seen.add(die["ref"])
            tag = die["tag"]
            name = _string(attr(die, "DW_AT_name"))
            if tag in ("DW_TAG_base_type", "DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type",
                       "DW_TAG_enumeration_type", "DW_TAG_typedef"):
                return qualified(die) or name
            if tag in ("DW_TAG_pointer_type", "DW_TAG_reference_type", "DW_TAG_rvalue_reference_type"):
                referenced = ref_attr(die, "DW_AT_type")
                base = type_expr(referenced, seen=seen) if referenced else ("void" if tag == "DW_TAG_pointer_type" else None)
                if not base:
                    return None
                suffix = "*" if tag == "DW_TAG_pointer_type" else "&"
                if "(" in base or base.startswith("void ("):
                    base = "(" + base + ")"
                return base + suffix
            if tag in ("DW_TAG_const_type", "DW_TAG_volatile_type", "DW_TAG_restrict_type"):
                referenced = ref_attr(die, "DW_AT_type")
                base = type_expr(referenced, seen=seen) if referenced else None
                if not base:
                    return None
                prefix = {"DW_TAG_const_type": "const ", "DW_TAG_volatile_type": "volatile ",
                          "DW_TAG_restrict_type": "restrict "}[tag]
                return prefix + base
            if tag == "DW_TAG_array_type":
                base = type_expr(ref_attr(die, "DW_AT_type"), seen=seen)
                counts = []
                for child in die["children"]:
                    if child["tag"] != "DW_TAG_subrange_type":
                        continue
                    count = _integer(attr(child, "DW_AT_count"))
                    if count is None:
                        upper = _integer(attr(child, "DW_AT_upper_bound"))
                        count = upper + 1 if upper is not None else None
                    counts.append(str(count) if count is not None else "")
                return base + "".join("[" + count + "]" for count in counts) if base and counts else None
            if tag == "DW_TAG_subroutine_type":
                result = type_expr(ref_attr(die, "DW_AT_type"), seen=seen)
                if result is None:
                    return None
                params = []
                for child in die["children"]:
                    if child["tag"] == "DW_TAG_formal_parameter":
                        param = type_expr(ref_attr(child, "DW_AT_type"))
                        if not param:
                            return None
                        params.append(param)
                return result + " (" + ", ".join(params) + ")"
            return name

        def referenced_type(die):
            return type_expr(ref_attr(die, "DW_AT_type"), _display(attr(die, "DW_AT_type")))

        def type_size(die_or_ref, seen=None):
            die = die_or_ref if isinstance(die_or_ref, dict) else by_ref.get(_ref(die_or_ref))
            if die is None:
                return None
            seen = set() if seen is None else seen
            if die["ref"] in seen:
                return None
            seen.add(die["ref"])
            size = _integer(attr(die, "DW_AT_byte_size"))
            if size is not None:
                return size
            if die["tag"] in ("DW_TAG_pointer_type", "DW_TAG_reference_type", "DW_TAG_rvalue_reference_type"):
                return self.image.pointer_size
            if die["tag"] in ("DW_TAG_typedef", "DW_TAG_const_type", "DW_TAG_volatile_type", "DW_TAG_restrict_type"):
                return type_size(ref_attr(die, "DW_AT_type"), seen)
            if die["tag"] == "DW_TAG_array_type":
                element = type_size(ref_attr(die, "DW_AT_type"), seen)
                counts = []
                for child in die["children"]:
                    if child["tag"] == "DW_TAG_subrange_type":
                        count = _integer(attr(child, "DW_AT_count"))
                        if count is None:
                            upper = _integer(attr(child, "DW_AT_upper_bound"))
                            count = upper + 1 if upper is not None else None
                        counts.append(count)
                if element is not None and counts and all(count is not None for count in counts):
                    result = element
                    for count in counts:
                        result *= count
                    return result
            return None

        # Index class members and methods before emitting records.  Static
        # data members are variables in DWARF, not instance fields.
        class_methods = {}
        static_members = []
        for die in dies:
            if die["tag"] not in ("DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type"):
                continue
            owner_ref = die["ref"]
            for child in die["children"]:
                if child["tag"] == "DW_TAG_subprogram":
                    name = short_name(child)
                    if not name:
                        continue
                    access = _access(attr(child, "DW_AT_accessibility"))
                    has_this = any(p["tag"] == "DW_TAG_formal_parameter" and
                                   _string(attr(p, "DW_AT_name")) == "this" for p in child["children"])
                    virtual = "virtual" in (attr(child, "DW_AT_virtuality") or "")
                    class_methods[(owner_ref, name, ref_attr(child, "DW_AT_type"))] = {
                        "owner_ref": owner_ref, "name": name, "access": access,
                        "static": not has_this, "virtual": virtual,
                    }
                elif child["tag"] == "DW_TAG_variable" and _access(attr(child, "DW_AT_accessibility")):
                    name = short_name(child)
                    if name:
                        static_members.append({"owner_ref": owner_ref, "owner_name": qualified(die), "name": name,
                                               "qualified": qualified(child), "type_ref": ref_attr(child, "DW_AT_type"),
                                               "access": _access(attr(child, "DW_AT_accessibility"))})

        # Types and their fields/bases/enumerators/typedefs.
        definitions = {}
        for die in dies:
            if die.get("enum_conflict"):
                continue
            if die["tag"] in ("DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type",
                              "DW_TAG_enumeration_type", "DW_TAG_typedef"):
                name = qualified(die)
                if name and not _boolean(attr(die, "DW_AT_declaration")):
                    definitions.setdefault(name, die)
        for die in dies:
            if die.get("enum_conflict"):
                continue
            tag = die["tag"]
            if tag not in ("DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type",
                           "DW_TAG_enumeration_type", "DW_TAG_typedef"):
                continue
            name = qualified(die)
            if not name:
                model.warn(f"unnamed {tag} {die['ref']} was omitted")
                continue
            declaration = _boolean(attr(die, "DW_AT_declaration"))
            if declaration and name in definitions and definitions[name]["ref"] != die["ref"]:
                continue
            ref = die["ref"]
            size = _integer(attr(die, "DW_AT_byte_size"))
            align = _integer(attr(die, "DW_AT_alignment"))
            if tag in ("DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type"):
                item = {"ref": ref, "kind": {"DW_TAG_class_type": "class", "DW_TAG_structure_type": "struct",
                                               "DW_TAG_union_type": "union"}[tag], "name": name,
                        "complete": not declaration and size is not None, "size": size, "align": align,
                        "bases": [], "fields": []}
                for child in die["children"]:
                    if child["tag"] == "DW_TAG_inheritance":
                        base_ref = ref_attr(child, "DW_AT_type")
                        offset = _integer(attr(child, "DW_AT_data_member_location"))
                        virtual = "virtual" in (attr(child, "DW_AT_virtuality") or "")
                        if not base_ref or (offset is None and not virtual):
                            model.warn(f"base in {name} has no complete layout and was omitted")
                            continue
                        item["bases"].append({"ref": base_ref, "offset": offset if offset is not None else "unknown",
                                              "virtual": virtual})
                    elif child["tag"] == "DW_TAG_member":
                        field_name = short_name(child)
                        field_type = referenced_type(child)
                        offset = _integer(attr(child, "DW_AT_data_member_location"))
                        access = _access(attr(child, "DW_AT_accessibility")) or default_access(die)
                        if not field_name or offset is None or not access or not field_type:
                            model.warn(f"field in {name} has no complete layout and was omitted")
                            continue
                        field = {"name": field_name, "offset": offset, "type": field_type, "access": access}
                        bit_offset = _integer(attr(child, "DW_AT_bit_offset") or attr(child, "DW_AT_data_bit_offset"))
                        bit_width = _integer(attr(child, "DW_AT_bit_width"))
                        if bit_offset is not None:
                            field["bit_offset"] = bit_offset
                        if bit_width is not None:
                            field["bit_width"] = bit_width
                        item["fields"].append(field)
                    elif child["tag"] == "DW_TAG_variable":
                        # Static data members are emitted in [global], not as
                        # instance fields.  Compiler-generated vtable variables
                        # are handled by the vtable reader below.
                        continue
                if size is None:
                    model.warn(f"{name} has no known size")
                model.types.append(item)
            elif tag == "DW_TAG_enumeration_type":
                underlying = referenced_type(die)
                values = []
                for child in die["children"]:
                    if child["tag"] == "DW_TAG_enumerator":
                        value = _integer(attr(child, "DW_AT_const_value"))
                        value_name = short_name(child)
                        if value_name is not None and value is not None:
                            values.append({"name": value_name, "value": value})
                model.types.append({"ref": ref, "kind": "enum", "name": name, "complete": not declaration,
                                    "size": size, "align": align, "underlying": underlying, "values": values})
                if not underlying:
                    model.warn(f"enum {name} has no known underlying type")
            else:
                underlying = referenced_type(die)
                model.types.append({"ref": ref, "kind": "typedef", "name": name, "complete": not declaration,
                                    "size": size, "align": align, "underlying": underlying})
                if not underlying:
                    model.warn(f"typedef {name} has no known underlying type")

        # Functions.  Linkage names are preferred; low_pc is used only when it
        # can be converted with the image base and matched to a final symbol.
        # A declaration and its out-of-line definition share a specification;
        # keep only the definition when both are present.
        defined_specifications = set()
        for candidate in dies:
            if candidate["tag"] == "DW_TAG_subprogram" and "DW_AT_low_pc" in candidate["attrs"]:
                specification = _ref(candidate["attrs"].get("DW_AT_specification", ""))
                if specification:
                    defined_specifications.add(specification)
        for die in dies:
            if die["tag"] != "DW_TAG_subprogram":
                continue
            if die["ref"] in defined_specifications and _boolean(attr(die, "DW_AT_declaration")):
                continue
            linkage = linkage_name(die)
            low_pc = _integer(attr(die, "DW_AT_low_pc"))
            rva = low_pc - self.image.base if low_pc is not None and low_pc >= self.image.base else None
            symbol = self.symbols.resolve(linkage, "function", rva) if linkage else None
            if not symbol and not linkage and rva is not None and rva >= 0:
                symbol = self.symbols.at_rva_unique(rva, "function")
            if not symbol:
                if linkage:
                    model.warn(f"function {linkage} has no exact linker symbol and was omitted")
                else:
                    model.warn(f"function at RVA {rva if rva is not None else 'unknown'} has no unambiguous linker symbol and was omitted")
                continue
            owner = parent_of(die, ("DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type"))
            owner_ref = owner["ref"] if owner is not None else None
            name = short_name(die) or linkage or symbol["name"]
            if not name:
                model.warn(f"unnamed function {symbol['name']} was omitted")
                continue
            return_attr = attr(die, "DW_AT_type")
            return_ref = _ref(return_attr)
            return_display = _display(return_attr)
            return_type = referenced_type(die)
            params = []
            complete = True
            parameter_dies = [p for p in die["children"] if p["tag"] == "DW_TAG_formal_parameter"]
            if not parameter_dies:
                specification = _ref(attr(die, "DW_AT_specification") or attr(die, "DW_AT_abstract_origin"))
                declaration = by_ref.get(specification)
                if declaration:
                    parameter_dies = [p for p in declaration["children"] if p["tag"] == "DW_TAG_formal_parameter"]
            for parameter in parameter_dies:
                if _string(attr(parameter, "DW_AT_name")) == "this":
                    continue
                parameter_type = referenced_type(parameter)
                if not parameter_type:
                    complete = False
                    break
                params.append(parameter_type)
            access = (_access(attr(die, "DW_AT_accessibility")) or default_access(owner)) if owner is not None else "none"
            if owner is not None and not access:
                complete = False
            # DWARF uses an absent DW_AT_type on a subprogram for a void
            # return.  A present but unresolved reference is not void.
            if return_type is None and return_ref is None and return_display in (None, "<no type>"):
                return_type = "void"
            elif return_type is None:
                complete = False
            if not complete:
                model.warn(f"function {symbol['name']} has an incomplete signature or owner and was omitted")
                continue
            is_static = False if owner is None else not any(
                _string(attr(p, "DW_AT_name")) == "this" for p in parameter_dies)
            is_virtual = owner is not None and "virtual" in (attr(die, "DW_AT_virtuality") or "")
            kind = "regular"
            if name.startswith("~"):
                kind = "destructor"
            elif name.startswith("operator"):
                kind = "operator"
            elif owner is not None and name == short_name(owner):
                kind = "constructor"
            model.functions.append({"owner_ref": owner_ref, "name": name, "symbol": symbol["name"],
                                    "rva": symbol["rva"], "access": access, "static": is_static, "virtual": is_virtual,
                                    "convention": "default", "return": return_type, "params": params,
                                    "vtable_ref": None, "slot": None, "thunk": None, "kind": kind})

        # Global and static data.  A variable nested in a subprogram is local,
        # not a global; static data members retain their class owner/access.
        seen_globals = set()
        for die in dies:
            if die["tag"] != "DW_TAG_variable" or parent_of(die, ("DW_TAG_subprogram",)) is not None:
                continue
            linkage = linkage_name(die)
            name = qualified(die)
            if not linkage or not name or (short_name(die) or "").startswith(("_vtable", "_vptr")):
                continue
            owner = parent_of(die, ("DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type"))
            owner_ref = owner["ref"] if owner is not None else None
            key = (linkage, owner_ref, name)
            if key in seen_globals:
                continue
            seen_globals.add(key)
            symbol = self.symbols.resolve(linkage, "object")
            if not symbol:
                model.warn(f"global {name} has no exact linker symbol and was omitted")
                continue
            expression = referenced_type(die)
            size = type_size(ref_attr(die, "DW_AT_type")) or symbol.get("size")
            access = (_access(attr(die, "DW_AT_accessibility")) or default_access(owner)) if owner is not None else "none"
            if not expression or size is None or (owner is not None and not access):
                model.warn(f"global {name} has an incomplete type or owner and was omitted")
                continue
            if symbol.get("size") is None:
                symbol["size"] = size
            model.globals.append({"name": name, "symbol": symbol["name"], "rva": symbol["rva"],
                                  "type": expression, "size": size, "owner_ref": owner_ref, "access": access})

        # Virtual slot numbers are explicit DWARF attributes.  Index them by
        # owner and exact function symbol, then merge base slots so an
        # override replaces the inherited entry without renumbering it.
        method_slots = {}
        function_slots = {}
        conflicting_slots = {}
        incomplete_owners = set()
        reported_incomplete = set()
        subprograms_by_owner = {}
        for die in dies:
            if die["tag"] != "DW_TAG_subprogram":
                continue
            owner = parent_of(die, ("DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type"))
            if owner is not None:
                subprograms_by_owner.setdefault(owner["ref"], []).append(die)
            slot = vtable_slot(die)
            linkage = linkage_name(die)
            symbol = self.symbols.resolve(linkage, "function") if linkage else None
            virtual = "virtual" in (attr(die, "DW_AT_virtuality") or "") or slot is not None
            if owner is not None and virtual and (slot is None or not linkage or not symbol):
                incomplete_owners.add(owner["ref"])
                if slot is not None:
                    method_slots.setdefault(owner["ref"], {})[slot] = "unknown"
                    for key in list(function_slots):
                        if key[0] == owner["ref"] and function_slots[key] == slot:
                            del function_slots[key]
                key = (owner["ref"], slot, linkage or _string(attr(die, "DW_AT_name")) or die["ref"])
                if key not in reported_incomplete:
                    reported_incomplete.add(key)
                    model.warn(f"virtual method {key[2]} for {qualified(owner)} has no complete slot/symbol")
            if owner is None or slot is None or not linkage or not symbol:
                continue
            owner_slots = method_slots.setdefault(owner["ref"], {})
            owner_conflicts = conflicting_slots.setdefault(owner["ref"], set())
            if slot in owner_conflicts:
                continue
            previous = owner_slots.get(slot)
            if previous is not None and previous != symbol["name"]:
                owner_conflicts.add(slot)
                owner_slots[slot] = "unknown"
                model.warn(f"vtable slot {slot} for {qualified(owner)} has conflicting symbols "
                           f"{previous} and {symbol['name']}")
                for key in list(function_slots):
                    if key[0] == owner["ref"] and function_slots[key] == slot:
                        del function_slots[key]
                continue
            owner_slots[slot] = symbol["name"]
            function_slots[(owner["ref"], symbol["name"])] = slot

        types_by_ref = {item["ref"]: item for item in model.types}
        for owner_ref in incomplete_owners:
            item = types_by_ref.get(owner_ref)
            if item is not None:
                item["complete"] = False

        def merged_slots(owner_ref, seen=None):
            seen = set() if seen is None else seen
            if owner_ref in seen:
                return {}
            seen.add(owner_ref)
            result = {}
            item = types_by_ref.get(owner_ref)
            if item is None:
                return None
            bases = item.get("bases", ())
            # A single address point cannot describe multiple or virtual
            # bases.  Do not merge their slots or guess secondary offsets.
            if len(bases) > 1 or any(base.get("virtual") for base in bases):
                return None
            for base in bases:
                base_item = types_by_ref.get(base["ref"])
                if base_item is None or not base_item.get("complete", False):
                    return None
                inherited = merged_slots(base["ref"], set(seen))
                if inherited is None:
                    return None
                result.update(inherited)
            result.update(method_slots.get(owner_ref, {}))
            return result

        vtable_by_owner = {}
        for die in dies:
            if die["tag"] != "DW_TAG_variable":
                continue
            linkage = linkage_name(die) or ""
            if not linkage.startswith(("_ZTV", "__ZTV")):
                if linkage.startswith("??_7"):
                    model.warn(f"vtable {linkage} has no complete address point/slot information")
                continue
            owner = parent_of(die, ("DW_TAG_class_type", "DW_TAG_structure_type", "DW_TAG_union_type"))
            symbol = self.symbols.resolve(linkage, "object")
            if owner is None or not symbol:
                model.warn(f"vtable {linkage} has no complete owner or linker symbol")
                continue
            if self.image.cpp_abi != "itanium":
                model.warn(f"vtable {linkage} uses an unknown vtable address-point rule")
                continue
            slots = merged_slots(owner["ref"])
            inheritance_complete = slots is not None
            if slots is None:
                # Keep the primary vtable's own known slots, but do not claim
                # that an unknown inherited or secondary layout is complete.
                slots = method_slots.get(owner["ref"], {})
                model.warn(f"vtable {linkage} has incomplete or unsupported inheritance; only known slots were exported")
            highest = max(slots) if slots else -1
            slot_records = [{"index": index, "symbol": slots.get(index, "unknown")}
                            for index in range(highest + 1)]
            complete = inheritance_complete and bool(slot_records) and all(
                slot["symbol"] != "unknown" for slot in slot_records)
            owner_type = types_by_ref.get(owner["ref"])
            if (owner_type is None or not owner_type.get("complete", False) or
                    conflicting_slots.get(owner["ref"])):
                complete = False
            for candidate in subprograms_by_owner.get(owner["ref"], ()):
                if ("virtual" in (attr(candidate, "DW_AT_virtuality") or "") and
                        vtable_slot(candidate) is None):
                    complete = False
            # The Itanium ABI places offset-to-top and RTTI in the two pointer
            # sized words before the address point.  Both are optional in the
            # manifest; the address point itself follows from that ABI rule.
            address_point = symbol["rva"] + 2 * self.image.pointer_size
            record = {"ref": die["ref"], "owner_ref": owner["ref"], "for_base_ref": None,
                      "rva": symbol["rva"], "address_point": address_point, "complete": complete,
                      "rtti": None, "offset_to_top": None, "slots": slot_records}
            model.vtables.append(record)
            vtable_by_owner[owner["ref"]] = record
            if not complete:
                model.warn(f"vtable {linkage} has missing or unknown slots")
            item = types_by_ref.get(owner["ref"])
            if item is not None and not complete:
                item["complete"] = False

        for function in model.functions:
            if not function["virtual"]:
                continue
            owner_ref = function["owner_ref"]
            slot = function_slots.get((owner_ref, function["symbol"]))
            vtable = vtable_by_owner.get(owner_ref)
            if vtable is not None and slot is not None:
                function["vtable_ref"] = vtable["ref"]
                function["slot"] = slot
            else:
                model.warn(f"virtual method {function['symbol']} has no known vtable/slot; vtable=- and slot=-")
                item = types_by_ref.get(owner_ref)
                if item is not None:
                    item["complete"] = False

        if not model.types and not model.functions and not model.globals:
            model.warn("the DWARF contains no usable manifest records")
        return model
