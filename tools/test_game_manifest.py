#!/usr/bin/env python3
"""Tests for tools/game_manifest.py and its optional debug readers."""
import copy
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import game_manifest as gm
import game_manifest_image as gi
import game_manifest_debug as gd
import game_manifest_dwarf as gdwarf
import game_manifest_pdb as gpdb


def image(fmt="ELF"):
    result = gi.Image(b"fixture executable", fmt, "x86-64", 8, 0x400000 if fmt == "ELF" else 0x140000000,
                      fmt == "PE")
    result.path = "/tmp/fixture"
    return result


def symbols():
    result = gi.SymbolTable()
    for name, rva, kind in (
        ("?function@@YAHH@Z", 0x1000, "function"),
        ("?Virtual@Base@@UEAAXH@Z", 0x1100, "function"),
        ("?Method@Example@@UEAAXN@Z", 0x1110, "function"),
        ("?Static@Example@@2HA", 0x2000, "object"),
        ("?object@@3VExample@@A", 0x2008, "object"),
        ("??_7Example@@6B@", 0x3000, "object"),
    ):
        result.add(name, rva, kind)
    result.complete = True
    return result


def debug_model():
    model = gd.DebugModel("dwarf")
    model.types = [
        {"ref": "0x1", "kind": "struct", "name": "Demo::Base", "complete": True, "size": 16, "align": 8,
         "bases": [], "fields": [{"name": "base", "offset": 8, "type": "int", "access": "public"}]},
        {"ref": "0x2", "kind": "class", "name": "Demo::Example", "complete": True, "size": 24, "align": 8,
         "bases": [{"ref": "0x1", "offset": 0, "virtual": False}],
         "fields": [{"name": "odd\"\\\n", "offset": 16, "type": "int", "access": "public"}]},
        {"ref": "0x3", "kind": "enum", "name": "Demo::Kind", "complete": True, "size": 4, "align": 4,
         "underlying": "int", "values": [{"name": "First", "value": 0}, {"name": "Second", "value": 1}]},
        {"ref": "0x4", "kind": "typedef", "name": "Demo::Alias", "complete": True, "size": 4, "align": 4,
         "underlying": "int"},
    ]
    model.functions = [
        {"ref": "free", "owner_ref": None, "name": "function", "symbol": "?function@@YAHH@Z", "rva": 0x1000,
         "access": "none", "static": False, "virtual": False, "convention": "default", "return": "int",
         "params": ["int"], "vtable_ref": None, "slot": None, "thunk": None, "kind": "regular"},
        {"ref": "method", "owner_ref": "0x2", "name": "Method", "symbol": "?Method@Example@@UEAAXN@Z",
         "rva": 0x1110, "access": "public", "static": False, "virtual": True, "convention": "default",
         "return": "void", "params": ["double"], "vtable_ref": "vtable", "slot": 1, "thunk": None,
         "kind": "regular"},
        {"ref": "virtual-base", "owner_ref": "0x1", "name": "Virtual", "symbol": "?Virtual@Base@@UEAAXH@Z",
         "rva": 0x1100, "access": "public", "static": False, "virtual": True, "convention": "default",
         "return": "void", "params": ["int"], "vtable_ref": "vtable-base", "slot": 0, "thunk": None,
         "kind": "regular"},
    ]
    model.vtables = [
        {"ref": "vtable-base", "owner_ref": "0x1", "for_base_ref": None, "rva": 0x2800,
         "address_point": 0x2800, "complete": True, "rtti": None, "offset_to_top": None,
         "slots": [{"index": 0, "symbol": "?Virtual@Base@@UEAAXH@Z"}]},
        {"ref": "vtable", "owner_ref": "0x2", "for_base_ref": None, "rva": 0x3000,
         "address_point": 0x3000, "complete": True, "rtti": None, "offset_to_top": None,
         "slots": [{"index": 0, "symbol": "?Virtual@Base@@UEAAXH@Z"},
                   {"index": 1, "symbol": "?Method@Example@@UEAAXN@Z"}]},
    ]
    model.globals = [
        {"ref": "static", "name": "Demo::Example::Static", "symbol": "?Static@Example@@2HA", "rva": 0x2000,
         "type": "int", "size": 4, "owner_ref": "0x2", "access": "public"},
        {"ref": "object", "name": "Demo::object", "symbol": "?object@@3VExample@@A", "rva": 0x2008,
         "type": "Demo::Example", "size": 24, "owner_ref": None, "access": "none"},
    ]
    return model


class RendererTests(unittest.TestCase):
    def test_full_manifest_is_deterministic_and_references_resolve(self):
        first_image = image()
        first_symbols = symbols()
        first_debug = debug_model()
        text, renderer = gm.render_manifest(first_image, first_symbols, first_debug, source_revision="test")
        self.assertIn("symbols_complete=true", text)
        self.assertIn("layout_complete=true", text)
        self.assertIn('[type t0]', text)
        self.assertIn('base type=t1 offset=0x0 virtual=false', text)
        self.assertIn('field name="odd\\"\\\\\\n" offset=0x10 type="int" access=public', text)
        self.assertIn('param 0="double"', text)
        self.assertIn('slot 1="?Method@Example@@UEAAXN@Z"', text)
        self.assertIn('owner=t2 access=public', text)
        self.assertNotIn("runtime base", text)
        self.assertTrue(text.endswith("\n"))
        self.assertNotIn("\r", text)

        second_image = image()
        second_symbols = symbols()
        second_debug = debug_model()
        second_text, _ = gm.render_manifest(second_image, second_symbols, second_debug, source_revision="test")
        self.assertEqual(text, second_text)

    def test_missing_debug_and_unknown_slots_are_honest(self):
        debug = gd.DebugModel("none")
        debug.complete = False
        debug.warn("no debug information")
        table = symbols()
        table.complete = False
        text, renderer = gm.render_manifest(image(), table, debug)
        self.assertIn("debug_info=none", text)
        self.assertIn("symbols_complete=false", text)
        self.assertIn("layout_complete=false", text)
        self.assertNotIn("[type ", text)

        debug = debug_model()
        debug.functions[1]["vtable_ref"] = None
        debug.functions[1]["slot"] = None
        debug.vtables = [v for v in debug.vtables if v["ref"] != "vtable"]
        text, _ = gm.render_manifest(image(), symbols(), debug)
        self.assertIn("virtual=true", text)
        self.assertIn("vtable=-\nslot=-", text)
        self.assertIn("layout_complete=false", text)

    def test_repeated_records_are_canonicalized_and_references_remapped(self):
        debug = debug_model()
        duplicate_type = copy.deepcopy(debug.types[1])
        duplicate_type["ref"] = "0xduplicate"
        debug.types.append(duplicate_type)
        duplicate_function = copy.deepcopy(debug.functions[0])
        duplicate_function["ref"] = "duplicate-free"
        debug.functions.append(duplicate_function)
        text, renderer = gm.render_manifest(image(), symbols(), debug)
        self.assertEqual(len(renderer.types), 4)
        self.assertEqual(len(renderer.functions), 3)
        self.assertIn("layout_complete=true", text)
        for item in renderer.types:
            for base in item.get("bases", []):
                self.assertIn(base["ref"], renderer.type_ids)

    def test_invalid_enum_is_not_emitted_as_an_empty_section(self):
        debug = debug_model()
        debug.types = [item for item in debug.types if item["kind"] != "enum"]
        debug.types.append({"ref": "0xbad", "kind": "enum", "name": "Broken", "complete": True,
                            "underlying": None, "values": []})
        text, _ = gm.render_manifest(image(), symbols(), debug)
        self.assertNotIn('name="Broken"', text)
        self.assertIn("layout_complete=false", text)

    def test_invalid_type_cannot_leave_a_dangling_base_id(self):
        debug = debug_model()
        debug.types.append({"ref": "0xbad", "kind": "enum", "name": "Broken", "complete": True,
                            "underlying": None, "values": []})
        debug.types[1]["bases"] = [{"ref": "0xbad", "offset": 0, "virtual": False}]
        text, _ = gm.render_manifest(image(), symbols(), debug)
        self.assertNotIn("base type=", text)
        self.assertIn("layout_complete=false", text)

    def test_namespace_global_access_is_dash_on_symbol_records(self):
        text, _ = gm.render_manifest(image(), symbols(), debug_model())
        symbol_section = text.split("[symbols]\n", 1)[1].split("\n[type ", 1)[0]
        self.assertNotIn("access=none", symbol_section)
        self.assertIn("access=-", symbol_section)

    def test_ambiguous_symbol_name_is_not_used_for_a_function(self):
        debug = debug_model()
        debug.types = []
        debug.vtables = []
        debug.globals = []
        function = copy.deepcopy(debug.functions[0])
        function.update({"symbol": "foo", "rva": 0x1000})
        debug.functions = [function]
        table = gi.SymbolTable()
        table.add("foo", 0x1000, "function")
        table.add("foo", 0x2000, "function")
        table.complete = True
        self.assertIsNone(table.resolve("foo", "function", 0x1000))
        text, _ = gm.render_manifest(image(), table, debug)
        self.assertNotIn("[function ", text)
        self.assertIn("layout_complete=false", text)

    def test_invalid_vtable_base_is_omitted(self):
        debug = debug_model()
        debug.vtables[0]["for_base_ref"] = "0xmissing"
        text, renderer = gm.render_manifest(image(), symbols(), debug)
        self.assertEqual([item["ref"] for item in renderer.vtables], ["vtable"])
        self.assertIn("layout_complete=false", text)

    def test_virtual_function_without_slot_marks_vtable_incomplete(self):
        debug = debug_model()
        debug.functions[1]["slot"] = None
        text, renderer = gm.render_manifest(image(), symbols(), debug)
        vtable = next(item for item in renderer.vtables if item["ref"] == "vtable")
        self.assertFalse(vtable["complete"])
        self.assertIn("slot=-", text)
        self.assertIn("layout_complete=false", text)


class ParserTests(unittest.TestCase):
    def test_dwarf_tree_and_numeric_attributes(self):
        text = """0x00000000: DW_TAG_compile_unit
              DW_AT_name\t(\"fixture.cpp\")
0x00000010:   DW_TAG_namespace
                DW_AT_name\t(\"Demo\")
0x00000020:     DW_TAG_structure_type
                  DW_AT_name\t(\"Base\")
                  DW_AT_byte_size\t(0x10)
0x00000030:       DW_TAG_member
                    DW_AT_name\t(\"field\")
                    DW_AT_data_member_location\t(0x0c)
0x00000040:       NULL
0x00000050:     NULL
0x00000060:   NULL
"""
        dies, by_ref = gdwarf._parse_dies(text)
        self.assertEqual(len(dies), 4)
        structure = by_ref["0x20"]
        self.assertEqual(structure["parent"]["ref"], "0x10")
        self.assertEqual(gdwarf._integer(structure["attrs"]["DW_AT_byte_size"]), 16)
        member = structure["children"][0]
        self.assertEqual(gdwarf._integer(member["attrs"]["DW_AT_data_member_location"]), 12)

    def test_pdb_shape_count_and_msvc_vtable_name(self):
        record = {"kind": "LF_VTSHAPE", "lines": ["           Bytes (", "             0000: 06000A00 020055F1                |........|", "           )"]}
        self.assertEqual(gpdb._shape_count(record), 2)
        self.assertEqual(gpdb._vtable_owner("??_7Example@Demo@@6B@"), "Demo::Example")

    def test_symbol_lookup_does_not_cross_kinds_or_aliases(self):
        table = gi.SymbolTable()
        table.add("object", 0x10, "object")
        table.add("function", 0x20, "function")
        table.add("alias", 0x20, "function")
        self.assertIsNone(table.resolve("object", "function"))
        self.assertIsNone(table.at_rva(0x10, "function"))
        self.assertIsNone(table.at_rva_unique(0x20, "function"))
        self.assertEqual(table.at_rva_unique(0x10, "object")["name"], "object")

    def test_filtered_dwarf_retains_specification_targets(self):
        table = gi.SymbolTable()
        table.add("_Z3foov", 0x1000, "function")
        text = """0x00000000: DW_TAG_compile_unit
0x00000010:   DW_TAG_subprogram
                DW_AT_low_pc (0x00001000)
                DW_AT_linkage_name (\"_Z3foov\")
                DW_AT_specification (0x00000020 \"_Z3foov\")
0x00000030:     NULL
0x00000020:   DW_TAG_subprogram
                DW_AT_name (\"foo\")
                DW_AT_declaration (true)
0x00000040:     DW_TAG_formal_parameter
                  DW_AT_name (\"value\")
                  DW_AT_type (0x00000050 \"int\")
0x00000050:     NULL
0x00000060:   NULL
0x00000070:   DW_TAG_subprogram
                DW_AT_linkage_name (\"_Z3barv\")
0x00000080:     DW_TAG_formal_parameter
                  DW_AT_name (\"ignored\")
0x00000090:     NULL
0x000000a0:   NULL
"""
        needed = gdwarf._find_needed_refs(text.splitlines(), table, 0)
        dies, by_ref = gdwarf._parse_dies_filtered(text.splitlines(), table, 0, needed)
        self.assertIn("0x20", by_ref)
        self.assertIn("0x10", by_ref)
        self.assertNotIn("0x70", by_ref)
        self.assertEqual(len(by_ref["0x20"]["children"]), 1)

    def test_codeview_attributes_stop_at_the_next_named_field(self):
        lines = ["vtable: <no type>, base list: <no type>, field list: 0x1003"]
        self.assertEqual(gpdb._value(lines, "vtable"), "<no type>")
        self.assertEqual(gpdb._ref_after(lines, "vtable"), (None, None))
        self.assertEqual(gpdb._ref_after(lines, "field list"), ("0x1003", None))

    def test_pdb_static_match_precedence_and_vtable_ids(self):
        members = [
            {"qualified": "A::Value", "name": "Value", "type_ref": "0x1"},
            {"qualified": "B::Value", "name": "Value", "type_ref": "0x1"},
        ]
        canonical = lambda value: value
        self.assertEqual(gpdb._static_candidates(members, "A::Value", "0x1", canonical), [members[0]])
        self.assertEqual(gpdb._static_candidates(members, "C::Value", "0x1", canonical), [])
        first = gpdb._vtable_ref({"name": "??_7A@@6B@", "rva": 0x1000})
        second = gpdb._vtable_ref({"name": "??_7A@@6B@", "rva": 0x2000})
        self.assertNotEqual(first, second)

    def test_app_manifest_output_is_outside_the_signed_bundle(self):
        exe = "build/macos/gtasa-pc.app/Contents/MacOS/gtasa-pc"
        self.assertEqual(gm.default_output(exe), "build/macos/gtasa-pc.modding.txt")
        self.assertEqual(gm.default_output(exe, True, "x86-64"),
                         "build/macos/gtasa-pc.x86-64.modding.txt")

    def test_pe_map_preserves_the_exact_coff_name(self):
        pe = 0x80
        data = bytearray(512)
        data[:2] = b"MZ"
        struct.pack_into("<I", data, 0x3C, pe)
        data[pe:pe + 4] = bytes((80, 69, 0, 0))
        struct.pack_into("<H", data, pe + 4, 0x8664)
        struct.pack_into("<H", data, pe + 24, 0x20B)
        struct.pack_into("<Q", data, pe + 24 + 24, 0x140000000)
        struct.pack_into("<H", data, pe + 24 + 70, 0x40)
        with tempfile.NamedTemporaryFile("w", delete=False) as stream:
            stream.write(" 0001:00000000 _fltused 140001000 f object" + chr(10))
            stream.write(" 0001:00001000 " + chr(0x7f) + "ADVAPI32_NULL_THUNK_DATA 140002000 f object" + chr(10))
            map_path = stream.name
        try:
            img, table = gi._pe(bytes(data), map_path)
        finally:
            os.unlink(map_path)
        self.assertEqual([record["name"] for record in table.records], ["_fltused"])
        self.assertEqual(table.records[0]["rva"], 0x1000)
        self.assertFalse(table.complete)
        self.assertTrue(any("control character" in warning for warning in table.warnings))
        text, _ = gm.render_manifest(img, table, gd.DebugModel("none"))
        self.assertIn("symbols_complete=false", text)
        self.assertNotIn("ADVAPI32_NULL_THUNK_DATA", text)

    def test_elf32_program_headers_use_their_three_fields(self):
        data = bytearray(84)
        data[:16] = b"\x7fELF" + bytes((1, 1, 1)) + bytes(9)
        struct.pack_into("<HHIIIIIHHHHHH", data, 16,
                         2, 3, 1, 0, 52, 0, 0, 52, 32, 1, 40, 0, 0)
        struct.pack_into("<IIIIIIII", data, 52,
                         1, 0, 0x400000, 0, 84, 84, 5, 0x1000)
        img, _ = gi._elf(bytes(data))
        self.assertEqual(img.arch, "i386")
        self.assertEqual(img.base, 0x400000)

    @staticmethod
    def function_die(linkage_attribute="DW_AT_linkage_name", low_pc=0x1000, return_attr=None):
        attrs = {"DW_AT_name": "\"foo\"", "DW_AT_low_pc": f"(0x{low_pc:x})"}
        if linkage_attribute:
            attrs[linkage_attribute] = "\"_Z3foov\""
        if return_attr is not None:
            attrs["DW_AT_type"] = return_attr
        return {"ref": "0x10", "tag": "DW_TAG_subprogram", "attrs": attrs,
                "children": [], "parent": None, "depth": 0}

    def test_macho_linkage_name_and_rva_zero_are_supported(self):
        macho = gi.Image(b"fixture", "Mach-O", "x86-64", 8, 0, True)
        macho.path = "/tmp/fixture"
        table = gi.SymbolTable()
        table.add("_Z3foov", 0x1000, "function")
        table.complete = True
        die = self.function_die("DW_AT_MIPS_linkage_name")
        model = gdwarf.DWARFBackend(macho, table)._model([die], {"0x10": die})
        self.assertEqual(len(model.functions), 1)

        zero_image = gi.Image(b"fixture", "ELF", "x86-64", 8, 0, True)
        zero_image.path = "/tmp/fixture"
        zero_table = gi.SymbolTable()
        zero_table.add("foo", 0, "unknown")
        zero_table.complete = True
        zero_die = self.function_die(None, 0)
        zero_model = gdwarf.DWARFBackend(zero_image, zero_table)._model([zero_die], {"0x10": zero_die})
        self.assertEqual(len(zero_model.functions), 1)
        self.assertEqual(zero_model.functions[0]["rva"], 0)

    def test_unresolved_return_type_is_not_invented_as_void(self):
        img = gi.Image(b"fixture", "ELF", "x86-64", 8, 0, True)
        img.path = "/tmp/fixture"
        table = gi.SymbolTable()
        table.add("_Z3foov", 0x1000, "function")
        table.complete = True
        unresolved = self.function_die(return_attr="(0x999)")
        model = gdwarf.DWARFBackend(img, table)._model([unresolved], {"0x10": unresolved})
        self.assertEqual(model.functions, [])
        self.assertTrue(model.warnings)
        plain = self.function_die()
        model = gdwarf.DWARFBackend(img, table)._model([plain], {"0x10": plain})
        self.assertEqual(model.functions[0]["return"], "void")

    def test_unmatched_external_function_is_reported_for_degradation(self):
        text = """0x00000000: DW_TAG_compile_unit
0x00000010:   DW_TAG_subprogram
                DW_AT_name (\"foo\")
                DW_AT_low_pc (0x00001000)
                DW_AT_external (true)
0x00000020:     NULL
0x00000030:   NULL
"""
        skipped = []
        gdwarf._find_needed_refs(text.splitlines(), gi.SymbolTable(), 0, skipped)
        self.assertEqual(len(skipped), 1)
        self.assertEqual(skipped[0]["ref"], "0x10")

    @staticmethod
    def enum_dump(second_value):
        lines = []
        for base, value in ((0, 0), (0x100, second_value)):
            lines.extend([
                f"0x{base:x}: DW_TAG_compile_unit",
                f"0x{base + 0x10:x}:   DW_TAG_enumeration_type",
                "                DW_AT_name (\"Kind\")",
                "                DW_AT_byte_size (0x04)",
                "                DW_AT_type (0x1 \"int\")",
                f"0x{base + 0x20:x}:     DW_TAG_enumerator",
                "                  DW_AT_name (\"Value\")",
                f"                  DW_AT_const_value ({value})",
                f"0x{base + 0x30:x}:     NULL",
                f"0x{base + 0x40:x}:   NULL",
            ])
        return "\n".join(lines) + "\n"

    def test_conflicting_duplicate_enums_are_not_silently_deduplicated(self):
        conflicts = []
        dies, _ = gdwarf._parse_dies_filtered(self.enum_dump(1).splitlines(), gi.SymbolTable(), 0, set(), conflicts)
        self.assertEqual(len(conflicts), 1)
        enums = [die for die in dies if die["tag"] == "DW_TAG_enumeration_type"]
        self.assertEqual(len(enums), 1)
        self.assertTrue(enums[0]["enum_conflict"])
        identical = []
        dies, _ = gdwarf._parse_dies_filtered(self.enum_dump(0).splitlines(), gi.SymbolTable(), 0, set(), identical)
        self.assertEqual(identical, [])
        self.assertEqual(len([die for die in dies if die["tag"] == "DW_TAG_enumeration_type"]), 1)

    def test_multiple_inheritance_does_not_merge_vtable_slots(self):
        img = gi.Image(b"fixture", "ELF", "x86-64", 8, 0x400000, True)
        img.path = "/tmp/fixture"
        table = gi.SymbolTable()
        for name, rva, kind in (("_ZN2B1b1Ev", 0x1000, "function"),
                                ("_ZN2B2b2Ev", 0x2000, "function"), ("_ZTV1D", 0x5000, "object")):
            table.add(name, rva, kind)
        table.complete = True

        def die(ref, tag, name=None, parent=None, attrs=None):
            attributes = dict(attrs or {})
            if name is not None:
                attributes["DW_AT_name"] = f"\"{name}\""
            return {"ref": ref, "tag": tag, "attrs": attributes, "children": [], "parent": parent, "depth": 0}

        b1 = die("0x1", "DW_TAG_class_type", "B1", attrs={"DW_AT_byte_size": "(0x08)"})
        b2 = die("0x2", "DW_TAG_class_type", "B2", attrs={"DW_AT_byte_size": "(0x08)"})
        derived = die("0x3", "DW_TAG_class_type", "D", attrs={"DW_AT_byte_size": "(0x10)"})
        dies = [b1, b2, derived]
        for base, ref, offset in ((b1, "0x11", "0x0"), (b2, "0x12", "0x08")):
            inheritance = die(ref, "DW_TAG_inheritance", derived, attrs={
                "DW_AT_type": f"({base['ref']} \"{base['attrs']['DW_AT_name']}\")",
                "DW_AT_data_member_location": f"({offset})"})
            derived["children"].append(inheritance)
            dies.append(inheritance)
        for owner, ref, name, linkage, rva in ((b1, "0x21", "b1", "_ZN2B1b1Ev", 0x1000),
                                                (b2, "0x22", "b2", "_ZN2B2b2Ev", 0x2000)):
            method = die(ref, "DW_TAG_subprogram", name, owner, attrs={
                "DW_AT_linkage_name": f"\"{linkage}\"", "DW_AT_low_pc": f"(0x{img.base + rva:x})",
                "DW_AT_virtuality": "(DW_VIRTUALITY_virtual)", "DW_AT_vtable_elem_location": "DW_OP_constu 1"})
            owner["children"].append(method)
            dies.append(method)
        vtable = die("0x30", "DW_TAG_variable", "_vtableD", derived,
                     attrs={"DW_AT_linkage_name": "\"_ZTV1D\""})
        derived["children"].append(vtable)
        dies.append(vtable)
        model = gdwarf.DWARFBackend(img, table)._model(dies, {item["ref"]: item for item in dies})
        self.assertEqual(len(model.vtables), 1)
        self.assertFalse(model.vtables[0]["complete"])
        self.assertFalse(model.complete)
        self.assertTrue(any("inheritance" in warning for warning in model.warnings))

    def test_conflicting_vtable_slots_are_unknown_not_complete(self):
        img = gi.Image(b"fixture", "ELF", "x86-64", 8, 0x400000, True)
        img.path = "/tmp/fixture"
        table = gi.SymbolTable()
        for name, rva, kind in (("_ZN1AD0Ev", 0x1000, "function"), ("_ZN1AD2Ev", 0x2000, "function"),
                                ("_ZTV1A", 0x5000, "object")):
            table.add(name, rva, kind)
        table.complete = True

        def die(ref, tag, name=None, parent=None, attrs=None):
            attributes = dict(attrs or {})
            if name is not None:
                attributes["DW_AT_name"] = f"\"{name}\""
            return {"ref": ref, "tag": tag, "attrs": attributes, "children": [], "parent": parent, "depth": 0}

        owner = die("0x1", "DW_TAG_class_type", "A", attrs={"DW_AT_byte_size": "(0x08)"})
        dies = [owner]
        for ref, linkage, rva in (("0x21", "_ZN1AD0Ev", 0x1000), ("0x22", "_ZN1AD2Ev", 0x2000)):
            method = die(ref, "DW_TAG_subprogram", "~A", owner, attrs={
                "DW_AT_linkage_name": f"\"{linkage}\"", "DW_AT_low_pc": f"(0x{img.base + rva:x})",
                "DW_AT_virtuality": "(DW_VIRTUALITY_virtual)", "DW_AT_vtable_elem_location": "DW_OP_constu 0"})
            owner["children"].append(method)
            dies.append(method)
        vtable = die("0x30", "DW_TAG_variable", "_vtableA", owner,
                     attrs={"DW_AT_linkage_name": "\"_ZTV1A\""})
        owner["children"].append(vtable)
        dies.append(vtable)
        model = gdwarf.DWARFBackend(img, table)._model(dies, {item["ref"]: item for item in dies})
        self.assertEqual(len(model.vtables), 1)
        self.assertFalse(model.vtables[0]["complete"])
        self.assertEqual(model.vtables[0]["slots"][0]["symbol"], "unknown")
        self.assertTrue(all(function["slot"] is None for function in model.functions))
        self.assertFalse(model.complete)

    def test_incomplete_base_makes_derived_vtable_incomplete(self):
        img = gi.Image(b"fixture", "ELF", "x86-64", 8, 0x400000, True)
        img.path = "/tmp/fixture"
        table = gi.SymbolTable()
        table.add("_ZN1D1fEv", 0x1000, "function")
        table.add("_ZTV1D", 0x5000, "object")
        table.complete = True

        def die(ref, tag, name=None, parent=None, attrs=None):
            attributes = dict(attrs or {})
            if name is not None:
                attributes["DW_AT_name"] = f"\"{name}\""
            return {"ref": ref, "tag": tag, "attrs": attributes, "children": [], "parent": parent, "depth": 0}

        base = die("0x1", "DW_TAG_class_type", "B", attrs={"DW_AT_declaration": "(true)"})
        derived = die("0x2", "DW_TAG_class_type", "D", attrs={"DW_AT_byte_size": "(0x08)"})
        inheritance = die("0x11", "DW_TAG_inheritance", derived, attrs={
            "DW_AT_type": "(0x1 \"B\")", "DW_AT_data_member_location": "(0x0)"})
        method = die("0x21", "DW_TAG_subprogram", "f", derived, attrs={
            "DW_AT_linkage_name": "\"_ZN1D1fEv\"", "DW_AT_low_pc": "(0x401000)",
            "DW_AT_virtuality": "(DW_VIRTUALITY_virtual)", "DW_AT_vtable_elem_location": "DW_OP_constu 0"})
        vtable = die("0x30", "DW_TAG_variable", "_vtableD", derived,
                     attrs={"DW_AT_linkage_name": "\"_ZTV1D\""})
        derived["children"].extend((inheritance, method, vtable))
        dies = [base, derived, inheritance, method, vtable]
        model = gdwarf.DWARFBackend(img, table)._model(dies, {item["ref"]: item for item in dies})
        self.assertEqual(len(model.vtables), 1)
        self.assertFalse(model.vtables[0]["complete"])
        self.assertFalse(model.complete)

    def test_unsymboled_virtual_base_method_makes_derived_vtable_incomplete(self):
        text = """0x00000000: DW_TAG_compile_unit
0x00000010:   DW_TAG_class_type
                DW_AT_name (\"B\")
                DW_AT_byte_size (0x08)
0x00000020:     DW_TAG_subprogram
                  DW_AT_name (\"g\")
                  DW_AT_virtuality (DW_VIRTUALITY_virtual)
                  DW_AT_vtable_elem_location (DW_OP_constu 1)
0x00000030:     NULL
0x00000040:   NULL
"""
        needed = gdwarf._find_needed_refs(text.splitlines(), gi.SymbolTable(), 0)
        dies, by_ref = gdwarf._parse_dies_filtered(text.splitlines(), gi.SymbolTable(), 0, needed)
        self.assertIn("0x20", by_ref)

        img = gi.Image(b"fixture", "ELF", "x86-64", 8, 0x400000, True)
        img.path = "/tmp/fixture"
        table = gi.SymbolTable()
        table.add("_ZN1D1fEv", 0x1000, "function")
        table.add("_ZTV1D", 0x5000, "object")
        table.complete = True

        def die(ref, tag, name=None, parent=None, attrs=None):
            attributes = dict(attrs or {})
            if name is not None:
                attributes["DW_AT_name"] = f"\"{name}\""
            return {"ref": ref, "tag": tag, "attrs": attributes, "children": [], "parent": parent, "depth": 0}

        base = die("0x1", "DW_TAG_class_type", "B", attrs={"DW_AT_byte_size": "(0x08)"})
        virtual = die("0x2", "DW_TAG_subprogram", "g", base, attrs={
            "DW_AT_virtuality": "(DW_VIRTUALITY_virtual)", "DW_AT_vtable_elem_location": "DW_OP_constu 1"})
        derived = die("0x3", "DW_TAG_class_type", "D", attrs={"DW_AT_byte_size": "(0x10)"})
        inheritance = die("0x11", "DW_TAG_inheritance", derived, attrs={
            "DW_AT_type": "(0x1 \"B\")", "DW_AT_data_member_location": "(0x0)"})
        method = die("0x21", "DW_TAG_subprogram", "f", derived, attrs={
            "DW_AT_linkage_name": "\"_ZN1D1fEv\"", "DW_AT_low_pc": "(0x401000)",
            "DW_AT_virtuality": "(DW_VIRTUALITY_virtual)", "DW_AT_vtable_elem_location": "DW_OP_constu 0"})
        vtable = die("0x30", "DW_TAG_variable", "_vtableD", derived,
                     attrs={"DW_AT_linkage_name": "\"_ZTV1D\""})
        base["children"].append(virtual)
        derived["children"].extend((inheritance, method, vtable))
        dies = [base, virtual, derived, inheritance, method, vtable]
        model = gdwarf.DWARFBackend(img, table)._model(dies, {item["ref"]: item for item in dies})
        self.assertEqual(len(model.vtables), 1)
        self.assertFalse(model.vtables[0]["complete"])
        self.assertFalse(model.complete)
        self.assertTrue(any("no complete slot/symbol" in warning for warning in model.warnings))

    @staticmethod
    def thin_macho():
        def segment(name, vmaddr, section=b"", sections=0):
            return struct.pack("<II16sQQQQIIII", 0x19, 72 + len(section),
                               name.encode().ljust(16, bytes((0,))), vmaddr, 0x1000, 0, 0, 0, 0, sections, 0) + section

        pagezero = segment("__PAGEZERO", 0)
        text_section = struct.pack("<16s16sQQIIIIIIII", b"__text".ljust(16, bytes((0,))),
                                   b"__TEXT".ljust(16, bytes((0,))), 0x100000000, 0x1000,
                                   0, 0, 0, 0, 0x80000400, 0, 0, 0)
        text = segment("__TEXT", 0x100000000, text_section, 1)
        symtab = struct.pack("<IIIIII", 2, 24, 0, 1, 0, 0)
        commands_size = len(pagezero) + len(text) + len(symtab)
        header = bytes((0xCF, 0xFA, 0xED, 0xFE)) + struct.pack(
            "<IIIIIII", 0x01000007, 3, 2, 3, commands_size, 0x200000, 0)
        symoff = len(header) + commands_size
        strings = bytes((0,)) + b"foo" + bytes((0,))
        symtab = struct.pack("<IIIIII", 2, 24, symoff, 1, symoff + 16, len(strings))
        header = bytes((0xCF, 0xFA, 0xED, 0xFE)) + struct.pack(
            "<IIIIIII", 0x01000007, 3, 2, 3, commands_size, 0x200000, 0)
        symbol = struct.pack("<IBBHQ", 1, 0x0F, 1, 0, 0x1000003D0)
        return header + pagezero + text + symtab + symbol + strings

    def test_macho_text_base_and_fat64_are_decoded(self):
        thin = self.thin_macho()
        image, table = gi._macho(thin)
        self.assertEqual(image.base, 0x100000000)
        self.assertEqual(table.records[0]["rva"], 0x3D0)
        fat = (bytes((0xCA, 0xFE, 0xBA, 0xBF)) + struct.pack(">I", 1) +
               struct.pack(">IIQQII", 0x01000007, 3, 40, len(thin), 0, 0) + thin)
        image, table = gi._macho(fat, "x86_64")
        self.assertTrue(image.universal)
        self.assertEqual(image.base, 0x100000000)
        self.assertEqual(table.records[0]["rva"], 0x3D0)


@unittest.skipUnless(sys.platform.startswith("linux") and shutil.which("clang++") and shutil.which("llvm-dwarfdump"),
                     "needs a Linux clang++ and llvm-dwarfdump")
class IntegrationTests(unittest.TestCase):
    def test_real_dwarf_executable_through_cli(self):
        source = r'''
namespace Demo {
struct Base { virtual void Virtual(int); int base; };
class Example : public Base {
public:
  static int Static;
  int field;
  virtual void Method(double value);
};
void Base::Virtual(int) {}
void Example::Method(double) {}
int Example::Static = 7;
int function(int value) { return value; }
Example object;
}
int main() { return Demo::function(1) + Demo::Example::Static; }
'''
        with tempfile.TemporaryDirectory() as folder:
            cpp = os.path.join(folder, "fixture.cpp")
            exe = os.path.join(folder, "fixture")
            output = os.path.join(folder, "fixture.modding.txt")
            with open(cpp, "w") as stream:
                stream.write(source)
            subprocess.run(["clang++", "-g", "-O0", "-no-pie", cpp, "-o", exe], check=True,
                           capture_output=True, text=True)
            result = gm.main([exe, "-o", output, "--source-revision", "test"])
            self.assertEqual(result, 0)
            with open(output) as stream:
                text = stream.read()
            self.assertIn("debug_info=dwarf", text)
            self.assertIn('name="Demo::Example"', text)
            self.assertIn("[vtable ", text)
            self.assertIn('name="Demo::Example::Static"', text)
            self.assertIn("symbols_complete=true", text)

    def test_tls_symbols_are_not_image_rvas(self):
        with tempfile.TemporaryDirectory() as folder:
            source = os.path.join(folder, "tls.cpp")
            exe = os.path.join(folder, "tls")
            with open(source, "w") as stream:
                stream.write("__thread int tls_global = 3;" + chr(10) +
                             "int main() { return tls_global; }" + chr(10))
            subprocess.run(["clang++", "-g", "-no-pie", source, "-o", exe], check=True,
                           capture_output=True, text=True)
            _, table = gi.collect(exe)
            self.assertNotIn("tls_global", {record["name"] for record in table.records})
            self.assertFalse(table.complete)
            self.assertTrue(any("TLS symbol" in warning for warning in table.warnings))


if __name__ == "__main__":
    unittest.main()
