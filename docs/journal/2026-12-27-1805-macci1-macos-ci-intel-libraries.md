# 2026-12-27: macOS CI, the x86_64 libraries from source (macci1)

**Done**

- Measured the macOS jobs over the last ~190 pull request runs of `verify.yml` and every `release.yml` run since
  2026-12-07 (step times from the jobs API).
  - `build (x86_64)` (`macos-15-intel`) last passed on 2026-12-11 (release 48798975639: brew 22 s, configure 12 s,
    build 209 s). Since 2026-12-11 ~13:00 it failed on every run, always at the Homebrew step's 12-minute timeout
    (733 s), queue time about 5 s.
  - The log says why: Homebrew no longer builds bottles for Intel macOS (Tier 3 since September 2026; the formula API
    lists only `arm64_*` and Linux bottles for sdl3, sdl2-compat, openal-soft, ffmpeg, shaderc, spirv-cross). `brew
    install` planned 23 source builds, among them the runner's own cmake (4.4.3 to 4.5.1) and pkgconf as outdated
    dependencies, and FFmpeg's GPL tree (python@3.15, x265, svt-av1, libvpx...). It was still in cmake's `./bootstrap`
    when the step ended.
  - The 5-minute `perl -e 'alarm ...; exec brew ...'` guard never fired: brew's Ruby takes SIGALRM and its children go
    on, so try 1 ran until the step's timeout and try 2 never ran.
  - `build (arm64)` (`macos-15`): brew 26-52 s with no failures (all bottles), configure 4-8 s, build 67-120 s, the
    Metal check about 16 s, every other step under 15 s: 2.5-4 minutes. Its cost is GitHub's capacity: 300-1250 s
    queues, and about 25 jobs cancelled after 902 s, "not acquired by Runner" ("capacity constraints").
  - `gates`: macOS was already advisory. None of the 18 failed `gates` in the last 60 runs came from macOS; what macOS
    cost was time, as `gates` waits for the x86_64 job's 12.5 minutes.
- `port/macos/tools/build-deps.sh`: the libraries from the upstream tarballs Homebrew's formulas name, at its versions,
  each checked by sha256, into `~/gtasa-macos-deps` with absolute install names (as Homebrew's), so
  `bundle-dylibs.py` bundles them unchanged. FFmpeg is an LGPL build of every native decoder, demuxer and parser (the
  movies' MPEG and the user tracks' MP3/AAC/M4A/WMA/Ogg all native), nothing external.
- `macos-port.yml`: x86_64 restores that folder from `actions/cache` (key: runner, architecture, the script's hash),
  builds it on a miss and saves it at once; a `push` trigger on main for the script and the workflow saves it in
  main's scope, which every pull request reads. The second start moves the folder away with the Cellar. arm64 stays
  on Homebrew with a guard that kills brew's process group; pkgconf left out of its list (the runner's own).

**Learned**

- See the timings table in the pull request; the cache-miss build and the cache-hit run are there.

**Decided**

- No ccache: the build is 1-3.5 minutes, and pull-request-scoped caches would crowd the libraries' cache out of the
  repository's 10 GB.
- arm64 keeps Homebrew: it works, and it's what a player building on a Mac uses (docs/macos-port.md).

**Next**

- If Homebrew's arm64 bottles ever go the same way, build-deps.sh builds on arm64 too (it builds for the machine's
  architecture).
