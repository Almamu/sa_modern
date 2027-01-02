#!/usr/bin/env python3
"""ReShade (embedded)'s committed sources for the Windows exes (#6241, docs/reshade.md): its names and its resources.

usage: reshadewin.py [--check] [--jobs N]

The Windows exes compile ReShade 6.9.1 (thirdparty/reshade-6.9.1) into gta_sa.exe, with no hook, beside gtasamf's
own Dear ImGui and stb_image (thirdparty/gtasamf: other versions, under the same names). The Linux port makes
ReShade's symbols local to one object (port/linux/reshade/reshade.cmake's objcopy); MSVC's linker has no such step,
so this writes what the Windows build needs instead, committed (Visual Studio builds the same exe with nothing run
first), into port/windows/reshade/:

- reshade_names.h: every name of ReShade's ImGui and stb that has linkage, made ReShade's own by a macro (ReShade_ and
  the name), forced into each of ReShade's units (ide/vs2025/reshade.vcxproj), as port/windows/renderer's
  render_set_names.h makes the two renderer sets' names their own: the names declared in ReShade's deps/imgui and
  deps/stb headers and its imgui_config.hpp (Im..., ImGui..., GImGui..., stbi..., stbir...), not their macros, the
  names they test with #ifndef (ImDrawIdx, ImDrawCallback: typedefs a build may define itself) nor the ones that
  begin a macro's name (pasted into it), and the names ImGui's units declare for themselves (ImTriangulator);
- version.h: ReShade's res/version.h, which upstream's tools/update_version.ps1 writes (port/linux/reshade/reshade.cmake
  writes the same on Linux): this copy's version, "UNOFFICIAL" as upstream's own builds without its signing key say;
- reshade_resources.cpp: what ReShade's res/resource.rc embeds and the Direct3D backends read (load_data_resource):
  its shaders compiled (shader model 4.0, the mipmap compute shader 5.0) by Microsoft's pinned d3dcompiler_47.dll as
  tools/dxbc.py compiles the renderers' (port/windows/tools/dxbc-compile.c: run as it is on Windows, under wine
  elsewhere, so every host writes the same bytes), the overlay's icon and the licences, as byte arrays by their
  res/resource.h id (the Linux port's CMake writes the same from its list, reshade.cmake's RESHADE_RESOURCES).

--check compares with what's committed instead (CI's spirv job: the shaders need the compiler, the names don't).
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dxbc  # noqa: E402

ROOT = dxbc.ROOT
RESHADE = os.path.join(ROOT, "thirdparty", "reshade-6.9.1")
OUT = os.path.join(ROOT, "port", "windows", "reshade")
NAMES = os.path.join(OUT, "reshade_names.h")
VERSION = os.path.join(OUT, "version.h")
RESOURCES = os.path.join(OUT, "reshade_resources.cpp")
WORK = os.path.join(ROOT, "build", "reshadewin")

# the headers whose names are ReShade's own (those its units declare with linkage)
NAME_HEADERS = ["deps/imgui/imgui.h", "deps/imgui/imgui_internal.h", "deps/imgui/imstb_textedit.h",
                "deps/imgui/imstb_rectpack.h", "deps/imgui/imstb_truetype.h", "deps/imgui_config.hpp",
                "deps/stb/stb_image.h", "deps/stb/stb_image_write.h", "deps/stb_image/stb_image_dds.h",
                "deps/stb_image/stb_image_write_hdr_png.h", "deps/stb_image_resize/stb_image_resize2.h",
                # and ImGui's units: the classes and functions only they declare (ImTriangulator, the fonts' data)
                "deps/imgui/imgui.cpp", "deps/imgui/imgui_draw.cpp", "deps/imgui/imgui_tables.cpp",
                "deps/imgui/imgui_widgets.cpp"]
NAME = re.compile(r"\b(ImGui\w*|Im[A-Z_]\w*|GImGui\w+|stbi\w*|stbir\w*)\b")
DEFINE = re.compile(r"^\s*#\s*define\s+(\w+)", re.M)
# a name the headers test for (#ifndef ImDrawIdx: a build's own may be a macro), left as it is: a typedef, with no
# linkage of its own
TESTED = re.compile(r"^\s*#\s*(?:ifn?def\s+(\w+)|(?:el)?if\b.*)", re.M)
DEFINED = re.compile(r"defined\s*\(?\s*(\w+)")
# names the build defines itself (ide/vs2025/reshade.vcxproj's ImTextureID=ImU64), left as they are
BUILD_MACROS = {"ImTextureID"}

# res/resource.rc's RCDATA that the Direct3D backends and the overlay read: (id, file, shader profile or None)
RESOURCE_LIST = [
    (101, "res/shaders/copy_ps.hlsl", "ps_4_0"),
    (102, "res/shaders/fullscreen_vs.hlsl", "vs_4_0"),
    (104, "res/shaders/imgui_ps_4_0.hlsl", "ps_4_0"),
    (108, "res/shaders/imgui_vs_4_0.hlsl", "vs_4_0"),
    (111, "res/shaders/mipmap_cs_5_0.hlsl", "cs_5_0"),
    (110, "res/shaders/imgui_vs_450.spv", None),
    (106, "res/shaders/imgui_ps_450.spv", None),
    (600, "res/main_icon_small.png", None),
    (701, "deps/glad/LICENSE", None),
    (702, "deps/imgui/LICENSE.txt", None),
    (706, "LICENSE.md", None),
    (707, "deps/spirv/LICENSE", None),
    (708, "deps/stb/LICENSE", None),
    (709, "deps/utfcpp/LICENSE", None),
    (710, "deps/vma/LICENSE.txt", None),
    (711, "deps/jxl_simple_lossless/LICENSE", None),
]


def read(relative):
    with open(os.path.join(RESHADE, relative), "rb") as f:
        return f.read()


def names_text():
    """reshade_names.h: a macro for each name the headers declare."""
    found, macros, pasted = set(), set(BUILD_MACROS), set()
    for relative in NAME_HEADERS:
        text = read(relative).decode("utf-8", "replace")
        macros.update(DEFINE.findall(text))
        # the names a macro pastes (an argument of a join, or beside ##)
        for line in re.findall(r"^\s*#\s*define\s+\w+.*$", text, re.M):
            pasted.update(re.findall(r"(\w+)\s*(?:,|##)", line))
            pasted.update(re.findall(r"##\s*(\w+)", line))
        for match in TESTED.finditer(text):
            if match.group(1):
                macros.add(match.group(1))
            else:
                macros.update(DEFINED.findall(match.group(0)))
        # comments out: their words aren't declarations
        text = re.sub(r"//[^\n]*|/\*.*?\*/", " ", text, flags=re.S)
        found.update(NAME.findall(text))
    # a name that begins a macro's (stbir__simdf_0123to, pasted with its order into stbir__simdf_0123to2103) is
    # left as it is too: renamed, the paste would make a name no macro has
    prefixes = {name for name in found & pasted
                if any(macro != name and macro.startswith(name) for macro in macros)}
    names = sorted(found - macros - prefixes)
    lines = ["// written by tools/reshadewin.py (#6241, docs/reshade.md): ReShade's ImGui and stb names made its own in",
             "// the Windows exes, beside gtasamf's ImGui and stb_image under the same names (MSVC's linker can't make",
             "// them local, as the Linux port's object is). Forced into each of ReShade's units (ide/vs2025/reshade.vcxproj)",
             "#pragma once", ""]
    lines += [f"#define {name} ReShade_{name}" for name in names]
    return "\n".join(lines) + "\n", len(names)


VERSION_TEXT = ("// written by tools/reshadewin.py: ReShade's res/version.h (upstream's is tools/update_version.ps1's)\n"
                "#pragma once\n\n#define VERSION_FULL 6.9.1.0\n#define VERSION_MAJOR 6\n#define VERSION_MINOR 9\n"
                "#define VERSION_REVISION 1\n#define VERSION_BUILD 0\n\n#define VERSION_STRING_FILE \"6.9.1.0\"\n"
                "#define VERSION_STRING_PRODUCT \"6.9.1 UNOFFICIAL\"\n")


def array(data):
    rows = []
    for at in range(0, len(data), 24):
        rows.append("    " + ",".join(f"0x{byte:02x}" for byte in data[at:at + 24]) + ",")
    return "\n".join(rows)


def compile_shaders(jobs):
    """{id: DXBC bytes}, by the pinned compiler (cached in build/reshadewin/)."""
    dxbc.compiler_dll()
    exe = dxbc.build_driver()
    os.makedirs(WORK, exist_ok=True)
    hlsl, stages = {}, {}
    for number, relative, profile in RESOURCE_LIST:
        if not profile:
            continue
        key = f"{number:x}"
        # the file where the driver can name it: no spaces, relative to its folder (build/dxbc)
        copy = os.path.join(WORK, f"reshade_{number}_{profile}.hlsl")
        # its #include "..." written in (the driver has no include handler), as the preprocessor would
        text = re.sub(rb'^#include "([^"]+)"\r?$', lambda match: read(os.path.join(os.path.dirname(relative), match.group(1).decode())), read(relative), flags=re.M)
        with open(copy, "wb") as f:
            f.write(text)
        hlsl[key] = copy
        stages[key] = profile
    # dxbc.py's compile_hlsl takes the stage names it knows; give it the profiles themselves
    saved = dxbc.PROFILES
    dxbc.PROFILES = {profile: profile for profile in stages.values()}
    try:
        compiled = dxbc.compile_hlsl(hlsl, stages, exe, max(1, jobs))
    finally:
        dxbc.PROFILES = saved
    return {int(key, 16): data for key, data in compiled.items()}


def resources_text(shaders):
    lines = ["// written by tools/reshadewin.py (#6241, docs/reshade.md): what ReShade's res/resource.rc embeds and the",
             "// Windows exes read (reshade_host.cpp's load_data_resource): its shaders, compiled by Microsoft's pinned",
             "// d3dcompiler_47.dll (tools/dxbc.py's), the overlay's icon and the licences, by their res/resource.h id.",
             "// Each ends in a NUL the size leaves out",
             "#include <stddef.h>", ""]
    table = []
    for number, relative, profile in RESOURCE_LIST:
        data = shaders[number] if profile else read(relative)
        what = f"{relative}, {profile}" if profile else relative
        lines += [f"// {what}", f"static const unsigned char resource{number}[] = {{", array(data + b"\0"), "};"]
        table.append(f"    {{{number}, resource{number}, {len(data)}}},")
    lines += ["", "static const struct {", "  unsigned short id;", "  const unsigned char *data;", "  size_t size;",
              "} resources[] = {"] + table + ["};", "",
              "const unsigned char *ReShadeResourceData(unsigned short id, size_t *size) {",
              "  for (size_t i = 0; i < sizeof(resources) / sizeof(resources[0]); i++)",
              "    if (resources[i].id == id) {", "      *size = resources[i].size;", "      return resources[i].data;",
              "    }", "  return NULL;", "}", ""]
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true", help="compare with the committed files instead")
    parser.add_argument("--names-only", action="store_true", help="reshade_names.h alone (no compiler needed)")
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()
    outputs = {}
    names, count = names_text()
    outputs[NAMES] = names
    outputs[VERSION] = VERSION_TEXT
    if not args.names_only:
        outputs[RESOURCES] = resources_text(compile_shaders(args.jobs))
    stale = []
    for path, text in outputs.items():
        current = open(path, encoding="utf-8").read() if os.path.isfile(path) else None
        if args.check:
            if current != text:
                stale.append(os.path.relpath(path, ROOT))
        elif current != text:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
    if stale:
        sys.exit("reshadewin.py: not current (python3 tools/reshadewin.py): " + ", ".join(stale))
    print(f"reshadewin.py: {count} names" + ("" if args.names_only else f", {len(RESOURCE_LIST)} resources") +
          (" current" if args.check else f" in {os.path.relpath(OUT, ROOT)}"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
