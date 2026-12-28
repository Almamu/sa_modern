#!/usr/bin/env python3
"""Writes src/Game/Pipes/PrelitOnlyModels.h, the world models PC 1.0's DFFs lost the building pipeline of (#5993).

usage: prelit-models.py --pc DIR --ps2 DIR [--check] [--list]

PC chooses a model's pipeline from its DFF (CCustomBuildingRenderer::IsCBPCPipelineAttached): an atomic with night
vertex colours, or one whose pipeline plugin (0x253F2F3) names a building pipeline, is drawn with its prelight by a
building pipeline and isn't lit by the world's lights. A few hundred of PC 1.0's world models have prelight (day
colours only) and no pipeline plugin, so they fall to RenderWare's default pipeline, and CEntity::CreateRwObject and
CObject's constructor light them as an object (bLightObject): Sweet's fake entrance, black on the PS2, is beige. The
PS2's DFFs carry each atomic's pipeline in its right-to-render plugin (0x1F: rwID_PDSPLUGIN and the pipeline's id),
the building ones 0x53F20080, 82, 8C, 8E and 90 (the PS2's IsCBPCPipelineAttached, 4bfff0), and theirs for these
models is one of those.

A model is listed when one of its PC atomics is prelit (rpGEOMETRYPRELIT), has no night colours (0x253F2F9) and no
pipeline plugin, and the same geometry of the PS2's DFF has a building pipeline. Models the PS2 also draws with its
default (lit) pipeline (a held cigarette, the parachute pack, the shooting range's targets...) aren't, so they stay
lit. --pc is a PC 1.0 game folder (models/gta3.img and gta_int.img), --ps2 the PS2 disc's top folder (PAL SLES-52541
v1.03: MODELS/GTA3.IMG and GTA_INT.IMG); both are only read. --list prints the models with what each image has.

The header is committed, so building never needs this tool or either game's files. --check writes nothing and fails
if the committed header isn't what it would write.
"""
import argparse
import difflib
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "src", "Game", "Pipes", "PrelitOnlyModels.h")
PS2_BUILDING_PIPES = {0x53F20080, 0x53F20082, 0x53F2008C, 0x53F2008E, 0x53F20090}
PDS_PLUGIN = 0x131
GEOMETRY_PRELIT = 0x08
GEOMETRY_NATIVE = 0x01000000


def img_entries(path):
    with open(path, "rb") as f:
        head = f.read(8)
        if head[:4] != b"VER2":
            sys.exit(f"{path}: not a VER2 image")
        count = struct.unpack_from("<I", head, 4)[0]
        directory = f.read(32 * count)
        for i in range(count):
            offset, streaming, size, name = struct.unpack_from("<IHH24s", directory, 32 * i)
            name = name.split(b"\0")[0].decode("latin-1").lower()
            if name.endswith(".dff"):
                f.seek(offset * 2048)
                yield name[:-4], f.read((streaming or size) * 2048)


def chunks(data, start, end):
    while start + 12 <= end:
        kind, size, _ = struct.unpack_from("<III", data, start)
        if start + 12 + size > end:
            return
        yield kind, start + 12, start + 12 + size
        start += 12 + size


def find(data, start, end, kind):
    return [c for c in chunks(data, start, end) if c[0] == kind]


def atomics(data):
    """(geometry index, geometry flags, night colours, PC pipeline id or None, PS2 pipeline id or None) per atomic."""
    for kind, start, end in chunks(data, 0, len(data)):
        if kind != 0x10:
            continue
        geometry_list = find(data, start, end, 0x1A)
        if not geometry_list:
            continue
        geometries = []
        for _, g_start, g_end in find(data, geometry_list[0][1], geometry_list[0][2], 0x0F):
            flags = struct.unpack_from("<I", data, find(data, g_start, g_end, 0x01)[0][1])[0]
            extension = find(data, g_start, g_end, 0x03)
            night = bool(extension and find(data, extension[0][1], extension[0][2], 0x253F2F9))
            geometries.append((flags, night))
        for _, a_start, a_end in find(data, start, end, 0x14):
            geometry = struct.unpack_from("<II", data, find(data, a_start, a_end, 0x01)[0][1])[1]
            pc_pipe = ps2_pipe = None
            extension = find(data, a_start, a_end, 0x03)
            if extension:
                pipeline = find(data, extension[0][1], extension[0][2], 0x253F2F3)
                if pipeline:
                    pc_pipe = struct.unpack_from("<I", data, pipeline[0][1])[0]
                right_to_render = find(data, extension[0][1], extension[0][2], 0x1F)
                if right_to_render:
                    plugin, pipe = struct.unpack_from("<II", data, right_to_render[0][1])
                    if plugin == PDS_PLUGIN:
                        ps2_pipe = pipe
            if geometry < len(geometries):
                yield (geometry,) + geometries[geometry] + (pc_pipe, ps2_pipe)


def image(folder, names):  # the PC folder's names are lower case, the disc's upper case
    for name in names:
        for sub in ("models", "MODELS"):
            for candidate in (name, name.upper()):
                path = os.path.join(folder, sub, candidate)
                if os.path.exists(path):
                    return path
    sys.exit(f"{folder}: no models/{names[0]}")


def models(pc, ps2):
    found = {}
    for img in ("gta3.img", "gta_int.img"):
        ps2_pipes = {}
        for name, data in img_entries(image(ps2, [img])):
            ps2_pipes[name] = {a[0]: a[4] for a in atomics(data)}
        for name, data in img_entries(image(pc, [img])):
            for geometry, flags, night, pc_pipe, _ in atomics(data):
                if not flags & GEOMETRY_PRELIT or flags & GEOMETRY_NATIVE or night or pc_pipe is not None:
                    continue
                ps2_pipe = ps2_pipes.get(name, {}).get(geometry)
                if ps2_pipe in PS2_BUILDING_PIPES:
                    found.setdefault(name, (img, flags, ps2_pipe))
    return found


def header(found):
    lines = [
        "// Written by tools/prelit-models.py (#5993): don't edit, run the tool again.",
        "//",
        "// PC 1.0's world models with an atomic that has prelight but no night colours and no",
        "// pipeline plugin, which the PS2 draws with a building pipeline (its DFFs' right-to-render",
        "// plugin), in name order. CCustomBuildingRenderer::SetupPrelitOnlyAtomic gives such an",
        "// atomic of these models the building pipeline's id. Real name unknown: new",
        "#pragma once",
        "",
        "static const char *const PrelitOnlyModels[] = {",
    ]
    lines += [f'    "{name}",' for name in sorted(found)]
    lines += ["};", ""]
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--pc", required=True, help="a PC 1.0 game folder")
    parser.add_argument("--ps2", required=True, help="the PS2 disc's top folder (PAL SLES-52541 v1.03)")
    parser.add_argument("--check", action="store_true", help="fail if the committed header isn't up to date")
    parser.add_argument("--list", action="store_true", help="print the models with what each image has")
    args = parser.parse_args()
    found = models(args.pc, args.ps2)
    if args.list:
        for name in sorted(found):
            img, flags, ps2_pipe = found[name]
            print(f"{name}\t{img}\tflags {flags:#x}\tPS2 pipeline {ps2_pipe:#x}")
    text = header(found)
    if args.check:
        current = open(HEADER, encoding="utf-8").read() if os.path.exists(HEADER) else ""
        if current != text:
            sys.stdout.writelines(difflib.unified_diff(current.splitlines(True), text.splitlines(True), HEADER, "new"))
            sys.exit(f"{HEADER} isn't what tools/prelit-models.py writes")
        print(f"{HEADER}: up to date ({len(found)} models)")
        return
    with open(HEADER, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print(f"{HEADER}: {len(found)} models")


if __name__ == "__main__":
    main()
