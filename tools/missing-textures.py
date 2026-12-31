#!/usr/bin/env python3
"""List the models in a game folder whose materials name a texture the game won't find (#5711, #5712's stand-ins).

The game looks a model's material textures up when it loads the model, in its TXD (the .ide's) and then that TXD's
parents (the .ide's `txdp` lines; CTxdStore::TxdStoreFindCB). A vehicle and its upgrades look in
models\\generic\\vehicle.txd first, then in their own TXD only (CVehicleModelInfo::FindTextureCB). A texture found in
neither is drawn untextured, as PC draws it. This reads every model the .ide files of default.dat and gta.dat name,
from the IMGs, and every texture name in the TXDs, and prints the misses as a Markdown table.

    python3 tools/missing-textures.py <game folder>
    python3 tools/missing-textures.py --plan PLAN.json <game folder>

--plan writes the fixes of #5731 that the data can carry, for tools/rwassets.py apply (sa_data_files' map fixes pack):
- a name some other TXD has: that texture copied into the model's TXD (a vehicle's own, a cutscene model's own), from
  the copy most TXDs have (the commonest data), or for a LOD's TXD (lod*) and a cutscene vehicle's (whose names are
  vehicle.txd's, which it doesn't look in) the smallest copy (vehicle.txd's are uncompressed: the other cutscene
  vehicles' are DXT); a model whose TXD no archive has (the .ide's placeholder CHANGEME) gets a new dictionary of that
  name;
- or, where it's right, a `txdp` parent instead: the model's TXD has none, one TXD in the same archive has all of its
  missing names (and isn't one of its children), and that TXD is at most twice what the copies would add, so the link
  loads little more than the copies would. Not for vehicles, whose models look in vehicle.txd and their own TXD only;
- a name the model's own TXD has nearly (a typo: `nitwin01_LA_m` for `nitwin01_LA`, `dockwall3` for `dockwall1`): the
  model's material renamed to it, in its DFF;
- a name no TXD has: left as it is (PC draws it untextured). Also left: the hand objects (SHANDL, SHANDR, FHANDL,
  FHANDR), which take their ped's texture at run time (CHandObject).

cutscene.img's objects aren't in the .ide files: they load as special models (CStreaming::RequestSpecialModel) with
the TXD of their own name if there is one, else generic, which is how they're checked here. player.img's clothes are
skipped: CClothesBuilder builds their textures at run time.

Names are compared as RenderWare compares them (RwTexDictionaryFindNamedTexture: ignoring case). Not counted: the
textures the game makes or swaps itself at run time (the clothes' TXDs, a vehicle's remaps and plates: `remap*`,
`#*`, `@*`, `carplate`, `platecharset`), and the material effects' environment maps (their names aren't in the
materials' texture chunks).

A data tool: the build doesn't run it (tools/README.md).
"""
import argparse
import collections
import hashlib
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rwassets  # noqa: E402

RUNTIME_TEXTURES = {"carplate", "carpback", "platecharset"}
HAND_OBJECTS = {"shandl", "shandr", "fhandl", "fhandr"}  # CHandObject: the ped's texture, at run time


def find_ci(root, rel):
    """A path under root, matched without regard to case (the game's data is Windows')"""
    cur = root
    for part in rel.replace("\\", "/").split("/"):
        if not part:
            continue
        try:
            match = [e for e in os.listdir(cur) if e.lower() == part.lower()]
        except OSError:
            return None
        if not match:
            return None
        cur = os.path.join(cur, match[0])
    return cur


class Img:
    def __init__(self, path):
        self.path = path
        self.name = os.path.basename(path)
        self.entries = {}
        with open(path, "rb") as f:
            if f.read(4) != b"VER2":
                return
            count = struct.unpack("<I", f.read(4))[0]
            for _ in range(count):
                posn, size, real = struct.unpack("<IHH", f.read(8))
                name = f.read(24).split(b"\0")[0].decode("latin-1").lower()
                self.entries[name] = (posn, real or size)

    def read(self, name):
        posn, size = self.entries[name]
        with open(self.path, "rb") as f:
            f.seek(posn * 2048)
            return f.read(size * 2048)


def chunks(data, start, end):
    while start + 12 <= end:
        kind, size, _ = struct.unpack_from("<III", data, start)
        body = start + 12
        if size > end - body:
            return
        yield kind, body, body + size
        start = body + size


def dff_textures(data):
    """Every texture name in a DFF's materials (Texture chunks, 0x06: a struct, then the name and mask strings)"""
    names = []

    def walk(start, end):
        for kind, body, stop in chunks(data, start, end):
            if kind == 0x06:
                strings = [(b, s) for k, b, s in chunks(data, body, stop) if k == 0x02]
                if strings:
                    b, s = strings[0]
                    names.append(data[b:s].split(b"\0")[0].decode("latin-1"))
            elif kind in (0x10, 0x1A, 0x0F, 0x08, 0x07, 0x2B, 0x14):
                walk(body, stop)

    walk(0, len(data))
    return names


def txd_textures(data):
    """Every texture name in a TXD (Texture Native chunks, 0x15: a struct with the platform, flags, then a 32-byte name)"""
    names = set()

    def walk(start, end):
        for kind, body, stop in chunks(data, start, end):
            if kind == 0x16:
                walk(body, stop)
            elif kind == 0x15:
                for k, b, s in chunks(data, body, stop):
                    if k == 0x01:
                        names.add(data[b + 8:b + 40].split(b"\0")[0].decode("latin-1").lower())
                        break

    walk(0, len(data))
    return names


def read_ides(game):
    """Each model's (name, txd, kind) by id, and the txdp parents, from default.dat's and gta.dat's .ide files"""
    models, parents = {}, {}
    ides = []
    for dat in ("data/default.dat", "data/gta.dat"):
        path = find_ci(game, dat)
        for line in open(path, encoding="latin-1"):
            line = line.split("#")[0].strip()
            if line.upper().startswith("IDE "):
                ides.append(line[4:].strip())
    sections = {"objs", "tobj", "anim", "peds", "cars", "weap", "hier", "txdp", "path", "2dfx", "end"}
    for ide in ides:
        path = find_ci(game, ide)
        if not path:
            continue
        section = None
        for line in open(path, encoding="latin-1"):
            line = line.split("#")[0].strip()
            if not line:
                continue
            if line.lower() in sections:
                section = line.lower()
                continue
            fields = [x.strip() for x in line.split(",")]
            if section in ("objs", "tobj", "anim", "peds", "cars", "weap", "hier") and len(fields) >= 3:
                try:
                    models[int(fields[0])] = (fields[1].lower(), fields[2].lower(), section, os.path.basename(path))
                except ValueError:
                    pass
            elif section == "txdp" and len(fields) >= 2:
                parents[fields[0].lower()] = fields[1].lower()
    return models, parents


class Finder:
    """an archive's entry (gta3.img, gta_int.img, cutscene.img) or a loose models/generic/ file of a game folder"""

    def __init__(self, game):
        self.game = game
        self.imgs = {n: Img(p) for n, p in ((n, find_ci(game, "models/" + n))
                                            for n in ("gta3.img", "gta_int.img", "cutscene.img")) if p}

    def read(self, archive, entry):
        if archive == "generic":
            return open(find_ci(self.game, "models/generic/" + entry), "rb").read()
        return self.imgs[archive].read(entry.lower())


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("game")
    ap.add_argument("--plan", metavar="PLAN", help="write #5731's fixes for tools/rwassets.py apply")
    args = ap.parse_args()

    imgs = [Img(p) for p in (find_ci(args.game, "models/" + n) for n in ("gta3.img", "gta_int.img", "cutscene.img",
                                                                          "player.img")) if p]
    txd_cache = {}

    def txd_names(txd):
        if txd not in txd_cache:
            names = None
            for img in imgs:
                if txd + ".txd" in img.entries:
                    names = txd_textures(img.read(txd + ".txd"))
                    break
            if names is None:
                path = find_ci(args.game, "models/generic/" + txd + ".txd")
                names = txd_textures(open(path, "rb").read()) if path else None
            txd_cache[txd] = names
        return txd_cache[txd]

    def chain(txd):
        seen = []
        while txd and txd not in seen:
            seen.append(txd)
            txd = parents.get(txd)
        return seen

    models, parents = read_ides(args.game)
    vehicle_txd = txd_names("vehicle") or set()
    rows, checked, no_dff, no_txd, facts = [], 0, 0, set(), []
    dffs = {name: img for img in imgs for name in img.entries if name.endswith(".dff")}
    known = {m[0] for m in models.values()}
    cutscene = [img for img in imgs if img.name.lower() == "cutscene.img"]
    special = []
    for img in cutscene:
        for entry in sorted(img.entries):
            if entry.endswith(".dff") and entry[:-4] not in known:
                own = entry[:-4]
                txd = own if any(own + ".txd" in i.entries for i in imgs) or own in parents else "generic"
                special.append((own, txd, "special", "(special model)"))
    for key in sorted(models) + list(range(-len(special), 0)):
        name, txd, section, ide = models[key] if key >= 0 else special[-key - 1]
        img = dffs.get(name + ".dff")
        if img is not None and img.name.lower() == "player.img":
            continue
        if img is None:
            no_dff += 1
            continue
        checked += 1
        try:
            wanted = dff_textures(img.read(name + ".dff"))
        except (struct.error, KeyError):
            continue
        # the vehicles, and the upgrades of veh_mods.ide (CFileLoader::LoadAtomicFile's GetIsUpgrade)
        vehicle = section == "cars" or txd == "vehicle" or ide.lower() == "veh_mods.ide"
        have = set()
        if vehicle:
            have |= vehicle_txd
            names = txd_names(txd)
            if names is None:
                no_txd.add(txd)
            have |= names or set()
        else:
            for t in chain(txd):
                names = txd_names(t)
                if names is None:
                    no_txd.add(t)
                have |= names or set()
        missing = []
        for tex in wanted:
            low = tex.lower()
            if not low or low in have or low in RUNTIME_TEXTURES or low[:1] in "#@" or low.startswith("remap"):
                continue
            if low not in [m.lower() for m in missing]:
                missing.append(tex)
        if missing:
            rows.append((name, img.name, txd, parents.get(txd, ""), ide, missing))
            facts.append(dict(model=name, img=img.name, txd=txd, vehicle=vehicle, special=section == "special",
                              missing=missing))

    # where a missing name is, if anywhere: every TXD's names, once
    every = {}
    for img in imgs:
        for entry in img.entries:
            if entry.endswith(".txd"):
                for tex in txd_names(entry[:-4]) or ():
                    every.setdefault(tex, []).append(entry[:-4])

    def cause(tex, txd):
        low = tex.lower()
        if low in every:
            homes = every[low]
            return "in %s%s" % (", ".join(homes[:3]), " and %d more" % (len(homes) - 3) if len(homes) > 3 else "")
        mine = txd_names(txd) or set()
        near = [t for t in mine if t.replace("_", "") == low.replace("_", "") or t.rstrip("0123456789") ==
                low.rstrip("0123456789") or (len(low) > 4 and (t.startswith(low) or low.startswith(t)))]
        if near:
            return "its TXD has " + ", ".join(sorted(near)[:3])
        return "in no TXD"

    if args.plan:
        return write_plan(args.plan, args.game, imgs, facts, parents, txd_names, every, cause, vehicle_txd)

    print("Models checked: %d (%d named in the .ide files aren't in the IMGs); with missing textures: %d; missing "
          "names: %d" % (checked, no_dff, len(rows), sum(len(r[5]) for r in rows)))
    if no_txd:
        print("\nTXDs named but not in the IMGs: " + ", ".join(sorted(no_txd)))
    print("\n| model | IMG | TXD (parent) | .ide | missing textures (where they are) |")
    print("|---|---|---|---|---|")
    for name, img, txd, parent, ide, missing in sorted(rows, key=lambda r: (r[1], r[4], r[0])):
        print("| %s | %s | %s%s | %s | %s |" % (name, img, txd, " (%s)" % parent if parent else "", ide,
                                               "; ".join("`%s` (%s)" % (t, cause(t, txd)) for t in missing)))



def write_plan(out, game, imgs, facts, parents, txd_names, every, cause, vehicle_txd):
    """#5731's fixes (the module's docstring) as JSON for rwassets.py apply; prints what it chose, by kind"""
    archive_of = {}
    for img in imgs:
        for entry in img.entries:
            if entry.endswith(".txd") and img.name.lower() != "player.img":
                archive_of.setdefault(entry[:-4], img.name.lower())
    finder = Finder(game)
    natives = {}

    def native(txd, name):
        """(archive, the native chunk) of a TXD's texture"""
        if txd not in natives:
            archive = "generic" if txd == "vehicle" else archive_of[txd]
            data = finder.read(archive, txd + ".txd")
            natives[txd] = (archive, {n.lower(): c for n, c in rwassets.txd_natives(data)})
        archive, found = natives[txd]
        return archive, found[name.lower()]

    def source(dest, name, vehicle_names):
        """the TXD to copy a texture from"""
        homes = every.get(name.lower(), [])
        if not homes:
            return "vehicle"
        sizes = {t: len(native(t, name)[1]) for t in homes}
        if dest.startswith("lod") or vehicle_names:
            return min(homes, key=lambda t: (sizes[t], t))
        groups = collections.defaultdict(list)
        for t in homes:
            groups[hashlib.sha1(native(t, name)[1][12:]).hexdigest()].append(t)
        best = max(groups.values(), key=lambda g: (len(g), -min(sizes[t] for t in g)))
        same = [t for t in best if archive_of.get(t) == archive_of.get(dest)]
        return sorted(same or best)[0]

    copies = collections.defaultdict(dict)  # dest TXD: {texture: source TXD}
    renames = collections.defaultdict(list)  # (archive, model): [(old, new)]
    left = []
    for f in facts:
        if f["model"] in HAND_OBJECTS:
            left.append((f["model"], f["missing"], "a hand object: its ped's texture at run time"))
            continue
        for name in f["missing"]:
            why = cause(name, f["txd"])
            if why.startswith("in ") and why != "in no TXD":
                copies[f["txd"]][name] = None
            elif why.startswith("its TXD has "):
                renames[(f["img"].lower(), f["model"])].append((name, sorted(why[12:].split(", "))[0]))
            else:
                left.append((f["model"], [name], "in no TXD"))
    # each TXD's missing names: a txdp parent where it's right, else the copies
    parents_new, plan = {}, []
    is_vehicle = {f["txd"] for f in facts if f["vehicle"]}
    for dest in sorted(copies):
        names = sorted(copies[dest])
        cutscene_vehicle = dest not in is_vehicle and all(n.lower() in vehicle_txd for n in names) and \
            any(f["special"] and f["txd"] == dest for f in facts)
        picks = {n: source(dest, n, cutscene_vehicle) for n in names}
        cost = sum(len(native(picks[n], n)[1]) for n in names)
        candidates = None
        for n in names:
            homes = set(every[n.lower()])
            candidates = homes if candidates is None else candidates & homes
        candidates = sorted(c for c in (candidates or ()) if c != dest and archive_of.get(c) == archive_of.get(dest)
                            and dest not in _chain(c, parents))
        size = {c: finder.imgs[archive_of[c]].entries[c + ".txd"][1] * 2048 for c in candidates}
        fits = [c for c in candidates if size[c] <= 2 * cost]
        if dest not in is_vehicle and dest not in parents and archive_of.get(dest) and fits and not cutscene_vehicle:
            parents_new[dest] = min(fits, key=lambda c: (size[c], c))
            continue
        groups = collections.defaultdict(list)
        for n in names:
            groups[picks[n]].append(n)
        edits = [dict(op="copy", **{"from": [native(src, ns[0])[0], src + ".txd"]}, textures=ns)
                 for src, ns in sorted(groups.items())]
        if archive_of.get(dest):
            plan.append(dict(archive=archive_of[dest], entry=dest + ".txd", edits=edits))
        else:  # the .ide's placeholder TXD (CHANGEME), which no archive has: a new dictionary in gta3.img
            like = sorted(groups)[0]
            plan.append(dict(archive="gta3.img", entry=dest + ".txd", new=True,
                             like=[native(like, groups[like][0])[0], like + ".txd"], edits=edits))
    for (archive, model), pairs in sorted(renames.items()):
        plan.append(dict(archive=archive, entry=model + ".dff",
                         edits=[dict(op="retexture", old=o, new=n) for o, n in pairs]))
    with open(out, "w") as f:
        json.dump(dict(plan=plan, txdp=parents_new, left=left), f, indent=1)
    copied = sum(len(e["textures"]) for p in plan for e in p["edits"] if e["op"] == "copy")
    print(f"copies: {copied} textures into {sum(1 for p in plan if p['entry'].endswith('.txd'))} TXDs; txdp: "
          f"{len(parents_new)} ({sum(len(copies[d]) for d in parents_new)} names); renamed in DFFs: "
          f"{sum(len(p) for p in renames.values())}; left: {sum(len(n) for _, n, _ in left)}")
    for dest, parent in sorted(parents_new.items()):
        print(f"txdp {dest}, {parent}: {', '.join(sorted(copies[dest]))}")
    return 0


def _chain(txd, parents):
    seen = []
    while txd and txd not in seen:
        seen.append(txd)
        txd = parents.get(txd)
    return seen


if __name__ == "__main__":
    sys.exit(main())
