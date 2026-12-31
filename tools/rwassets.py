#!/usr/bin/env python3
"""RenderWare texture dictionaries (.txd) and models (.dff) of the game's archives: read, and the few edits the data
fixes need (sa_data_files' map fixes pack, #5731).

usage: rwassets.py dump FILE                       a TXD's textures or a DFF's materials as text
       rwassets.py txd-add DEST SRC NAME... -o OUT DEST with SRC's textures of those names added (copied whole)
       rwassets.py txd-new LIKE -o OUT              an empty dictionary, with LIKE's device and versions
       rwassets.py dff-retexture DFF OLD NEW -o OUT DFF with each material texture named OLD named NEW
       rwassets.py apply PLAN GAME OUT              every edit of a plan (missing-textures.py --plan) into OUT

`dump` is sa_data_files' git diff driver for *.txd and *.dff (`git config diff.rwassets.textconv "python3
<sa_modern>/tools/rwassets.py dump"`): a texture's name, format, size, mip levels and the sha1 of its data, a model's
materials' texture names. The edits keep everything else as it is: a texture is copied as its Texture Native chunk
(PC's D3D raster, as the game reads it), and the dictionary's count and chunk sizes follow; a renamed texture's String
chunk is padded to 4 bytes as RenderWare writes it, and every chunk around it takes the new size. The output is padded
with zeros to whole 2048-byte sectors, as an archive's entry is.

RenderWare's chunk: a type, a size and a library version (12 bytes), then the body. The ones read here (the RW SDK's
rwID_*): 0x01 struct, 0x02 string, 0x03 extension, 0x06 texture, 0x07 material, 0x08 material list, 0x0E frame list,
0x0F geometry, 0x10 clump, 0x14 atomic, 0x15 texture native, 0x16 texture dictionary, 0x1A geometry list.
"""
import hashlib
import json
import os
import struct
import sys

SECTOR = 2048
CONTAINERS = {0x03, 0x06, 0x07, 0x08, 0x0E, 0x0F, 0x10, 0x14, 0x16, 0x1A}  # chunks whose body is chunks
# the raster formats' names (rwRASTERFORMAT*, the format's bits 8-11) and D3D's compressed formats
FORMATS = {0x100: "1555", 0x200: "565", 0x300: "4444", 0x400: "LUM8", 0x500: "8888", 0x600: "888", 0xA00: "555"}


class RwError(Exception):
    pass


def header(data, at):
    if at + 12 > len(data):
        raise RwError(f"a chunk header past the end at {at}")
    return struct.unpack_from("<III", data, at)


def children(data, start, end):
    """[(type, header offset, body offset, end offset)] of the chunks between start and end"""
    out = []
    while start + 12 <= end:
        kind, size, _ = header(data, start)
        if kind == 0 and size == 0:
            break  # the sector's zero padding
        body = start + 12
        if body + size > end:
            raise RwError(f"chunk 0x{kind:x} at {start} runs past its parent")
        out.append((kind, start, body, body + size))
        start = body + size
    return out


def top(data):
    chunks = children(data, 0, len(data))
    if not chunks:
        raise RwError("no chunk")
    return chunks[0]


def padded(data):
    return data + b"\0" * (-len(data) % SECTOR)


# --- texture dictionaries ---------------------------------------------------------------------------------------

def txd_natives(data):
    """[(name, native chunk bytes)] of a TXD, in order, and the dictionary's chunks"""
    kind, at, body, end = top(data)
    if kind != 0x16:
        raise RwError("not a texture dictionary")
    out = []
    for k, h, b, e in children(data, body, end):
        if k == 0x15:
            struct_ = children(data, b, e)[0]
            out.append((data[struct_[2] + 8:struct_[2] + 40].split(b"\0")[0].decode("latin-1"), data[h:e]))
    return out


def native_info(chunk):
    """a Texture Native's name, mask, format, size and levels, for dump"""
    k, h, b, e = children(chunk, 12, len(chunk))[0]
    s = chunk[b:e]
    platform, = struct.unpack_from("<I", s, 0)
    name = s[8:40].split(b"\0")[0].decode("latin-1")
    mask = s[40:72].split(b"\0")[0].decode("latin-1")
    raster, d3d = struct.unpack_from("<II", s, 72)
    width, height, depth, levels = struct.unpack_from("<HHBB", s, 80)
    fourcc = struct.pack("<I", d3d)
    fmt = fourcc.decode("latin-1") if fourcc[:3] == b"DXT" else FORMATS.get(raster & 0xF00, "0x%x" % raster)
    return dict(name=name, mask=mask, platform=platform, format=fmt, width=width, height=height, depth=depth,
                levels=levels, sha1=hashlib.sha1(s[72:]).hexdigest()[:12], bytes=len(chunk))


def txd_add(dest, sources):
    """dest (a TXD's bytes) with the native chunks in sources added, before its extension: the new bytes"""
    kind, at, body, end = top(dest)
    if kind != 0x16:
        raise RwError("not a texture dictionary")
    chunks = children(dest, body, end)
    if not chunks or chunks[0][0] != 0x01:
        raise RwError("a dictionary without its struct")
    have = {n.lower() for n, _ in txd_natives(dest)}
    added = b""
    for chunk in sources:
        name = native_info(chunk)["name"]
        if name.lower() in have:
            raise RwError(f"the dictionary already has {name}")
        have.add(name.lower())
        added += chunk
    s = chunks[0]
    count, device = struct.unpack_from("<HH", dest, s[2])
    ext = next((c for c in chunks if c[0] == 0x03), None)
    insert = ext[1] if ext else end
    out = bytearray(dest[:insert] + added + dest[insert:end])
    struct.pack_into("<HH", out, s[2], count + len(sources), device)
    struct.pack_into("<I", out, at + 4, end - body + len(added))
    return padded(bytes(out))


def txd_new(like):
    """an empty dictionary with like's device and library versions"""
    kind, at, body, end = top(like)
    chunks = children(like, body, end)
    s = chunks[0]
    _, device = struct.unpack_from("<HH", like, s[2])
    version = header(like, at)[2]
    inner = struct.pack("<III", 0x01, 4, header(like, s[1])[2]) + struct.pack("<HH", 0, device)
    ext = next((c for c in chunks if c[0] == 0x03), None)
    inner += struct.pack("<III", 0x03, 0, header(like, ext[1])[2] if ext else version)
    return padded(struct.pack("<III", 0x16, len(inner), version) + inner)


# --- models -----------------------------------------------------------------------------------------------------

def walk(data, start, end, path, visit):
    for kind, h, b, e in children(data, start, end):
        visit(kind, h, b, e, path)
        if kind in CONTAINERS:
            walk(data, b, e, path + [h], visit)


def dff_materials(data):
    """[(geometry index, material index, texture name)] of a DFF (a material without a texture has none)"""
    out = []
    counters = {"geometry": -1, "material": -1}

    def visit(kind, h, b, e, path):
        parents = [header(data, p)[0] for p in path]
        if kind == 0x0F:
            counters["geometry"] += 1
            counters["material"] = -1
        elif kind == 0x07 and parents and parents[-1] == 0x08:
            counters["material"] += 1
        elif kind == 0x02 and len(parents) >= 2 and parents[-1] == 0x06 and parents[-2] == 0x07:
            strings = [c for c in children(data, header_end(data, path[-1]), chunk_end(data, path[-1])) if c[0] == 0x02]
            if strings and strings[0][1] == h:  # the texture's name, not its mask
                out.append((counters["geometry"], counters["material"], data[b:e].split(b"\0")[0].decode("latin-1")))

    kind, at, body, end = top(data)
    if kind != 0x10:
        raise RwError("not a clump")
    walk(data, body, end, [at], visit)
    return out


def header_end(data, at):
    return at + 12


def chunk_end(data, at):
    return at + 12 + header(data, at)[1]


def dff_retexture(data, old, new):
    """data with each material texture name `old` (any case) named `new`: the new bytes and how many were renamed"""
    edits = []  # (string chunk's offset, its ancestors' offsets)

    def visit(kind, h, b, e, path):
        parents = [header(data, p)[0] for p in path]
        if kind == 0x02 and len(parents) >= 2 and parents[-1] == 0x06 and parents[-2] == 0x07:
            strings = [c for c in children(data, path[-1] + 12, chunk_end(data, path[-1])) if c[0] == 0x02]
            if strings[0][1] == h and data[b:e].split(b"\0")[0].decode("latin-1").lower() == old.lower():
                edits.append((h, list(path)))

    kind, at, body, end = top(data)
    if kind != 0x10:
        raise RwError("not a clump")
    clump_end = end
    walk(data, body, end, [at], visit)
    out = bytearray(data[:clump_end])
    name = new.encode("latin-1") + b"\0"
    name += b"\0" * (-len(name) % 4)
    for h, path in reversed(edits):  # last first, so the earlier offsets stay right
        kind, size, version = header(out, h)
        delta = len(name) - size
        out[h:h + 12 + size] = struct.pack("<III", 0x02, len(name), version) + name
        for p in path:
            struct.pack_into("<I", out, p + 4, header(out, p)[1] + delta)
    return padded(bytes(out)), len(edits)


# --- dump and apply ---------------------------------------------------------------------------------------------

def dump(data):
    kind = top(data)[0]
    lines = []
    if kind == 0x16:
        lines.append("# texture dictionary (tools/rwassets.py): name, mask, format, size, levels, sha1 of the data")
        for _, chunk in txd_natives(data):
            i = native_info(chunk)
            lines.append(f"{i['name']}, {i['mask'] or '-'}, {i['format']}, {i['width']}x{i['height']}, "
                         f"{i['levels']} levels, {i['sha1']}")
    elif kind == 0x10:
        lines.append("# model (tools/rwassets.py): geometry, material, texture")
        for g, m, t in dff_materials(data):
            lines.append(f"{g}, {m}, {t}")
    else:
        raise RwError(f"neither a texture dictionary nor a clump (chunk 0x{kind:x})")
    lines.append(f"size {len(data)}, sha1 {hashlib.sha1(data).hexdigest()[:12]}")
    return "\n".join(lines) + "\n"


def apply(plan, game, out):
    """the plan's edits (tools/missing-textures.py --plan: JSON, {"plan": [{archive, entry, edits}], "txdp": {child:
    parent}}) on the game's archives' and loose files, each result into out/<archive>/<entry>, and the txdp lines into
    out/sa_modern_txdp.ide"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import importlib.util
    spec = importlib.util.spec_from_file_location("missing_textures",
                                                  os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                               "missing-textures.py"))
    mt = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mt)
    finder = mt.Finder(game)
    for item in plan["plan"]:
        archive, entry = item["archive"], item["entry"]
        data = finder.read(archive, entry) if not item.get("new") else txd_new(finder.read(*item["like"]))
        for edit in item["edits"]:
            if edit["op"] == "copy":
                src = finder.read(*edit["from"])
                found = {n.lower(): c for n, c in txd_natives(src)}
                data = txd_add(data, [found[n.lower()] for n in edit["textures"]])
            elif edit["op"] == "retexture":
                data, n = dff_retexture(data, edit["old"], edit["new"])
                if n == 0:
                    raise RwError(f"{entry}: no material texture {edit['old']}")
        path = os.path.join(out, archive, entry)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
        print(f"{archive}/{entry}: {len(data)} bytes")
    if plan.get("txdp"):
        # the dictionaries given a parent: an .ide of their txdp lines, which the pack's loader line names
        path = os.path.join(out, "sa_modern_txdp.ide")
        with open(path, "w", newline="") as f:
            f.write("# sa_modern's map fixes (sa_data_files): texture dictionaries given a parent that has the textures\r\n"
                    "# their models name and their own lacks (sa_modern#5731; tools/missing-textures.py --plan)\r\n"
                    "txdp\r\n" + "".join(f"{c}, {p}\r\n" for c, p in sorted(plan["txdp"].items())) + "end\r\n")
        print(f"sa_modern_txdp.ide: {len(plan['txdp'])} txdp lines")


def main(argv):
    args = argv[1:]
    out = None
    if "-o" in args:
        i = args.index("-o")
        out = args[i + 1]
        args = args[:i] + args[i + 2:]
    if len(args) == 2 and args[0] == "dump":
        sys.stdout.write(dump(open(args[1], "rb").read()))
    elif len(args) >= 4 and args[0] == "txd-add" and out:
        src = {n.lower(): c for n, c in txd_natives(open(args[2], "rb").read())}
        missing = [n for n in args[3:] if n.lower() not in src]
        if missing:
            raise RwError(f"{args[2]} hasn't {', '.join(missing)}")
        open(out, "wb").write(txd_add(open(args[1], "rb").read(), [src[n.lower()] for n in args[3:]]))
    elif len(args) == 2 and args[0] == "txd-new" and out:
        open(out, "wb").write(txd_new(open(args[1], "rb").read()))
    elif len(args) == 4 and args[0] == "dff-retexture" and out:
        data, n = dff_retexture(open(args[1], "rb").read(), args[2], args[3])
        if n == 0:
            raise RwError(f"no material texture {args[2]}")
        open(out, "wb").write(data)
    elif len(args) == 4 and args[0] == "apply":
        apply(json.load(open(args[1])), args[2], args[3])
    else:
        sys.exit(__doc__.split("\n\n")[0] + "\n\n" + __doc__.split("\n\n")[1])
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except RwError as e:
        sys.exit(f"rwassets.py: {e}")
