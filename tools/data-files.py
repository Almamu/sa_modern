#!/usr/bin/env python3
"""Checks and stages the game's data files (text data files and archive entries) and texts that have fixes or new texts,
for the releases.

usage: data-files.py --check
       data-files.py --stage DIR
       data-files.py --diff [PATH ...]
       data-files.py --fixes

The files are Almamu/sa_data_files (submodule datafiles/sources). Its base, tagged pc-1.0 and named by
datafiles/base-commit, is every text file of PC 1.0's install (data/**/*.dat, *.ide, *.ipl, handling.cfg, the zones,
the decision makers, models/effects.fxp, stream.ini...), byte for byte. The commits on top of it are one fix each.
Since #5955 its tree has only the files a fix or a feature changes, each one whole. Every other file is the player's
own game's, which the game reads as it is, and the history keeps the base.

The game's texts (text/american.gxt, french, german, italian and spanish) are there as sources, text/<language>/<TABLE>.txt,
which tools/gxt.py compiles. Their bases are the commits datafiles/text-base-commit names (tag pc-1.0-text: american
and spanish, after the first fixes; tag pc-1.0-text-eu: french, german and italian, from the European release). The
tree has only the tables with fixes or new texts, whole. Each language's .gxt is built whole from those and from the
other tables at its base. Run `git submodule update --init datafiles/sources` first.

The fixed data files are gtasamf resource packs (sa_modern#6226), ready to drag and drop: resourcepacks/<pack>/ with its
pack.ini and each file at its path in the game's folder (resourcepacks/sa_modern fixes/data/timecyc.dat), an archive's
entry under a folder named like its archive (resourcepacks/sa_modern map fixes/models/gta3.img/countn2_stream1.ipl).
A pack's file's base is the base's file at its game path. An archive's entry's base is the player's own archive: its
"base: " commit adds PC 1.0's entry, whose sha256 has to be archives.sha256's (every entry of gta3.img, gta_int.img
and cutscene.img), and the next commit changes it. sa_modern's own new files (data/prelit_buildings.dat) stay outside
the packs, at their game paths.

A fix to a file (or a table) that isn't in the tree is "base, then fix": a commit whose subject starts with "base: "
adds the base's file as it is, and the next commit makes the fix (sa_data_files rebase-merges those pull requests).

The ps2 set (#5949): ps2/ holds the files of the player's own PS2 disc (PAL SLES-52541 v1.03) that the PS2 asset set
needed fixed, each whole, at its path on the disc (ps2/DATA/MAPS/INTERIOR/GEN_INTB.IPL); the game takes such a file
before the disc's. Their base is the disc itself, which isn't in the repository: ps2/originals.sha256 lists the sha256
of every text file of the disc's DATA folder. Each one is "base, then fix" too: its "base: " commit adds the disc's
file, whose sha256 has to be the listed one.

- --check:
  - The base still is PC 1.0's files. At datafiles/base-commit, the sha256 of every file its originals.sha256 lists has
    to be the one listed there, and every file of the base but the repository's own (README.md, .gitattributes,
    originals.sha256) has to be listed. The tag pc-1.0, when there, has to be that commit, and the checked-out commit
    has to have it in its history.
  - The texts. At each of datafiles/text-base-commit's bases (its tag, when there, has to be it; the checked-out commit
    has to have it in its history), the languages it added, compiled by tools/gxt.py, have to give the sha256s of that
    commit's text/originals.sha256 (PC 1.0's .gxt files). The checked-out commit's texts have to compile.
  - The tree has only changes. Each of the checked-out commit's files that is in the base has to differ from the
    base's file, and each text table from its language's base's. A file the base hasn't is a new one.
  - Each "base: " commit only adds files (or tables) as they are in their base. A ps2/ file's base is the file its
    "base: " commit added, which has to have ps2/originals.sha256's sha256 (the disc's); each ps2/ file in the tree
    has to have one, and differ from it. An archive's entry likewise, with archives.sha256's sha256 (PC 1.0's).
  Cheap: git's objects only, no game file, no checkout of the base.
- --stage DIR: copies the checked-out commit's files (the fixed ones, the only ones in its tree), each at its own path
  under DIR: the packs as they are (DIR/resourcepacks/<pack>/..., with their pack.ini: unpacked into the game's folder,
  that's gtasamf's resourcepacks folder), the others as they are in the game's folder (DIR/data/prelit_buildings.dat). It also copies the release's readme,
  .github/release/data-files.txt, as DIR/data/README-data-files.txt. The texts' sources aren't copied: each language
  with a base is compiled whole into DIR/text/<language>.gxt. Prints what it copied and the commit.
- --diff [PATH ...]: each of the checked-out commit's files (or the PATHs given) against the base's (git diff), a text
  table against its language's base's, a binary IPL as its records (tools/binipl.py), a TXD's textures and a DFF's
  materials (tools/rwassets.py); a new file is shown whole.
- --fixes: the fixes, the commits after the base in the checked-out history, oldest first ("<sha> <subject>"). These
  aren't fixes: the texts' bases, the "base: " commits and the commits that change no shipped file (they only remove
  files, move them unchanged, or change only the README, a manifest or a pack.ini).
"""
import argparse
import difflib
import hashlib
import io
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import binipl  # noqa: E402
import gxt  # noqa: E402
import rwassets  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCES = os.path.join(ROOT, "datafiles", "sources")
BASE_COMMIT = os.path.join(ROOT, "datafiles", "base-commit")
README = os.path.join(ROOT, ".github", "release", "data-files.txt")
TEXT_BASE_COMMIT = os.path.join(ROOT, "datafiles", "text-base-commit")
BASE_TAG = "pc-1.0"
TEXT = "text"  # the texts' sources, compiled rather than copied
TEXT_MANIFEST = f"{TEXT}/originals.sha256"
BASE_PREFIX = "base: "  # a "base, then fix" pull request's first commit
ARCHIVES_MANIFEST = "archives.sha256"  # the sha256 of every entry of PC 1.0's archives, as models/<archive>/<entry>
# the repository's own files, not the game's, and the texts' sources
OWN = {"README.md", ".gitattributes", "originals.sha256", ".gitmodules", ".github", TEXT, ARCHIVES_MANIFEST}
PACKS = "resourcepacks"  # the fixed data files as gtasamf resource packs: resourcepacks/<pack>/<path in the game>
PACK_OWN = {"pack.ini"}  # a pack's own files: shipped, but no game file
ARCHIVES = {"models/gta3.img", "models/gta_int.img", "models/cutscene.img"}  # whose entries archives.sha256 lists
PS2 = "ps2"  # the PS2 disc's files that the PS2 asset set needed fixed (#5949): their base is the disc
PS2_MANIFEST = f"{PS2}/originals.sha256"  # the sha256 of each of the disc's text files, as ps2/<its path>


def game_path(path):
    """path's path in the game's folder: a pack's file without resourcepacks/<pack>/ (data/timecyc.dat)"""
    if path.startswith(f"{PACKS}/"):
        parts = path.split("/", 2)
        return parts[2] if len(parts) == 3 else ""
    return path


def is_pack_own(path):
    return path.startswith(f"{PACKS}/") and "/" not in game_path(path) and game_path(path).lower() in PACK_OWN


def is_archive_entry(path):
    """whether path is an archive's entry (resourcepacks/<pack>/models/gta3.img/<entry>), whose base is in the player's
    archive, not in the base's tree"""
    return path.startswith(f"{PACKS}/") and os.path.dirname(game_path(path)).lower() in ARCHIVES


def git(*args, check=True):
    result = subprocess.run(["git", "-C", SOURCES, *args], capture_output=True, check=False)
    if check and result.returncode:
        sys.exit(f"git {' '.join(args)}: {result.stderr.decode(errors='replace').strip()}")
    return result


def pinned_commit(path):
    for line in open(path, encoding="utf-8"):
        line = line.strip()
        if line and not line.startswith("#"):
            return line
    sys.exit(f"no commit in {path}")


def base_commit():
    return pinned_commit(BASE_COMMIT)


def text_bases():
    """[(commit, tag, [language])] of datafiles/text-base-commit: each base of the texts, and the languages it added."""
    bases = []
    for line in open(TEXT_BASE_COMMIT, encoding="utf-8"):
        fields = line.split()
        if fields and not fields[0].startswith("#"):
            if len(fields) < 3 or any(language not in gxt.LANGUAGES for language in fields[2:]):
                sys.exit(f"{TEXT_BASE_COMMIT}: '{line.strip()}' isn't '<commit> <tag> <language>...'")
            bases.append((fields[0], fields[1], fields[2:]))
    if not bases:
        sys.exit(f"no commit in {TEXT_BASE_COMMIT}")
    return bases


def language_bases():
    """{language: its texts' base commit}."""
    return {language: commit for commit, _, languages in text_bases() for language in languages}


def check_pinned(commit, tag, what):
    """None, or what's wrong with the pinned commit: there, its tag's, and in the checked-out history."""
    if git("cat-file", "-e", f"{commit}^{{commit}}", check=False).returncode:
        return f"datafiles/sources has no commit {commit} ({what})"
    tagged = git("rev-parse", "-q", "--verify", f"refs/tags/{tag}^{{commit}}", check=False).stdout.decode().strip()
    if tagged and tagged != commit:
        return f"the tag {tag} is {tagged}, not {what}'s {commit}"
    if git("merge-base", "--is-ancestor", commit, "HEAD", check=False).returncode:
        return f"datafiles/sources' commit hasn't {what}'s {commit} in its history"
    return None


def extract(rev, path, out):
    """rev's path (a folder) extracted under out; False when rev hasn't it."""
    archive = git("archive", "--format=tar", rev, path, check=False)
    if archive.returncode:
        return False
    with tarfile.open(fileobj=io.BytesIO(archive.stdout)) as tar:
        if hasattr(tarfile, "data_filter"):  # Python 3.12+ (and the 3.8-3.11 security releases)
            tar.extractall(out, filter="data")
        else:
            tar.extractall(out)
    return True


def build_texts(rev, out, log=print, languages=gxt.LANGUAGES):
    """tools/gxt.py's build of rev's texts into out: [path of each .gxt]. Each language's sources are its base's
    tables with rev's on top (rev's tree has only the tables it changes), so the .gxt is whole."""
    bases = language_bases()
    with tempfile.TemporaryDirectory() as tmp:
        for language in languages:
            folder = f"{TEXT}/{language}"
            if language in bases:
                extract(bases[language], folder, tmp)
            extract(rev, folder, tmp)  # over the base's: the changed tables, whole
        try:
            return gxt.build(os.path.join(tmp, TEXT), out, log, languages)
        except gxt.GxtError as e:
            sys.exit(f"the texts at {rev[:9]}: {e}")


def check_texts():
    """[errors] of the texts' bases (each base's languages, built at its commit, against its text/originals.sha256) and
    of the checked-out commit's sources (they have to compile)."""
    errors = []
    covered = []
    for base, tag, languages in text_bases():
        error = check_pinned(base, tag, "datafiles/text-base-commit")
        if error:
            errors.append(error)
            continue
        listed = {}
        for line in git("show", f"{base}:{TEXT_MANIFEST}").stdout.decode().splitlines():
            if line.strip() and not line.startswith("#"):
                digest, path = line.split(None, 1)
                listed[path.strip().lstrip("*")] = digest
        wanted = {f"{language}.gxt" for language in languages}
        with tempfile.TemporaryDirectory() as out:
            built = {os.path.basename(path): path
                     for path in build_texts(base, out, log=lambda line: None, languages=languages)}
            for name in sorted(wanted - set(built)):
                errors.append(f"{TEXT}/{name}: no base sources at {tag} ({base[:9]})")
            for name in sorted(wanted - set(listed)):
                errors.append(f"{TEXT}/{name}: not in {tag}'s {TEXT_MANIFEST}")
            for name in sorted(wanted & set(built) & set(listed)):
                with open(built[name], "rb") as f:
                    digest = hashlib.sha256(f.read()).hexdigest()
                if digest != listed[name]:
                    errors.append(f"{TEXT}/{name}: {tag} doesn't compile to PC 1.0's (sha256 {digest})")
                else:
                    covered.append(name)
    with tempfile.TemporaryDirectory() as out:
        build_texts("HEAD", out, log=lambda line: None)  # exits on a source that doesn't compile
    if not errors:
        print(f"the texts' bases compile to PC 1.0's {', '.join(sorted(covered))}")
    return errors


def ls_tree(rev, *paths):
    """{path: blob sha} of rev's tree (under paths, when given)."""
    files = {}
    for line in git("ls-tree", "-r", "-z", rev, "--", *paths).stdout.split(b"\0"):
        if line:
            meta, path = line.split(b"\t", 1)
            files[path.decode()] = meta.split()[2].decode()
    return files


def tree_files(rev):
    """The game's files in rev's tree: {path: blob sha}."""
    return {path: blob for path, blob in ls_tree(rev).items()
            if path.split("/", 1)[0] not in OWN and path != PS2_MANIFEST and not is_pack_own(path)}


def pack_own_files(rev):
    """The packs' own files in rev's tree (their pack.ini): {path: blob sha}."""
    return {path: blob for path, blob in ls_tree(rev, PACKS).items() if is_pack_own(path)}


def text_tables(rev):
    """The texts' table sources in rev's tree: {path: blob sha}."""
    return {path: blob for path, blob in ls_tree(rev, TEXT).items()
            if path != TEXT_MANIFEST and path.endswith(".txt") and path.count("/") == 2}


def ps2_manifest(rev="HEAD"):
    """{ps2/<path>: sha256} of rev's ps2/originals.sha256: the disc's files."""
    result = git("show", f"{rev}:{PS2_MANIFEST}", check=False)
    listed = {}
    for line in result.stdout.decode().splitlines() if not result.returncode else []:
        if line.strip() and not line.startswith("#"):
            digest, path = line.split(None, 1)
            listed[path.strip().lstrip("*")] = digest
    return listed


def archives_manifest(rev="HEAD"):
    """{models/<archive>/<entry>, lower case: sha256} of rev's archives.sha256: PC 1.0's archive entries."""
    result = git("show", f"{rev}:{ARCHIVES_MANIFEST}", check=False)
    listed = {}
    for line in result.stdout.decode().splitlines() if not result.returncode else []:
        if line.strip() and not line.startswith("#"):
            digest, path = line.split(None, 1)
            listed[path.strip().lower()] = digest
    return listed


_added_bases = None


def added_bases():
    """{path: (the "base: " commit that added it, its blob sha)} of the files whose base isn't in the base's tree (the
    ps2/ set's, the archives' entries), from the history after the base."""
    global _added_bases
    if _added_bases is None:
        _added_bases = {}
        out = git("log", "--reverse", "--format=%H%x00%s", f"{base_commit()}..HEAD").stdout.decode()
        for line in out.splitlines():
            sha, subject = line.split("\0", 1)
            if not subject.startswith(BASE_PREFIX):
                continue
            status = git("diff-tree", "-r", "-z", "--no-commit-id", "--root", sha).stdout.split(b"\0")
            for meta, path in zip(status[0::2], status[1::2]):
                fields, path = meta.decode().split(), path.decode()
                if ((path.startswith(f"{PS2}/") and path != PS2_MANIFEST) or is_archive_entry(path)) and \
                        fields[4] == "A":
                    _added_bases.setdefault(path, (sha, fields[3]))
    return _added_bases


def base_of(path):
    """The commit a game file or a text table is based on (None for a language without a base, or a ps2/ file without
    its "base: " commit)."""
    if path.split("/", 1)[0] == TEXT:
        return language_bases().get(path.split("/")[1])
    if path.split("/", 1)[0] == PS2 or is_archive_entry(path):
        return added_bases().get(path, (None, None))[0]
    return base_commit()


def base_blob(path):
    """The blob sha of path at its base, or None (a file the base hasn't). A pack's file's base is the base's file at
    its path in the game (resourcepacks/<pack>/data/timecyc.dat's is data/timecyc.dat)."""
    base = base_of(path)
    if not base:
        return None
    if path.split("/", 1)[0] == PS2 or is_archive_entry(path):
        return ls_tree(base, path).get(path)
    return ls_tree(base, game_path(path)).get(game_path(path))


def shipped(path):
    """Whether path is a game file or a text table (not the repository's own: the README, the manifests, the packs'
    pack.ini)."""
    if path.startswith(f"{TEXT}/"):
        return path != TEXT_MANIFEST and path.endswith(".txt") and path.count("/") == 2
    return path.split("/", 1)[0] not in OWN and path != PS2_MANIFEST and not is_pack_own(path)


def check_tree():
    """[errors]: each file (and text table) in the checked-out tree differs from its base's; each "base: " commit only
    adds files as they are at their base."""
    errors = []
    changed, new = 0, []
    for path, blob in sorted({**tree_files("HEAD"), **text_tables("HEAD")}.items()):
        if path.split("/", 1)[0] == TEXT and path.split("/")[1] not in language_bases():
            errors.append(f"{path}: {path.split('/')[1]} has no texts' base (datafiles/text-base-commit)")
            continue
        base = base_blob(path)
        if base is None and path.split("/", 1)[0] == PS2:
            errors.append(f"{path}: no \"{BASE_PREFIX}\" commit adds the disc's file first (the ps2 set is base, then fix)")
        elif base is None and is_archive_entry(path):
            errors.append(f"{path}: no \"{BASE_PREFIX}\" commit adds the archive's entry first (archive entries are base, "
                          "then fix)")
        elif base is None:
            new.append(path)
        elif base == blob:
            errors.append(f"{path}: unchanged from its base, so it isn't shipped: remove it from the tree")
        else:
            changed += 1
    out = git("log", "--reverse", "--format=%H%x00%s", f"{base_commit()}..HEAD").stdout.decode()
    for line in out.splitlines():
        sha, subject = line.split("\0", 1)
        if not subject.startswith(BASE_PREFIX):
            continue
        status = git("diff-tree", "-r", "-z", "--no-commit-id", "--root", sha).stdout.split(b"\0")
        for meta, path in zip(status[0::2], status[1::2]):
            fields, path = meta.decode().split(), path.decode()
            if not shipped(path):
                continue  # the repository's own files (the README says where the file came from)
            if path.split("/", 1)[0] == PS2:
                # the disc's file, as ps2/originals.sha256 lists it
                listed = ps2_manifest().get(path)
                data = git("cat-file", "blob", fields[3]).stdout if fields[3].strip("0") else b""
                if fields[4] != "A" or listed is None or hashlib.sha256(data).hexdigest() != listed:
                    errors.append(f"{sha[:9]} ({subject}): {path} isn't the PS2 disc's file (ps2/originals.sha256) "
                                  "added as it is")
            elif is_archive_entry(path):
                # PC 1.0's entry, as archives.sha256 lists it
                listed = archives_manifest().get(game_path(path).lower())
                data = git("cat-file", "blob", fields[3]).stdout if fields[3].strip("0") else b""
                if fields[4] != "A" or listed is None or hashlib.sha256(data).hexdigest() != listed:
                    errors.append(f"{sha[:9]} ({subject}): {path} isn't PC 1.0's archive entry ({ARCHIVES_MANIFEST}) "
                                  "added as it is")
            elif fields[4] != "A" or fields[3] != base_blob(path):
                errors.append(f"{sha[:9]} ({subject}): {path} isn't its base's file added as it is")
    if not errors:
        extra = f", {len(new)} new ({', '.join(new)})" if new else ""
        print(f"the tree has only changes: {changed} files and tables differ from their bases{extra}")
    return errors


def check_sources():
    if not os.path.exists(os.path.join(SOURCES, ".git")):
        sys.exit("datafiles/sources is empty: git submodule update --init datafiles/sources")


def check():
    check_sources()
    base = base_commit()
    error = check_pinned(base, BASE_TAG, "datafiles/base-commit")
    if error:
        sys.exit(error)

    listed = {}
    for line in git("show", f"{base}:originals.sha256").stdout.decode().splitlines():
        if line.strip() and not line.startswith("#"):
            digest, path = line.split(None, 1)
            listed[path.strip().lstrip("*")] = digest
    files = tree_files(base)
    errors = []
    for path in sorted(set(files) - set(listed)):
        errors.append(f"{path}: in the base, not in originals.sha256")
    for path in sorted(set(listed) - set(files)):
        errors.append(f"{path}: in originals.sha256, not in the base")
    for path in sorted(set(files) & set(listed)):
        data = git("cat-file", "blob", files[path]).stdout
        if hashlib.sha256(data).hexdigest() != listed[path]:
            errors.append(f"{path}: not PC 1.0's (sha256 {hashlib.sha256(data).hexdigest()})")
    if not errors:
        print(f"the base {base[:9]} is PC 1.0's {len(files)} text files")
    errors += check_texts()
    errors += check_tree()
    for error in errors:
        print(error)
    if errors:
        print(f"the bases differ from PC 1.0's files, or the tree has more than changes: {len(errors)} problems")
        return 1
    print("matches")
    return 0


def fixes():
    """[(sha, subject)] of the commits after the base, oldest first, but the texts' bases, the "base: " commits and
    the commits that change no shipped file."""
    check_sources()
    out = git("log", "--reverse", "--format=%H%x00%s", f"{base_commit()}..HEAD").stdout.decode()
    text_bases_ = {commit for commit, _, _ in text_bases()}
    result = []
    for line in out.splitlines():
        sha, subject = line.split("\0", 1)
        if sha in text_bases_ or subject.startswith(BASE_PREFIX):
            continue
        if not changes_shipped(sha):  # it only removes or moves files, or changes the README
            continue
        result.append((sha, subject))
    return result


def changes_shipped(sha):
    """Whether the commit adds or changes a shipped file: not when it only removes files, moves them unchanged (into a
    pack) or changes the repository's own."""
    out = git("diff-tree", "-r", "-z", "--no-commit-id", "-M100%", "--name-status", "--diff-filter=d", sha).stdout
    fields = [f.decode() for f in out.split(b"\0") if f]
    i = 0
    while i < len(fields):
        status = fields[i]
        if status.startswith(("R", "C")):
            old, new = fields[i + 1], fields[i + 2]
            i += 3
            if status == "R100" and game_path(old) == game_path(new):
                continue  # moved as it is
            if shipped(new):
                return True
        else:
            path = fields[i + 1]
            i += 2
            if shipped(path):
                return True
    return False


def show_blob(rev, path):
    return git("show", f"{rev}:{path}").stdout


def diff(paths):
    check_sources()
    files = {**tree_files("HEAD"), **text_tables("HEAD")}
    for path in paths or sorted(files):
        if path not in files:
            sys.exit(f"{path}: not in datafiles/sources' tree")
        base = base_of(path)
        if base and base_blob(path):
            old = path if (path.split("/", 1)[0] == PS2 or is_archive_entry(path)) else game_path(path)
            sys.stdout.flush()
            if path.lower().endswith(".ipl") and binipl.is_binary(show_blob("HEAD", path)):
                # a binary IPL: its records (tools/binipl.py)
                before = binipl.decode(show_blob(base, old)).splitlines(keepends=True)
                after = binipl.decode(show_blob("HEAD", path)).splitlines(keepends=True)
                sys.stdout.writelines(difflib.unified_diff(before, after, f"a/{old}", f"b/{path}"))
            elif path.lower().endswith((".txd", ".dff")):
                # a texture dictionary's textures, a model's materials (tools/rwassets.py)
                before = rwassets.dump(show_blob(base, old)).splitlines(keepends=True)
                after = rwassets.dump(show_blob("HEAD", path)).splitlines(keepends=True)
                sys.stdout.writelines(difflib.unified_diff(before, after, f"a/{old}", f"b/{path}"))
            elif is_archive_entry(path):
                print(f"{path}: binary, {len(show_blob(base, old))} bytes at its base, "
                      f"{len(show_blob('HEAD', path))} now")
            else:
                sys.stdout.buffer.write(git("diff", "--no-color", f"{base}:{old}", f"HEAD:{path}").stdout)
        else:
            print(f"{path}: a new file (its base hasn't it)")
            sys.stdout.flush()
            sys.stdout.buffer.write(git("show", f"HEAD:{path}").stdout)
    return 0


def stage(out):
    check_sources()
    files = tree_files("HEAD")
    files.update(pack_own_files("HEAD"))  # each pack whole, as it is in the tree: resourcepacks/<pack>/pack.ini
    for path in sorted(files):
        target = os.path.join(out, *path.split("/"))
        os.makedirs(os.path.dirname(target), exist_ok=True)
        with open(target, "wb") as f:
            f.write(git("cat-file", "blob", files[path]).stdout)
    os.makedirs(os.path.join(out, "data"), exist_ok=True)
    shutil.copyfile(README, os.path.join(out, "data", "README-data-files.txt"))
    texts = build_texts("HEAD", os.path.join(out, TEXT))
    head = git("rev-parse", "HEAD").stdout.decode().strip()
    print(f"{len(files)} files and {len(texts)} texts of sa_data_files {head} ({len(fixes())} fixes) in {out}")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--check", action="store_true", help="the bases still are PC 1.0's, the tree only changes")
    group.add_argument("--stage", metavar="DIR", help="copy the fixed files under DIR, at their game paths")
    group.add_argument("--diff", metavar="PATH", nargs="*", help="the files (or PATHs) against their bases")
    group.add_argument("--fixes", action="store_true", help="list the fixes (commits after the base)")
    args = parser.parse_args()
    if args.check:
        return check()
    if args.stage:
        return stage(args.stage)
    if args.diff is not None:
        return diff(args.diff)
    for sha, subject in fixes():
        print(sha, subject)
    return 0


if __name__ == "__main__":
    sys.exit(main())
