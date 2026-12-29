# What a pipeline's Linux jobs need beside the ports' shell: the Vulkan renderer's SPIR-V table for the Windows exes
# (tools/vkspirv.py: shaderc's glslc, and clang for its host program), and the Direct3D renderers' DXBC table
# (tools/dxbc.py, #6018: SPIRV-Cross, clang, lld-link and llvm-dlltool for its Windows compiler program, and wine to
# run it with Microsoft's d3dcompiler_47.dll), which Visual Studio can't make (verify.yml's and release.yml's spirv
# job). On the nixpkgs devenv.lock pins: keep the two in step.
#
#   nix-shell nix/ci-shell.nix --run 'python3 tools/vkspirv.py --out build/vk_spirv_table.cpp'
#   nix-shell nix/ci-shell.nix --run 'python3 tools/dxbc.py --out build/dx_dxbc_table.cpp'
{ pkgs ? import (builtins.fetchTarball {
    url = "https://github.com/cachix/devenv-nixpkgs/archive/760b85220489f69855e6df78a6d1dad5873f8bf6.tar.gz";
    sha256 = "sha256-4AdYH2HoD21mys5lk9NoDcM2Z7iPeEUjxJeGE3Pw278=";
  }) { } }:

pkgs.mkShell {
  packages = with pkgs; [
    python3
    llvmPackages.clang llvmPackages.lld llvmPackages.llvm shaderc
    spirv-cross wineWow64Packages.stable
  ];
}
