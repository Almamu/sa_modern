#!/usr/bin/env python3
"""The Direct3D renderers' precompiled shaders for the Windows exes (#6018): Direct3D 11's and Direct3D 12's DXBC.

usage: dxbc.py [--out FILE] [--jobs N]

The Direct3D 11 and 12 backends draw with the same shaders as Vulkan's: the flag sets RWMBR's emulation asks for
(RQES2ShaderBuilder.cpp, as Vulkan GLSL by RQVKGLSL.cpp), and the post effects' and the swap's fixed ones. Each
source's DXBC (shader model 5.0, which both Direct3D 11 at feature level 11_0 and Direct3D 12 take) is looked up in a
table compiled here, by the same key as its SPIR-V (RQVKGLSL.cpp's SPIRVKey of the Vulkan GLSL and its stage), so the
exe has no shader compiler and needs no d3dcompiler at run time. A set the exe meets that the table hasn't got gets no
shader, as on Vulkan.

How, for every module of tools/vkspirv.py's (the same sets: its modules(), glslc's SPIR-V, cached in build/vkspirv/):
- SPIRV-Cross (the host's spirv-cross: $GTASA_SPIRV_CROSS, else the PATH's; `nix-shell nix/ci-shell.nix` has CI's)
  writes the module as HLSL for shader model 5.0, each vertex's y flipped (--flip-vert-y): the images keep GL's row
  order, as on Metal (rq/metal/RQMTL.h), so a target's first row is GL's bottom one;
- the vertex shaders' inputs are scaled (below);
- port/windows/tools/dxbc-compile.c, a Windows program (built here: by clang and lld-link for Windows elsewhere, by
  cl on Windows), compiles each HLSL with D3DCompile and strips it with D3DStripShader as fxc.exe's /O3 /Gis
  /Qstrip_reflect /Qstrip_debug /Qstrip_priv would (the same bytes as fxc's), with Microsoft's d3dcompiler_47.dll of
  a pinned Windows SDK (its NuGet package, Microsoft.Windows.SDK.CPP, checked against its sha256 and kept in
  build/dxbc/downloads/), so every host makes the same table: run as it is on Windows, under wine elsewhere ($WINE,
  else the PATH's wine, in its own prefix in build/dxbc/wine/);
- the table, a C++ file, is written to --out (default port/windows/renderer/dx_dxbc_table.cpp, committed: the
  Windows builds compile it; CI's spirv job checks it's what this writes), its modules packed by vkspirv.py's pack().

The shaders' interface, which the backends follow (rq/dx/RQDXBC.h):
- the uniforms are one constant buffer at b0 in both stages, the Vulkan block's std140 layout (RQVKGLSL.h's
  VKUniform offsets: SPIRV-Cross's packoffsets are the same);
- texture unit i is texture t(i+1) and sampler s(i+1) (the Vulkan bindings 1-3);
- vertex input location n (a VAT_ attribute, the instance matrix's columns at 8-11) is semantic TEXCOORDn;
- b1, AttribScale (float4 x 3, a float for each of the locations 0-11): Direct3D has no USCALED or SSCALED vertex
  formats (GL's integers read as floats without normalising, D3D9's UBYTE4), so a backend binds a non-normalised
  byte or short attribute as UNORM or SNORM and sets its scale (255, 127, 65535, 32767): the shader takes the input
  times the scale, rounded (the integer it was, exactly). 0, an unbound buffer's, leaves the input as it is (floats,
  normalised attributes). Only locations 0-7 are scaled: the instance matrix is always floats.
"""
import argparse
import concurrent.futures
import hashlib
import os
import re
import shutil
import subprocess
import sys
import urllib.request
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vkspirv  # noqa: E402

ROOT = vkspirv.ROOT
OUTPUT = os.path.join(ROOT, "build", "dxbc")
TABLE = os.path.join(ROOT, "port", "windows", "renderer", "dx_dxbc_table.cpp")
DRIVER = os.path.join(ROOT, "port", "windows", "tools", "dxbc-compile.c")
# the pinned compiler: d3dcompiler_47.dll of the Windows SDK 10.0.28000 (NuGet's Microsoft.Windows.SDK.CPP, signed by
# Microsoft), x64
SDK_VERSION = "10.0.28000.3231"
SDK_URL = ("https://api.nuget.org/v3-flatcontainer/microsoft.windows.sdk.cpp/" + SDK_VERSION +
           "/microsoft.windows.sdk.cpp." + SDK_VERSION + ".nupkg")
SDK_SHA256 = "bd4d044d4ebde9841fcb89572f803ecf617f13740c433a87a5c1bab6e275fece"
SDK_DLL = "c/bin/10.0.28000.0/x64/d3dcompiler_47.dll"
PROFILES = {"vert": "vs_5_0", "frag": "ps_5_0"}
# the scaled inputs' locations (RQEnums.h's VAT_MAX)
SCALED_LOCATIONS = 8
KERNEL32 = ["CreateFileA", "ReadFile", "WriteFile", "CloseHandle", "GetFileSize", "GetStdHandle", "GetCommandLineA",
            "LoadLibraryA", "GetProcAddress", "GetModuleFileNameA", "VirtualAlloc", "VirtualFree", "ExitProcess"]


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def find_spirv_cross():
    given = os.environ.get("GTASA_SPIRV_CROSS")
    if given:
        return given if os.path.isfile(given) else None
    return shutil.which("spirv-cross")


def compiler_dll():
    """d3dcompiler_47.dll, from the pinned package (downloaded once)."""
    folder = os.path.join(OUTPUT, "compiler")
    dll = os.path.join(folder, "d3dcompiler_47.dll")
    stamp = dll + ".source"
    if os.path.isfile(dll) and os.path.isfile(stamp) and open(stamp).read() == SDK_SHA256:
        return dll
    downloads = os.path.join(OUTPUT, "downloads")
    os.makedirs(downloads, exist_ok=True)
    package = os.path.join(downloads, os.path.basename(SDK_URL))
    if not os.path.isfile(package) or sha256(package) != SDK_SHA256:
        print(f"dxbc.py: downloading {SDK_URL}", file=sys.stderr)
        partial = package + ".part"
        with urllib.request.urlopen(SDK_URL) as response, open(partial, "wb") as f:
            shutil.copyfileobj(response, f)
        if sha256(partial) != SDK_SHA256:
            os.remove(partial)
            sys.exit(f"dxbc.py: {SDK_URL} isn't the package pinned (sha256 {SDK_SHA256})")
        os.replace(partial, package)
    os.makedirs(folder, exist_ok=True)
    with zipfile.ZipFile(package) as archive, open(dll, "wb") as f:
        f.write(archive.read(SDK_DLL))
    with open(stamp, "w") as f:
        f.write(SDK_SHA256)
    return dll


def build_driver():
    """dxbc-compile.exe beside the DLL, built again when its source changed."""
    folder = os.path.join(OUTPUT, "compiler")
    exe = os.path.join(folder, "dxbc-compile.exe")
    stamp = exe + ".sha256"
    digest = sha256(DRIVER)
    if os.path.isfile(exe) and os.path.isfile(stamp) and open(stamp).read() == digest:
        return exe
    os.makedirs(folder, exist_ok=True)
    obj = os.path.join(folder, "dxbc-compile.obj")
    if os.name == "nt":
        cl = shutil.which("cl")
        if not cl:
            sys.exit("dxbc.py: no cl (run it in a Developer Command Prompt for x64)")
        vkspirv.run([cl, "/nologo", "/O2", "/GS-", "/c", DRIVER, f"/Fo{obj}"], "cl dxbc-compile.c")
        vkspirv.run(["link", "/nologo", "/entry:start", "/subsystem:console", "/nodefaultlib", f"/out:{exe}", obj,
                     "kernel32.lib"], "link dxbc-compile")
    else:
        clang = shutil.which("clang")
        lld_link = shutil.which("lld-link")
        dlltool = shutil.which("llvm-dlltool")
        if not (clang and lld_link and dlltool):
            sys.exit("dxbc.py: no clang, lld-link and llvm-dlltool to build dxbc-compile.exe (nix-shell "
                     "nix/ci-shell.nix)")
        definition = os.path.join(folder, "kernel32.def")
        with open(definition, "w") as f:
            f.write("LIBRARY kernel32.dll\nEXPORTS\n" + "".join(name + "\n" for name in KERNEL32))
        library = os.path.join(folder, "kernel32.lib")
        vkspirv.run([dlltool, "-m", "i386:x86-64", "-d", definition, "-l", library], "llvm-dlltool")
        # nix's clang wrapper adds -fPIC, which the Windows target refuses: no hardening flags
        env = dict(os.environ, NIX_HARDENING_ENABLE="")
        result = subprocess.run([clang, "--target=x86_64-pc-windows-msvc", "-O2", "-ffreestanding", "-fno-builtin",
                                 "-fno-stack-protector", "-mno-stack-arg-probe", "-w", "-c", DRIVER, "-o", obj],
                                capture_output=True, text=True, errors="replace", env=env)
        if result.returncode:
            sys.exit(f"dxbc.py: clang dxbc-compile.c failed:\n{result.stdout}{result.stderr}")
        vkspirv.run([lld_link, "/nologo", "/entry:start", "/subsystem:console", "/nodefaultlib", f"/out:{exe}", obj,
                     library], "lld-link dxbc-compile")
    with open(stamp, "w") as f:
        f.write(digest)
    return exe


def wine_environment():
    env = dict(os.environ)
    env["WINEPREFIX"] = os.path.join(OUTPUT, "wine")
    env["WINEDEBUG"] = "-all"
    env["WINEDLLOVERRIDES"] = "mscoree,mshtml="
    return env


def driver_command(exe):
    if os.name == "nt":
        return [exe]
    wine = os.environ.get("WINE") or shutil.which("wine")
    if not wine:
        sys.exit("dxbc.py: no wine to run dxbc-compile.exe ($WINE, or nix-shell nix/ci-shell.nix)")
    return [wine, exe]


INPUT = re.compile(r"^\s*(\w+) (\w+) : TEXCOORD(\d+);$", re.M)
INPUT_COPY = re.compile(r"^(\s*)(\w+) = stage_input\.(\w+);$", re.M)


def scaled(hlsl):
    """A vertex shader's HLSL with its VAT_ inputs times AttribScale (the docstring's b1)."""
    struct = re.search(r"struct SPIRV_Cross_Input\n\{\n(.*?)\n\};", hlsl, re.S)
    if not struct:
        return hlsl
    locations = {name: int(location) for _, name, location in INPUT.findall(struct.group(1))}
    wanted = {name: location for name, location in locations.items() if location < SCALED_LOCATIONS}
    if not wanted:
        return hlsl

    def copy(match):
        indent, target, name = match.groups()
        if target != name or name not in wanted:
            return match.group(0)
        location = wanted[name]
        scale = f"AttribScale[{location >> 2}].{'xyzw'[location & 3]}"
        return (f"{indent}{target} = {scale} == 0.0f ? stage_input.{name} : "
                f"round(stage_input.{name} * {scale});")

    main = hlsl.index("SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)")
    body = INPUT_COPY.sub(copy, hlsl[main:])
    block = "cbuffer RQAttribScale : register(b1)\n{\n    float4 AttribScale[3];\n};\n\n"
    return block + hlsl[:main] + body


def hlsl_sources(spirv, stages, cross, folder):
    """{key: HLSL path}, through the cache (by the SPIR-V, the tool and this script)."""
    os.makedirs(folder, exist_ok=True)
    tool = hashlib.sha256((sha256(cross) + sha256(__file__)).encode()).hexdigest()[:16]

    def one(key):
        stage = stages[key]
        data = spirv[key]
        name = hashlib.sha256(data + tool.encode()).hexdigest()[:24]
        target = os.path.join(folder, f"{name}.{stage}.hlsl")
        if os.path.isfile(target):
            return key, target, None
        source = os.path.join(folder, f"{name}.{stage}.spv.{os.getpid()}")
        with open(source, "wb") as f:
            f.write(data)
        command = [cross, source, "--hlsl", "--shader-model", "50"]
        if stage == "vert":
            command.append("--flip-vert-y")
        result = subprocess.run(command, capture_output=True, text=True, errors="replace")
        os.remove(source)
        if result.returncode:
            return key, None, f"{key}.{stage}: {result.stderr.strip()}"
        text = result.stdout
        if stage == "vert":
            text = scaled(text)
        partial = target + f".{os.getpid()}"
        with open(partial, "w", newline="\n") as f:
            f.write(text)
        os.replace(partial, target)
        return key, target, None

    out, failures = {}, []
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 4) as pool:
        for key, path, failure in pool.map(one, sorted(spirv)):
            if failure:
                failures.append(failure)
            else:
                out[key] = path
    if failures:
        sys.exit("dxbc.py: SPIR-V that SPIRV-Cross can't translate:\n" + "\n".join(failures))
    return out


def compile_hlsl(hlsl, stages, exe, jobs):
    """{key: DXBC bytes}, each HLSL compiled once (cached beside it, by the compiler)."""
    identity = hashlib.sha256((sha256(exe) + SDK_SHA256).encode()).hexdigest()[:12]
    targets = {key: f"{path[:-len('.hlsl')]}.{identity}.dxbc" for key, path in hlsl.items()}
    todo = [key for key in sorted(hlsl) if not os.path.isfile(targets[key])]
    if todo:
        work = os.path.join(OUTPUT, "lists")
        os.makedirs(work, exist_ok=True)
        relative = os.path.relpath  # the driver runs in OUTPUT: paths without drive letters or spaces
        lists = []
        for index in range(jobs):
            part = todo[index::jobs]
            if not part:
                continue
            path = os.path.join(work, f"list{index}.txt")
            with open(path, "w", newline="\n") as f:
                for key in part:
                    f.write(f"{PROFILES[stages[key]]} {relative(hlsl[key], OUTPUT)} "
                            f"{relative(targets[key], OUTPUT)}.part\n")
            lists.append(path)
        env = wine_environment() if os.name != "nt" else None
        if env:
            # one wine server for every process
            subprocess.run([shutil.which("wineserver") or "wineserver", "-p", "30"], env=env,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        command = driver_command(exe)

        # the output into a file, not a pipe: the processes wine starts beside a program (its services) inherit its
        # handles and outlive it, and a pipe they hold never ends
        def run(path):
            log = path + ".log"
            with open(log, "w") as f:
                code = subprocess.run(command + [os.path.relpath(path, OUTPUT)], cwd=OUTPUT, env=env, stdout=f,
                                      stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL).returncode
            with open(log, errors="replace") as f:
                return code, f.read()

        with concurrent.futures.ThreadPoolExecutor(len(lists)) as pool:
            results = list(pool.map(run, lists))
        failures = [text.strip() for code, text in results if code]
        if failures:
            sys.exit("dxbc.py: HLSL that doesn't compile:\n" + "\n".join(failures))
        for key in todo:
            os.replace(targets[key] + ".part", targets[key])
    out = {}
    for key, target in targets.items():
        with open(target, "rb") as f:
            out[key] = f.read()
        if len(out[key]) % 4 or out[key][:4] != b"DXBC":
            sys.exit(f"dxbc.py: {target} isn't DXBC")
    return out


def write_table(path, dxbc):
    keys = sorted(dxbc, key=lambda key: int(key, 16))
    stream, entries = [], []
    for key in keys:
        data = dxbc[key]
        entries.append((key, len(stream), len(data) // 4))
        stream += [int.from_bytes(data[at:at + 4], "little") for at in range(0, len(data), 4)]
    packed = vkspirv.pack(stream)
    if vkspirv.unpack(packed) != stream:
        sys.exit("dxbc.py: the packed DXBC doesn't unpack to the shaders")
    lines = ["// written by tools/dxbc.py (#6018): the Direct3D renderers' precompiled DXBC (shader model 5.0), by the",
             "// SPIRVKey of each shader's Vulkan GLSL (rq/dx/RQDXBC.h)",
             '#include "RWMBR/SDK/rq/dx/RQDXBC.h"', "", "namespace dx {", "",
             "extern const DXBCEntry dxbcTable[] = {"]
    lines += [f"    {{0x{key}ull, {offset}, {words}}}," for key, offset, words in entries]
    lines += ["};", f"extern const unsigned dxbcTableSize = {len(entries)};", "",
              "extern const uint32_t dxbcPacked[] = {"]
    for at in range(0, len(packed), 8):
        lines.append("    " + ", ".join(f"0x{word:x}" for word in packed[at:at + 8]) + ",")
    lines += ["};", f"extern const unsigned dxbcPackedWords = {len(packed)};",
              f"extern const unsigned dxbcStreamWords = {len(stream)};", "", "}  // namespace dx", ""]
    partial = path + ".tmp"
    with open(partial, "w", newline="\n") as f:
        f.write("\n".join(lines))
    os.replace(partial, path)
    return len(stream), len(packed)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", help="the table's C++ file (default port/windows/renderer/dx_dxbc_table.cpp)")
    parser.add_argument("--gl-include", default=vkspirv.GL_INCLUDE,
                        help="a folder with glad/loader.h (RQES2.h's); default thirdparty/glad/include")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4, help="compiler processes at once")
    args = parser.parse_args()
    cross = find_spirv_cross()
    if not cross:
        sys.exit("dxbc.py: no spirv-cross ($GTASA_SPIRV_CROSS, or nix-shell nix/ci-shell.nix)")
    sets, spirv = vkspirv.modules(args.gl_include)
    if sets is None:
        sys.exit(f"dxbc.py: {spirv}")
    stages = {}
    for name in os.listdir(os.path.join(vkspirv.OUTPUT, "src")):
        key, _, stage = name.partition(".")
        if stage in PROFILES:
            stages[key] = stage
    missing = sorted(set(spirv) - set(stages))
    if missing:
        sys.exit(f"dxbc.py: no stage for {', '.join(missing[:5])}")
    hlsl = hlsl_sources(spirv, stages, cross, os.path.join(OUTPUT, "hlsl"))
    compiler_dll()
    exe = build_driver()
    dxbc = compile_hlsl(hlsl, stages, exe, max(1, args.jobs))
    out = args.out or TABLE
    words, packed = write_table(out, dxbc)
    print(f"dxbc.py: {len(sets)} flag sets, {len(dxbc)} shaders ({words * 4 / 1024:.0f} KiB, "
          f"{packed * 4 / 1024:.0f} KiB packed) in {vkspirv.shown(out)}")


if __name__ == "__main__":
    main()
