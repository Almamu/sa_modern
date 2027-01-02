#!/usr/bin/env python3
"""The frame-time benchmark of the Linux port (#perf1): fixed scenes, fixed clock and weather, a fixed resolution and
settings, several runs of each, the median frame time and its spread.

    python3 tools/bench.py run --bin <hooked gta_sa> --out <dir> [--scenes grove,ls-downtown,...] [--runs 3]
        [--renderer vulkan|gles2] [--size 2560x1440] [--settings user|default|<sa.ini>] [--set Key=Value ...]
        [--secs 20] [--perf] [--shot] [--label NAME]
    python3 tools/bench.py report <dir> [<dir> ...]     # the tables of runs made before (a before and an after)

A small change is best measured with the two builds in turn, one run a scene each, into their own folders
(`--runs 1 --first-run N` for round N, A then B, several rounds): the machine drifts by a few percent over hours, and
runs made hours apart showed it as a gain or a loss.
    python3 tools/bench.py scenes                       # the scenes and their GTASA_SCENE specs
    python3 tools/bench.py menu --bin <gta_sa> --out <dir> [--refresh 240]   # the menus' frame rate (any build)
    python3 tools/bench.py shots --bin <hooked gta_sa> --out <dir>           # each scene's frame at a fixed state
    python3 tools/bench.py compare <shots dir A> <shots dir B>              # pixels that differ, and diff.png

`shots` makes nearly the same game state at the same frame in any build: the hook's clock stepped exactly 20 ms a frame
($GTASA_SCENE_STEP_MS), its repeatable switch, no traffic, no address randomisation (setarch -R); the frame 60 frames
after ready ($GTASA_SCENE_SHOT_AT), grabbed with RwGrabScreen. The frames line up (the same frame numbers in every run),
but what moves by rand() still differs from run to run in the OpenAL build (the trees' sway in the wind, the birds,
CJ's idle; about 3,000-10,000 pixels of 3.7 million at Grove Street, two runs of one build): compare a change's shots
with main's against two runs of main's, and look at where the pixels differ (`diff.png`).

The build must have the scene hook (port/linux/tools/scene-hook.patch, applied in a worktree of its own and built
there; never committed to src/), which this tool drives:
  - GTASA_SCENE puts the camera, the clock, the weather, the player and a car in place (docs/linux-port.md);
  - GTASA_SCENE_TRAFFIC keeps the streets' peds and cars (the hook empties them otherwise);
  - GTASA_SCENE_MOVE moves the camera at so many m/s of game time (the fly-over);
  - GTASA_SCENE_BENCH writes a line a frame from ready (after the hook's warm-up: 200 frames and 15 s of game time
    from the scene's load) for GTASA_SCENE_BENCH_MS of game time: the frame's wall time and its phases (Idle's),
    the main thread's CPU time, its waits on the render queue's thread and the CD stream, the pools' vehicles and peds
    and the render queue's commands by type;
  - GTASA_SCENE_BENCH_STAGES (`run --stages`) times the frame's render stages as the detailed performance overlay
    does (CPerfOverlay's, with the overlay off) and adds them to each line after an `S`: each stage's main thread
    ms, render queue thread ms and GPU ms (a total of the frames the GPU timed since the last line, and their
    count), and its draws. `report` shows each scene's stages. It costs the stages' marks and timestamps, so time a
    change's frame rate without it.

Each run: a headless sway (wlroots' headless backend on the GPU's render node) of the given size, the game in it
full screen in bwrap with no input devices, no network, and a scratch HOME, XDG folders and GTASA_USER_DIR (the
CONTRIBUTING's rules); the user's sa.ini is only read. While the bench runs the GPU's busy percentage
(amdgpu's gpu_busy_percent) is sampled. Measurements are serialised by the GPU lock
(~/Development/Workspaces/gtasa/.gpu-measure.lock, or $GTASA_BENCH_LOCK), and a run waits while another game
instance is running and is made again if one started during it.

sway comes from $SWAY or PATH (nix: `nix-build '<nixpkgs>' -A sway`); perf from PATH.

**Windows** (`run --ssh USER@HOST --remote C:\\folder --bin C:\\folder\\game\\gta_sa.exe --renderer d3d9|d3d11|d3d12|opengl|vulkan`):
the same scenes on a Windows PC over ssh, the hooked Windows exe (tools/windows.py of a tree with the hook applied)
in a game folder of its own on that PC. Each run's sa.ini and environment go to `<remote>\\runs\\<label>\\<run>`, and
a PowerShell script of this tool's (WIN_RUN_PS1, copied to `<remote>` with its launcher) starts the exe as a
scheduled task in the logged-in user's session (a program started over ssh can't show a window), with the user
folder in the run's ($GTASA_SCENE_USERDIR), waits for the hook's markers (`applied` within --load-timeout s, `ready`
and `bench done` within 90 s of when they're due), samples the game's 3D engine load on each GPU (WMI's GPU Engine
counters, by adapter LUID) and the CPU's clock against its base, then stops the game by its PID; frames.txt and the
log come back to the local run folder. The PC must be logged in and unlocked, and the game takes over its screen. A
game already running that isn't this tool's stops the bench (someone is playing); a run isn't made again. On a
laptop with two GPUs, NVIDIA's profile chooses by the exe's name (gta_sa.exe on the GTX), and the log's `scene: D3D9
adapter` or `scene: renderer` line says which one a run used (Vulkan picks its own: $GTASA_PORT_VULKAN_DEVICE).
`--cooldown` s between runs lets a laptop cool. `--env GTASA_SCENE_D3D9_COUNT=1` counts D3D9's device calls a frame
(the hook's stand-ins in the device's method table: draws, state sets and how many set what was already set),
which `report` shows; it costs some CPU, so count in runs of their own. `--wpr` records Windows' own CPU profile
(wpr's CPU profile: sampled stacks and context switches) of the measured part into the run's cpu.etl on the PC, for
xperf or WPA. `shots --ssh` (with --remote and --label) takes the scenes' shots there for `compare`. The CD stream's
repeatable reads are the Linux port's, so compare a change's shots with two runs of main's.
"""
import argparse
import contextlib
import fcntl
import glob
import json
import os
import re
import shutil
import signal
import statistics
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = os.path.join(ROOT, "deps", "game")
USER_INI = os.path.expanduser("~/.local/share/gtasa-pc/sa.ini")  # read only
LOCK = os.environ.get("GTASA_BENCH_LOCK", os.path.expanduser("~/Development/Workspaces/gtasa/.gpu-measure.lock"))
RADV = "/run/opengl-driver/share/vulkan/icd.d/radeon_icd.x86_64.json"

# camera, where it looks, the clock (hour, minute), the weather (0 EXTRASUNNY_LA, 1 SUNNY_LA, 5 SUNNY_SF,
# 10 SUNNY_VEGAS...), the player (x y z heading), a car (model x y z heading colour colour; model 0 none); traffic
# keeps the streets' peds and cars; move is the camera's m/s
SCENES = {
    "ls-downtown": dict(camera=(1478, -1745, 15.5), look=(1530, -1450, 45), clock=(12, 0), weather=1,
                        ped=(1478, -1738, 13.5, 0), car=(0, 0, 0, 0, 0, 0, 0), traffic=True),
    "grove": dict(camera=(2445, -1680, 22), look=(2490, -1660, 14), clock=(12, 0), weather=1,
                  ped=(2475, -1668, 13.5, 270), car=(411, 2482, -1662, 13.5, 90, 1, 1), traffic=True),
    "fly-ls": dict(camera=(2300, -2300, 220), look=(1900, -1900, 120), clock=(12, 0), weather=1,
                   ped=(2300, -2300, 13.5, 0), car=(0, 0, 0, 0, 0, 0, 0), move=(-30, 30, 0)),
    "sf-downtown": dict(camera=(-1714, 700, 27), look=(-1714, 900, 32), clock=(12, 0), weather=5,
                        ped=(-1718, 706, 24.5, 0), car=(0, 0, 0, 0, 0, 0, 0), traffic=True),
    "lv-strip-night": dict(camera=(2040, 1250, 16), look=(2045, 1650, 25), clock=(23, 0), weather=10,
                           ped=(2040, 1255, 10.8, 0), car=(0, 0, 0, 0, 0, 0, 0), traffic=True),
    "freeway": dict(camera=(1730, -1050, 85), look=(1640, -975, 35), clock=(17, 0), weather=1,
                    ped=(1696.6, -1004.4, 29.6, 0), car=(0, 0, 0, 0, 0, 0, 0), traffic=True),
    "chiliad": dict(camera=(-2330, -1630, 520), look=(-1800, -2150, 300), clock=(12, 0), weather=0,
                    ped=(-2330, -1630, 483.7, 0), car=(0, 0, 0, 0, 0, 0, 0)),
}
COLUMNS = ["frame", "wall", "timer", "process", "audio", "prerender", "scene", "other", "present", "loop", "cpu",
           "queuewait", "cdwait", "cdreads", "cdkb", "vehicles", "peds"]
PHASES = ["timer", "process", "audio", "prerender", "scene", "other", "present", "loop"]
# stagetimes: the render stages (renderer_stats.h's PortRenderStage), the line's fields after "S"
STAGES = ["update", "shadow map", "sky", "world", "lods", "peds+vehicles", "alpha", "water", "shadows", "effects",
          "post", "hud", "overlay", "present"]
# the Windows hook's D3D9 device calls a frame, after the render queue's 64 commands (d3d9device.c's gBenchD3D9)
D3D9_NAMES = ["DrawIndexedPrimitive", "DrawPrimitive", "DrawPrimitiveUP", "DrawIndexedPrimitiveUP", "primitives",
              "SetRenderState", "SetRenderState same", "SetTexture", "SetTexture same", "SetSamplerState",
              "SetSamplerState same", "SetTextureStageState", "SetTextureStageState same", "SetStreamSource",
              "SetStreamSource same", "SetIndices", "SetIndices same", "SetVertexDeclaration",
              "SetVertexDeclaration same", "SetFVF", "SetFVF same", "SetVertexShader", "SetVertexShader same",
              "SetPixelShader", "SetPixelShader same", "SetVertexShaderConstantF", "VS float4s",
              "SetVertexShaderConstantF same", "SetPixelShaderConstantF", "PS float4s", "SetPixelShaderConstantF same",
              "SetTransform", "SetTransform same", "SetMaterial", "SetMaterial same", "SetLight", "LightEnable",
              "Clear", "SetRenderTarget", "SetDepthStencilSurface", "BeginScene", "Present", "StretchRect",
              "SetViewport", "SetScissorRect", "SetClipPlane", "other sets", "stand-ins put back"]


def scene_spec(s):
    cam, look, (h, m), ped, car = s["camera"], s["look"], s["clock"], s["ped"], s["car"]
    v = list(cam) + list(look) + [h, m, s["weather"]] + list(ped) + list(car) + [s.get("area", 0), 0]
    return " ".join("%g" % x for x in v)


def command_names():
    names = []
    for line in open(os.path.join(ROOT, "port/linux/renderer/RWMBR/SDK/rq/RQCommands.inl")):
        if line.startswith("RQCOMMAND("):
            names.append(line[len("RQCOMMAND("):].split(",")[0])
    return names


def other_games():
    """game instances of anyone's (the user's desktop, other agents' runs), not this tool's own: processes whose
    program is gta_sa or gta_sa.exe (wine's too)"""
    out = subprocess.run(["ps", "-eo", "pid=,args="], capture_output=True, text=True).stdout
    found = []
    for line in out.splitlines():
        pid, _, cmd = line.strip().partition(" ")
        words = cmd.split()
        if not words:
            continue
        try:
            if os.getsid(int(pid)) in other_games.own:  # this tool's run: its own session
                continue
        except OSError:
            continue
        exe = os.path.basename(words[0].replace("\\", "/"))
        if exe in ("gta_sa", "gta_sa.exe", "gta_sa_nonmatching.exe"):
            found.append(line.strip())
    return found


other_games.own = []


def wait_quiet(max_load):
    if wait_quiet.trial:
        return
    while True:
        games = other_games()
        # the threads running now (/proc/loadavg's fourth field, less this one), not the 1-minute average, which
        # this tool's own last run keeps up for a minute after it
        # (the least of five looks over a second: a build keeps them up, a moment's burst doesn't)
        try:
            looks = []
            for _ in range(5):
                looks.append(int(open("/proc/loadavg").read().split()[3].split("/")[0]) - 1)
                time.sleep(0.2)
            load = min(looks)
        except (OSError, ValueError, IndexError):
            load = os.getloadavg()[0]
        if not games and load <= max_load:
            return
        print("  waiting: %s" % ("; ".join(g[:100] for g in games) if games else "load %.1f" % load), flush=True)
        time.sleep(20)


wait_quiet.trial = False


def settings_ini(args):
    """sa.ini for the run: the user's (read only) or the defaults, [Port] left out, the intro skipped, and --set's"""
    sets = dict(kv.split("=", 1) for kv in args.set)
    sets.setdefault("SkipIntro", "1")
    w, h = args.size.split("x")
    sets.setdefault("Resolution", "%sx%sx32" % (w, h))
    sets.setdefault("Renderer", args.renderer)
    src = None
    if args.settings == "user":
        src = USER_INI
    elif args.settings != "default":
        src = args.settings
    lines, section, seen = [], None, set()
    if src:
        for line in open(src):
            s = line.strip()
            if s.startswith("["):
                section = s
            if section == "[Port]":
                continue
            key = s.split("=", 1)[0] if "=" in s and not s.startswith(";") else None
            if key in sets and section in ("[Display]", "[Game]"):
                line = "%s=%s\n" % (key, sets[key])
                seen.add(key)
            lines.append(line)
    rest = [k for k in sets if k not in seen]
    if rest:
        # keys the file doesn't have: [Display]'s or [Game]'s, the settings code reads both from either? no: each
        # in its own section, so they go where docs/settings.md lists them (SkipIntro and the streaming in [Game])
        game_keys = {"SkipIntro", "Language", "LogFile"} | {k for k in rest if k.startswith("Streaming")}
        text = "".join(lines)
        disp = "".join("%s=%s\n" % (k, sets[k]) for k in rest if k not in game_keys)
        game = "".join("%s=%s\n" % (k, sets[k]) for k in rest if k in game_keys)
        if "[Display]\n" in text:
            text = text.replace("[Display]\n", "[Display]\n" + disp, 1)
        else:
            text += "[Display]\n" + disp
        if "[Game]\n" in text:
            text = text.replace("[Game]\n", "[Game]\n" + game, 1)
        else:
            text += "[Game]\n" + game
        return text
    return "".join(lines)


def gpu_busy_files():
    return [f for f in glob.glob("/sys/class/drm/card*/device/gpu_busy_percent")]


def one_run(args, name, scene, run_dir, menu=None, shot=False):
    """a run of the game in its own headless sway: a scene's bench (the hooked build), or with menu ("main" or
    "pause") the menu's frames for args.secs (any build, Vulkan: $GTASA_PORT_VULKAN_STATS' line a present)"""
    shutil.rmtree(run_dir, ignore_errors=True)
    for d in ("user", "home", "data", "config", "cache"):
        os.makedirs(os.path.join(run_dir, d))
    user = os.path.join(run_dir, "user")
    open(os.path.join(user, "sa.ini"), "w").write(settings_ini(args))
    # --user-file SRC=DEST: a file into the run's user folder (#6241: ReShade's ReShade.ini and preset, reshade/...)
    for spec in getattr(args, "user_file", []):
        src, dest = spec.split("=", 1)
        os.makedirs(os.path.dirname(os.path.join(user, dest)) or user, exist_ok=True)
        shutil.copyfile(src, os.path.join(user, dest))
    rt = "/tmp/gb%d" % os.getpid()  # short: Unix socket paths stop at 108 characters
    shutil.rmtree(rt, ignore_errors=True)
    os.makedirs(rt, mode=0o700)
    ready = os.path.join(run_dir, "ready")
    frames = os.path.join(run_dir, "frames.txt")
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(HOME=os.path.join(run_dir, "home"), XDG_DATA_HOME=os.path.join(run_dir, "data"),
               XDG_CONFIG_HOME=os.path.join(run_dir, "config"), XDG_CACHE_HOME=os.path.join(run_dir, "cache"),
               XDG_RUNTIME_DIR=rt, GTASA_USER_DIR=user, GTASA_PORT_SELECT="skip", GTASA_PORT_PLAY="1",
               ALSOFT_DRIVERS="null", GTASA_RENDERER=args.renderer, GTASA_PORT_TEST_PAD=os.path.join(run_dir, "pad"))
    if menu:
        env["GTASA_PORT_VULKAN_STATS"] = "1"
        if menu == "main":
            del env["GTASA_PORT_PLAY"]
    elif shot:
        # the same game state at the same frame in any build: the clock stepped exactly SHOT_STEP_MS a frame, the
        # hook's repeatable switch, no traffic, no address randomisation (setarch -R below)
        env.update(GTASA_SCENE=scene_spec(scene), GTASA_SCENE_READY=ready, GTASA_SCENE_REPEATABLE="1",
                   GTASA_SCENE_STEP_MS=str(SHOT_STEP_MS), GTASA_SCENE_SHOT_AT=str(SHOT_AT),
                   GTASA_SCENE_SHOT_PATH=os.path.join(run_dir, "shot.bmp"))
    else:
        env.update(GTASA_SCENE=scene_spec(scene), GTASA_SCENE_READY=ready, GTASA_SCENE_BENCH=frames,
                   GTASA_SCENE_BENCH_MS=str(int(args.secs * 1000)), GTASA_PORT_RATE="1")
    if os.path.exists(RADV) and "VK_DRIVER_FILES" not in os.environ:
        env["VK_DRIVER_FILES"] = RADV
    cache = os.path.join(args.out, "cache-" + args.renderer)
    if not args.cold_cache and os.path.isdir(cache):
        # the renderer's shader and pipeline caches (the user folder's cache/) and Mesa's, from the first run of
        # this build and renderer: a player's second start, not the first
        shutil.copytree(cache, os.path.join(user, "cache"), dirs_exist_ok=True)
    env["MESA_SHADER_CACHE_DIR"] = os.path.join(user, "cache", "mesa")
    if scene and scene.get("traffic") and not shot:
        env["GTASA_SCENE_TRAFFIC"] = "1"
    if scene and scene.get("move"):
        env["GTASA_SCENE_MOVE"] = "%g %g %g" % scene["move"]
    if getattr(args, "stages", False):
        env["GTASA_SCENE_BENCH_STAGES"] = "1"
    for kv in args.env:
        k, v = kv.split("=", 1)
        env[k] = v
    sway = os.environ.get("SWAY") or shutil.which("sway")
    if not sway:
        sys.exit("no sway: set $SWAY (nix-build '<nixpkgs>' -A sway)")
    cfg = os.path.join(run_dir, "sway.cfg")
    open(cfg, "w").write("output HEADLESS-1 mode --custom %s@%dHz\nxwayland disable\ndefault_border none\n" % (
        args.size, args.refresh))
    wenv = dict(env)
    wenv.update(WLR_BACKENDS="headless", WLR_RENDERER="gles2", WLR_RENDER_DRM_DEVICE="/dev/dri/renderD128",
                WLR_LIBINPUT_NO_DEVICES="1")
    # the data folder read-only (CONTRIBUTING's rule): since gtasamf 0.7.3 its state (mods.ini, resourcepacks.ini,
    # caches) goes in the game folder, which it then only logs as read-only (STATE_READ_ONLY)
    data = os.path.abspath(args.data)
    bw = ["bwrap", "--unshare-net", "--dev-bind", "/", "/", "--dev", "/dev", "--tmpfs", "/run/udev", "--dev-bind",
          "/dev/dri", "/dev/dri", "--ro-bind", data, data, "--die-with-parent", "--"]
    procs = []

    def stop(p, wait=10):
        for sig in (signal.SIGTERM, signal.SIGKILL):
            try:
                os.killpg(p.pid, sig)
            except ProcessLookupError:
                return
            try:
                p.wait(wait)
                return
            except subprocess.TimeoutExpired:
                pass

    wst = subprocess.Popen(bw + [sway, "-c", cfg], env=wenv, start_new_session=True,
                           stdout=open(os.path.join(run_dir, "sway.log"), "w"), stderr=subprocess.STDOUT)
    procs.append(wst)
    result = dict(scene=name, ok=False)
    try:
        sock = None
        for _ in range(100):
            socks = [f for f in os.listdir(rt) if f.startswith("wayland-") and not f.endswith(".lock")]
            if socks:
                sock = socks[0]
                break
            time.sleep(0.1)
        if not sock:
            result["error"] = "no wayland socket (sway.log)"
            return result
        time.sleep(0.5)
        env["WAYLAND_DISPLAY"] = sock
        env["SDL_VIDEODRIVER"] = "wayland"
        open(os.path.join(run_dir, "pad"), "w").close()
        cmd = [args.bin, "--data", args.data]
        if shot:
            cmd = ["setarch", "-R"] + cmd
        g = subprocess.Popen(bw + cmd, env=env, start_new_session=True,
                             stdout=open(os.path.join(run_dir, "game.log"), "w"), stderr=subprocess.STDOUT,
                             cwd=run_dir)
        procs.append(g)
        other_games.own = [g.pid]
        t0 = time.time()
        if menu:
            return menu_frames(args, menu, run_dir, g, t0, result)
        if shot:
            while g.poll() is None and time.time() - t0 < args.timeout:
                if os.path.exists(ready) and open(ready).read().startswith("shot done"):
                    result["ok"] = os.path.exists(os.path.join(run_dir, "shot.bmp"))
                    break
                time.sleep(0.25)
            if not result["ok"]:
                result["error"] = "no shot"
            return result
        busy, state, started, last_check, perf, running = [], "", False, 0, None, []
        gpu = gpu_busy_files()
        while g.poll() is None and time.time() - t0 < args.timeout:
            state = open(ready).read() if os.path.exists(ready) else ""
            if state.startswith("ready") and not started:
                started = True
                if args.perf:
                    # outside bwrap (its user namespace refuses perf_event_open), attached to the game's process
                    pid = game_pid(g.pid)
                    if pid:
                        perf = subprocess.Popen(["perf", "record", "-e", "cycles:u", "-F", "400", "--call-graph",
                                                 "dwarf,32768", "--user-callchains", "-o", os.path.join(run_dir, "perf.data"), "-p",
                                                 str(pid)], stdout=open(os.path.join(run_dir, "perf.log"), "w"),
                                                stderr=subprocess.STDOUT)
            if state.startswith("bench done"):
                break
            if started and not wait_quiet.trial and time.time() - last_check >= 1:
                last_check = time.time()
                if other_games():
                    result["collided"] = True
                # the threads running machine-wide (other sandboxes' builds and games don't show in ps)
                try:
                    running.append(int(open("/proc/loadavg").read().split()[3].split("/")[0]))
                except (OSError, ValueError, IndexError):
                    pass
            if started:
                for f in gpu:
                    try:
                        busy.append(int(open(f).read()))
                    except (OSError, ValueError):
                        pass
                time.sleep(0.05)
            else:
                time.sleep(0.25)
        if perf:
            perf.send_signal(signal.SIGINT)
            try:
                perf.wait(120)
            except subprocess.TimeoutExpired:
                perf.kill()
        result["gpu_busy"] = busy
        # this run's own threads are about 5 (the main thread, the render queue's, audio, the CD stream, sway):
        # more than --max-load beyond that for most of the run is someone else's work
        if running and statistics.median(running) > args.max_load + 6 and not wait_quiet.trial:
            result["collided"] = True
            result["running_median"] = statistics.median(running)
        if not state.startswith("bench done"):
            result["error"] = "no bench (ready file: %r)" % state.strip()
            return result
        if args.shot:
            shot = os.path.join(run_dir, "shot.ppm")
            open(os.path.join(run_dir, "pad"), "a").write("screenshot %s\n" % shot)
            for _ in range(100):
                if os.path.exists(shot):
                    time.sleep(0.5)
                    break
                time.sleep(0.1)
        result["ok"] = True
        return result
    finally:
        for p in reversed(procs):
            stop(p, 30 if args.perf else 10)
        other_games.own = []
        shutil.rmtree(rt, ignore_errors=True)


def game_pid(session):
    """the game's own process in a run's session (bwrap's child)"""
    for _ in range(50):
        for d in os.listdir("/proc"):
            if not d.isdigit():
                continue
            try:
                if os.getsid(int(d)) == session and os.path.basename(os.readlink("/proc/%s/exe" % d)) == "gta_sa":
                    return int(d)
            except OSError:
                pass
        time.sleep(0.1)
    return None


def menu_frames(args, menu, run_dir, g, t0, result):
    """the menu's: the main menu shown args.menu_wait s after the start (the logos skipped), or the pause menu
    opened by Escape args.pause_wait s after the start (a new game in play, $GTASA_PORT_PLAY), its frames' times measured for args.secs from 5 s
    later, and the GPU's busy percentage"""
    log = os.path.join(run_dir, "game.log")
    pad = os.path.join(run_dir, "pad")
    while g.poll() is None and time.time() - t0 < args.menu_wait:
        time.sleep(0.25)
    if menu == "pause":
        # Escape, as the player opens it (not in the new game's intro cutscene: --pause-wait is past its end)
        while g.poll() is None and time.time() - t0 < args.pause_wait:
            time.sleep(0.25)
        open(pad, "a").write("key Escape 1\n")
        time.sleep(0.2)
        open(pad, "a").write("key Escape 0\n")
    time.sleep(5)
    if g.poll() is not None:
        result["error"] = "the game ended"
        return result
    first = sum(1 for _ in open(log, errors="replace"))
    busy, t = [], time.time()
    gpu = gpu_busy_files()
    while time.time() - t < args.secs:
        if not args.trial and other_games():
            result["collided"] = True
        for f in gpu:
            try:
                busy.append(int(open(f).read()))
            except (OSError, ValueError):
                pass
        time.sleep(0.05)
    if args.shot:
        open(pad, "a").write("screenshot %s\n" % os.path.join(run_dir, "shot.ppm"))
        time.sleep(2)
    lines = open(log, errors="replace").read().splitlines()[first:]
    ms = []
    for line in lines:
        if "vkstats: frame" in line and " ms " in line:
            ms.append(float(line.split(" ms ")[1].split()[0]))
    if not ms:
        result["error"] = "no vkstats lines (Vulkan only)"
        return result
    open(os.path.join(run_dir, "frames.txt"), "w").write("\n".join("%.3f" % x for x in ms) + "\n")
    result.update(ok=True, gpu_busy=busy, frames=len(ms), median_ms=statistics.median(ms),
                  mean_ms=statistics.fmean(ms), fps=1000.0 / statistics.fmean(ms), p99_ms=pct(ms, 99),
                  gpu_busy_median=statistics.median(busy) if busy else None)
    return result


def menu(args):
    args.bin = os.path.abspath(args.bin)
    args.data = os.path.abspath(args.data)
    args.cold_cache, args.perf = False, False
    os.makedirs(args.out, exist_ok=True)
    results = []
    for which in args.which.split(","):
        for i in range(args.runs):
            run_dir = os.path.join(args.out, "%s-%d" % (which, i))
            for attempt in range(4):
                lockf = open(LOCK, "a")
                wait_quiet(args.max_load)
                fcntl.flock(lockf, fcntl.LOCK_EX)
                try:
                    wait_quiet(args.max_load)
                    r = one_run(args, which, None, run_dir, menu=which)
                    others = other_games() or r.get("collided")
                finally:
                    fcntl.flock(lockf, fcntl.LOCK_UN)
                if r["ok"] and others and not args.trial:
                    print("  %s-%d: another game started during the run, again" % (which, i), flush=True)
                    continue
                if not r["ok"]:
                    print("  %s-%d: %s" % (which, i, r.get("error")), flush=True)
                    continue
                keep_cache(args, run_dir)
                r.pop("gpu_busy", None)
                r.update(menu=which, run=i)
                results.append(r)
                print("  %s-%d: %.1f fps (median frame %.2f ms, p99 %.2f), GPU busy %s%%" % (
                    which, i, r["fps"], r["median_ms"], r["p99_ms"], r["gpu_busy_median"]), flush=True)
                break
    json.dump(dict(bin=args.bin, size=args.size, settings=args.settings, set=args.set, runs=results),
              open(os.path.join(args.out, "menu.json"), "w"), indent=1)
    for which in args.which.split(","):
        rs = [r for r in results if r["menu"] == which]
        if rs:
            fps = [r["fps"] for r in rs]
            busy = [r["gpu_busy_median"] for r in rs if r["gpu_busy_median"] is not None]
            print("%s menu: %.1f fps (runs %.1f-%.1f), GPU busy %s%%" % (
                which, statistics.median(fps), min(fps), max(fps), statistics.median(busy) if busy else "-"))


SHOT_STEP_MS = 20
SHOT_AT = 60


def shots(args):
    """each scene once with the same game state at the same frame (shot.bmp), for comparing builds' output"""
    if args.ssh:
        return shots_windows(args)
    args.bin = os.path.abspath(args.bin)
    args.data = os.path.abspath(args.data)
    args.cold_cache, args.perf = True, False
    # the streaming's per-frame budget is wall-clock time (StreamingBudgetMs): PC's one batch a frame instead, so the
    # same models are in at the same frame
    if not any(kv.startswith("StreamingBudgetMs=") for kv in args.set):
        args.set.append("StreamingBudgetMs=0")
    os.makedirs(args.out, exist_ok=True)
    for name in (args.scenes.split(",") if args.scenes else list(SCENES)):
        run_dir = os.path.join(args.out, name)
        lockf = open(LOCK, "a")
        fcntl.flock(lockf, fcntl.LOCK_EX)
        try:
            r = one_run(args, name, SCENES[name], run_dir, shot=True)
        finally:
            fcntl.flock(lockf, fcntl.LOCK_UN)
        print("  %s: %s" % (name, "shot" if r["ok"] else r.get("error")), flush=True)


def compare(args):
    """the shots of two builds compared: the pixels that differ, and a picture of the difference (x8)"""
    worst = 0
    for name in sorted(os.listdir(args.a)):
        a = os.path.join(args.a, name, "shot.bmp")
        b = os.path.join(args.b, name, "shot.bmp")
        if not (os.path.exists(a) and os.path.exists(b)):
            continue
        r = subprocess.run(["magick", "compare", "-metric", "AE", a, b, os.path.join(args.b, name, "diff.png")],
                           capture_output=True, text=True)
        try:
            ae = int(float(r.stderr.split()[0]))
        except (ValueError, IndexError):
            ae = -1
        worst = max(worst, ae)
        print("%-16s %s pixels differ" % (name, ae), flush=True)
    return worst


def load_frames(path, stages=None):
    """the lines' fields; with stages a list, each line's stage fields (after "S") into it too (None for a line
    without them)"""
    rows = []
    for line in open(path):
        if line.startswith("#") or not line.strip():
            continue
        main, _, staged = line.partition(" S ")
        rows.append([float(x) for x in main.split()])
        if stages is not None:
            stages.append([float(x) for x in staged.split()] if staged.strip() else None)
    return rows


def summarise_stages(stage_rows):
    """each stage's mean a frame: the main thread's ms, the render queue thread's ms, the GPU's ms (its total over
    the frames it timed) and the draws"""
    rows = [r for r in stage_rows if r and len(r) >= 4 * len(STAGES) + 1]
    if not rows:
        return None
    n = len(STAGES)
    gpu_frames = sum(r[3 * n] for r in rows)
    out = {}
    for i, name in enumerate(STAGES):
        out[name] = dict(cpu=statistics.fmean(r[i] for r in rows), rt=statistics.fmean(r[n + i] for r in rows),
                         gpu=sum(r[2 * n + i] for r in rows) / gpu_frames if gpu_frames else None,
                         draws=statistics.fmean(r[3 * n + 1 + i] for r in rows))
    return out


def pct(values, p):
    v = sorted(values)
    if not v:
        return 0.0
    k = (len(v) - 1) * p / 100.0
    lo = int(k)
    hi = min(lo + 1, len(v) - 1)
    return v[lo] + (v[hi] - v[lo]) * (k - lo)


def summarise_run(run_dir, gpu_busy=None):
    stage_rows = []
    rows = load_frames(os.path.join(run_dir, "frames.txt"), stage_rows)
    names = command_names()
    n = len(COLUMNS)
    col = {c: [r[i] for r in rows] for i, c in enumerate(COLUMNS)}
    wall = col["wall"]
    s = dict(frames=len(rows), median_ms=statistics.median(wall), mean_ms=statistics.fmean(wall),
             p99_ms=pct(wall, 99), p1_ms=pct(wall, 1), max_ms=max(wall), fps=1000.0 / statistics.fmean(wall),
             cpu_ms=statistics.median(col["cpu"]), queuewait_ms=statistics.median(col["queuewait"]),
             queuewait_mean_ms=statistics.fmean(col["queuewait"]), cdwait_mean_ms=statistics.fmean(col["cdwait"]),
             cdkb_per_frame=statistics.fmean(col["cdkb"]), vehicles=statistics.median(col["vehicles"]),
             peds=statistics.median(col["peds"]))
    s["phases_ms"] = {p: statistics.fmean(col[p]) for p in PHASES}
    cmds = {}
    for i, cname in enumerate(names):
        vals = [r[n + i] for r in rows if len(r) > n + i]
        if vals and max(vals) > 0:
            cmds[cname] = statistics.fmean(vals)
    s["commands_per_frame"] = cmds
    stages = summarise_stages(stage_rows)
    if stages:
        s["stages_ms"] = stages
    d3d9 = {}
    for i, dname in enumerate(D3D9_NAMES):
        vals = [r[n + 64 + i] for r in rows if len(r) > n + 64 + i]
        if vals and max(vals) > 0:
            d3d9[dname] = statistics.fmean(vals)
    if d3d9:
        s["d3d9_per_frame"] = d3d9
    if isinstance(gpu_busy, dict):  # Windows: by adapter, the busiest taken
        # WMI's formatted counter reads 0 at every other look (two looks within its refresh): those are left out
        s["gpu_busy_by_adapter"] = {k: statistics.median([x for x in v if x > 0] or [0]) for k, v in gpu_busy.items()
                                    if v}
        if s["gpu_busy_by_adapter"]:
            s["gpu_busy_median"] = max(s["gpu_busy_by_adapter"].values())
    elif gpu_busy:
        s["gpu_busy_median"] = statistics.median(gpu_busy)
    return s


def keep_cache(args, run_dir):
    """the run's renderer and Mesa caches kept for the next runs (each run adds what it made)"""
    if not args.cold_cache and not args.ssh:
        shutil.copytree(os.path.join(run_dir, "user", "cache"), os.path.join(args.out, "cache-" + args.renderer),
                        dirs_exist_ok=True)


def run(args):
    os.makedirs(args.out, exist_ok=True)
    scenes = args.scenes.split(",") if args.scenes else list(SCENES)
    if not args.ssh:
        args.bin = os.path.abspath(args.bin)
    args.data = os.path.abspath(args.data)
    meta = dict(bin=args.bin, renderer=args.renderer, size=args.size, settings=args.settings,
                set=args.set, env=args.env, secs=args.secs, runs=args.runs, label=args.label or os.path.basename(
                    os.path.normpath(args.out)), when=time.strftime("%Y-%m-%d %H:%M"), uname=os.uname().release)
    try:
        if args.ssh:
            raise OSError
        meta["vulkan"] = subprocess.run(["vulkaninfo", "--summary"], capture_output=True, text=True,
                                        timeout=20).stdout.split("Devices:")[-1][:600]
    except (OSError, subprocess.TimeoutExpired):
        pass
    results_path = os.path.join(args.out, "results.json")
    results = json.load(open(results_path)) if os.path.exists(results_path) else dict(meta=meta, runs=[])
    results["meta"] = meta
    if args.ssh:
        windows_setup(args)
        meta.update(ssh=args.ssh, uname="windows")
    if not args.cold_cache and args.warm:
        # one unmeasured run to fill the shader and pipeline caches
        print("warming the shader caches (a run of each scene)", flush=True)
        with measure_lock(args):
            for name in scenes:
                if one_run_any(args, name, SCENES[name], os.path.join(args.out, "warm"))["ok"]:
                    keep_cache(args, os.path.join(args.out, "warm"))
                cooldown(args)
    for name in scenes:
        for i in range(args.first_run, args.first_run + args.runs):
            run_dir = os.path.join(args.out, "%s-%d" % (name, i))
            # Windows: a run is never made again (a hung window is left on the PC's screen otherwise)
            for attempt in range(1 if args.trial or args.ssh else 4):
                with measure_lock(args):
                    t = time.time()
                    r = one_run_any(args, name, SCENES[name], run_dir)
                    others = False if args.ssh else other_games() or r.get("collided")
                cooldown(args)
                if r.get("busy"):
                    sys.exit("bench.py: %s" % r["error"])
                if r["ok"] and others and not args.trial:
                    print("  %s-%d: another game or a build ran during the run (%s running threads), again" % (
                        name, i, r.get("running_median", "-")), flush=True)
                    continue
                if not r["ok"]:
                    print("  %s-%d: %s" % (name, i, r.get("error")), flush=True)
                    continue
                keep_cache(args, run_dir)
                s = summarise_run(run_dir, r.get("gpu_busy"))
                s.update(scene=name, run=i, secs=time.time() - t)
                if r.get("cpu_perf"):
                    s["cpu_perf_median"] = statistics.median(r["cpu_perf"])
                if r.get("gpu_names"):
                    s["gpu_names"] = r["gpu_names"]
                if r.get("pc"):
                    s["pc"] = r["pc"]
                results["runs"] = [x for x in results["runs"] if not (x["scene"] == name and x["run"] == i)]
                results["runs"].append(s)
                json.dump(results, open(results_path, "w"), indent=1)
                print("  %s-%d: median %.2f ms (%.0f fps), p99 %.2f, cpu %.2f, queue wait %.2f, gpu busy %s" % (
                    name, i, s["median_ms"], 1000 / s["median_ms"], s["p99_ms"], s["cpu_ms"], s["queuewait_ms"],
                    s.get("gpu_busy_median", "-")), flush=True)
                break
    print(table([args.out]))


@contextlib.contextmanager
def measure_lock(args):
    """the GPU lock and a quiet machine, for a measurement here; nothing for one on another PC (--ssh)"""
    if args.ssh:
        yield
        return
    lockf = open(LOCK, "a")
    wait_quiet(args.max_load)
    fcntl.flock(lockf, fcntl.LOCK_EX)
    try:
        wait_quiet(args.max_load)  # someone may have started while we waited for the lock
        yield
    finally:
        fcntl.flock(lockf, fcntl.LOCK_UN)


def cooldown(args):
    if args.cooldown > 0:
        time.sleep(args.cooldown)


def one_run_any(args, name, scene, run_dir):
    return one_run_windows(args, name, scene, run_dir) if args.ssh else one_run(args, name, scene, run_dir)


# ---- Windows over ssh (--ssh) ----

# the run script on the PC (copied to --remote by windows_setup)
WIN_RUN_PS1 = os.path.join(os.path.dirname(os.path.abspath(__file__)), "bench-run.ps1")


WIN_PATH = re.compile(r"^[A-Za-z]:\\[^'\"`$%;&|<>\r\n]+$")  # X:\..., nothing PowerShell or cmd would read
WIN_NAME = re.compile(r"^[A-Za-z0-9._-]+$")


def windows_arguments(args):
    """--ssh's paths: --remote (the runs' folder, which each run's folder is under and cleared in) and --bin absolute
    X:\\... paths, not a drive's root, and --label a plain name, so nothing reaches the PC's PowerShell but a path"""
    if not args.remote or not args.label:
        sys.exit("bench.py: --ssh needs --remote and --label")
    for what, path in (("--remote", args.remote), ("--bin", args.bin)):
        if not WIN_PATH.match(path) or ".." in path.split("\\"):
            sys.exit("bench.py: %s must be an absolute X:\\... path without quotes or .. (%r)" % (what, path))
    if len(args.remote.rstrip("\\")) <= 2:
        sys.exit("bench.py: --remote can't be a drive's root (%r)" % args.remote)
    args.remote = args.remote.rstrip("\\")
    if not WIN_NAME.match(args.label):
        sys.exit("bench.py: --label must be letters, digits, '.', '_' or '-' with --ssh (%r)" % args.label)
    for name in (args.scenes.split(",") if args.scenes else []):
        if name not in SCENES:
            sys.exit("bench.py: no scene %r" % name)


def ssh_command(args):
    cmd = ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=20"]
    if args.ssh_key:
        cmd += ["-i", os.path.expanduser(args.ssh_key), "-o", "IdentitiesOnly=yes"]
    return cmd + [args.ssh]


def scp(args, sources, target):
    cmd = ["scp", "-q", "-o", "BatchMode=yes"]
    if args.ssh_key:
        cmd += ["-i", os.path.expanduser(args.ssh_key), "-o", "IdentitiesOnly=yes"]
    return subprocess.run(cmd + sources + [target], capture_output=True, text=True)


def remote(args, command, timeout=60):
    return subprocess.run(ssh_command(args) + [command], capture_output=True, text=True, timeout=timeout,
                          errors="replace")


def scp_path(path):
    """a Windows path as scp's remote side takes it (C:/folder/file)"""
    return path.replace("\\", "/")


def windows_setup(args):
    """the run script in --remote, and the run folders' parent"""
    local = os.path.join(args.out, "windows")
    os.makedirs(local, exist_ok=True)
    open(os.path.join(local, "bench-run.ps1"), "w", newline="\r\n").write(open(WIN_RUN_PS1).read())
    r = remote(args, 'powershell -NoProfile -Command "New-Item -ItemType Directory -Force \'%s\' | Out-Null"' % (
        args.remote + "\\runs\\" + args.label))
    if r.returncode:
        sys.exit("bench.py: ssh %s: %s" % (args.ssh, r.stderr.strip()))
    r = scp(args, [os.path.join(local, "bench-run.ps1")],
            "%s:%s/" % (args.ssh, scp_path(args.remote)))
    if r.returncode:
        sys.exit("bench.py: scp: %s" % r.stderr.strip())


def one_run_windows(args, name, scene, run_dir, shot=False):
    """a scene's run on the Windows PC (the module's docstring): its frames.txt and log.txt in run_dir"""
    shutil.rmtree(run_dir, ignore_errors=True)
    os.makedirs(run_dir)
    rdir = "%s\\runs\\%s\\%s" % (args.remote, args.label, os.path.basename(run_dir))
    env = dict(GTASA_SCENE=scene_spec(scene), GTASA_SCENE_READY=rdir + "\\ready",
               GTASA_SCENE_BENCH=rdir + "\\frames.txt", GTASA_SCENE_BENCH_MS=str(int(args.secs * 1000)),
               GTASA_PORT_RATE="1", GTASA_SCENE_NODIALOG="1", GTASA_SCENE_NOINTRO="1",
               GTASA_SCENE_USERDIR=rdir + "\\user", GTASA_USER_DIR=rdir + "\\user",  # the caches' too
               GTASA_SCENE_RENDERER=args.renderer,
               GTASA_PORT_LOG=rdir + "\\log.txt", ALSOFT_DRIVERS="null")
    if shot:
        del env["GTASA_SCENE_BENCH"], env["GTASA_SCENE_BENCH_MS"]
        env.update(GTASA_SCENE_REPEATABLE="1", GTASA_SCENE_STEP_MS=str(SHOT_STEP_MS), GTASA_SCENE_SHOT_AT=str(SHOT_AT),
                   GTASA_SCENE_SHOT_PATH=rdir + "\\shot.bmp")
    elif scene.get("traffic"):
        env["GTASA_SCENE_TRAFFIC"] = "1"
    if scene.get("move"):
        env["GTASA_SCENE_MOVE"] = "%g %g %g" % scene["move"]
    if getattr(args, "stages", False) and not shot:
        env["GTASA_SCENE_BENCH_STAGES"] = "1"
    for kv in args.env:
        k, v = kv.split("=", 1)
        env[k] = v
    open(os.path.join(run_dir, "env.txt"), "w", newline="\r\n").write("".join("%s=%s\n" % kv for kv in env.items()))
    open(os.path.join(run_dir, "sa.ini"), "w", newline="\r\n").write(settings_ini(args))
    result = dict(scene=name, ok=False)
    r = remote(args, 'powershell -NoProfile -Command "Remove-Item -Recurse -Force \'%s\' -ErrorAction '
                     'SilentlyContinue; New-Item -ItemType Directory -Force \'%s\\user\' | Out-Null"' % (rdir, rdir))
    r = scp(args, [os.path.join(run_dir, "env.txt")], "%s:%s/env.txt" % (args.ssh, scp_path(rdir)))
    r2 = scp(args, [os.path.join(run_dir, "sa.ini")], "%s:%s/user/sa.ini" % (args.ssh, scp_path(rdir)))
    if r.returncode or r2.returncode:
        result["error"] = "scp: %s%s" % (r.stderr.strip(), r2.stderr.strip())
        return result
    # --user-file SRC=DEST, as the Linux runs': into the run's user folder (DEST with / between its folders)
    for spec in getattr(args, "user_file", []):
        src, dest = spec.split("=", 1)
        if not WIN_NAME.match(dest.replace("/", "")) or ".." in dest.split("/"):
            result["error"] = "--user-file: a plain relative DEST (%r)" % dest
            return result
        folder = os.path.dirname(dest).replace("/", "\\")
        if folder:
            remote(args, 'powershell -NoProfile -Command "New-Item -ItemType Directory -Force \'%s\\user\\%s\' | '
                         'Out-Null"' % (rdir, folder))
        r = scp(args, [src], "%s:%s/user/%s" % (args.ssh, scp_path(rdir), dest))
        if r.returncode:
            result["error"] = "scp: %s" % r.stderr.strip()
            return result
    cache = "" if args.cold_cache else "%s\\cache-%s-%s" % (args.remote, args.label, args.renderer)
    try:
        out = remote(args, 'powershell -NoProfile -ExecutionPolicy Bypass -File "%s\\bench-run.ps1" -dir "%s" '
                           '-exe "%s" -cache "%s" -secs %d -loadTimeout %d%s' % (
                               args.remote, rdir, args.bin, cache, int(args.secs), int(args.load_timeout),
                               (' -wpr "%s\\cpu.etl"' % rdir if args.wpr else "") +
                               (' -done "shot done"' if shot else "")),
                     timeout=args.load_timeout + 2 * 90 + args.secs + 120)
    except subprocess.TimeoutExpired:
        result["error"] = "the run script didn't end"
        return result
    lines = [l.strip() for l in out.stdout.splitlines() if l.startswith("bench-run: ")]
    open(os.path.join(run_dir, "bench-run.txt"), "w").write(out.stdout + out.stderr)
    gpu = {}
    for l in lines:
        word = l[len("bench-run: "):]
        if word.startswith("busy"):
            result.update(error=word, busy=True)
            return result
        if word.startswith("gpu ") and len(word.split()) >= 3:
            _, luid, vals = word.split(None, 2)
            gpu[luid] = [float(x) for x in vals.split(",") if x]
        elif word.startswith("cpuperf "):
            result["cpu_perf"] = [float(x) for x in word.split()[1].split(",") if x] if len(word.split()) > 1 else []
        elif word.startswith("load before ") or word.startswith("power "):
            result.setdefault("pc", []).append(word)
        elif word.startswith("gpuname "):
            result.setdefault("gpu_names", []).append(word[len("gpuname "):])
    for f in ("shot.bmp",) if shot else ("frames.txt", "log.txt", "ready"):
        scp(args, ["%s:%s/%s" % (args.ssh, scp_path(rdir), f)], os.path.join(run_dir, f))
    result["gpu_busy"] = gpu
    if not any(l.endswith("result ok") for l in lines) or not os.path.exists(
            os.path.join(run_dir, "shot.bmp" if shot else "frames.txt")):
        result["error"] = "; ".join(l[len("bench-run: "):] for l in lines if " result " in l or " state " in l) or \
            out.stderr.strip()[-300:]
        return result
    result["ok"] = True
    return result


def shots_windows(args):
    """shots on the Windows PC (--ssh): the same switches as here but the address randomisation's, which Windows
    keeps; the CD stream's repeatable reads are the Linux port's, so compare a change's shots with two of main's"""
    if not any(kv.startswith("StreamingBudgetMs=") for kv in args.set):
        args.set.append("StreamingBudgetMs=0")
    args.cold_cache, args.wpr, args.secs = True, False, 10
    windows_setup(args)
    os.makedirs(args.out, exist_ok=True)
    for name in (args.scenes.split(",") if args.scenes else list(SCENES)):
        run_dir = os.path.join(args.out, name)
        r = one_run_windows(args, name, SCENES[name], run_dir, shot=True)
        if r.get("busy"):
            sys.exit("bench.py: %s" % r["error"])
        print("  %s: %s" % (name, "shot" if r["ok"] else r.get("error")), flush=True)
        cooldown(args)


def scene_rows(results):
    by = {}
    for r in results["runs"]:
        by.setdefault(r["scene"], []).append(r)
    return by


def table(dirs):
    out = []
    data = [json.load(open(os.path.join(d, "results.json"))) for d in dirs]
    scenes = []
    for d in data:
        for s in scene_rows(d):
            if s not in scenes:
                scenes.append(s)
    head = "| scene | " + " | ".join("%s: median ms (min-max of runs), fps, p99 ms, gpu busy" % d["meta"]["label"]
                                     for d in data) + " |"
    out.append(head)
    out.append("|---|" + "---|" * len(data))
    for s in scenes:
        cells = []
        for d in data:
            runs = scene_rows(d).get(s, [])
            if not runs:
                cells.append("-")
                continue
            med = [r["median_ms"] for r in runs]
            m = statistics.median(med)
            busy = [r["gpu_busy_median"] for r in runs if "gpu_busy_median" in r]
            cells.append("%.2f (%.2f-%.2f), %.0f, %.2f, %s" % (
                m, min(med), max(med), 1000 / m, statistics.median(r["p99_ms"] for r in runs),
                "%.0f%%" % statistics.median(busy) if busy else "-"))
        out.append("| %s | %s |" % (s, " | ".join(cells)))
    # the phases, the main thread and the draws of the last directory's runs
    out.append("")
    for d in data:
        out.append("%s (%s, %s, %s): mean ms a frame by phase, the main thread's CPU, its wait on the render queue, "
                   "draws a frame" % (d["meta"]["label"], d["meta"]["renderer"], d["meta"]["size"],
                                      os.path.basename(d["meta"]["bin"])))
        out.append("")
        out.append("| scene | " + " | ".join(PHASES) + " | cpu | queue wait | cd wait | draws | shader selects | "
                   "texture selects | vehicles | peds |")
        out.append("|---|" + "---|" * (len(PHASES) + 9))
        for s, runs in scene_rows(d).items():
            ph = {p: statistics.median(r["phases_ms"][p] for r in runs) for p in PHASES}
            c = lambda k: statistics.median(r["commands_per_frame"].get(k, 0) for r in runs)
            out.append("| %s | %s | %.2f | %.2f | %.2f | %.0f | %.0f | %.0f | %.0f | %.0f |" % (
                s, " | ".join("%.2f" % ph[p] for p in PHASES), statistics.median(r["cpu_ms"] for r in runs),
                statistics.median(r["queuewait_mean_ms"] for r in runs),
                statistics.median(r["cdwait_mean_ms"] for r in runs),
                c("rqDrawIndexed") + c("rqDrawNonIndexed"), c("rqSelectShader"), c("rqSelectTexture"),
                statistics.median(r["vehicles"] for r in runs), statistics.median(r["peds"] for r in runs)))
        out.append("")
        # stagetimes: each scene's render stages (run --stages), the runs' medians
        for s, runs in scene_rows(d).items():
            runs = [r for r in runs if r.get("stages_ms")]
            if not runs:
                continue
            out.append("%s, %s: mean a frame by render stage (main thread, render queue thread, GPU)" % (
                d["meta"]["label"], s))
            out.append("")
            out.append("| stage | cpu ms | rt ms | gpu ms | draws |")
            out.append("|---|---|---|---|---|")
            total = dict(cpu=0.0, rt=0.0, gpu=0.0, draws=0.0)
            for name in STAGES:
                v = {}
                for k in ("cpu", "rt", "gpu", "draws"):
                    vals = [r["stages_ms"][name][k] for r in runs if r["stages_ms"][name][k] is not None]
                    v[k] = statistics.median(vals) if vals else None
                    if v[k] is not None:
                        total[k] += v[k]
                out.append("| %s | %.2f | %.2f | %s | %.0f |" % (
                    name, v["cpu"], v["rt"], "%.2f" % v["gpu"] if v["gpu"] is not None else "-", v["draws"]))
            out.append("| frame | %.2f | %.2f | %.2f | %.0f |" % (total["cpu"], total["rt"], total["gpu"],
                                                                  total["draws"]))
            out.append("")
    return "\n".join(out)


def main():
    # a SIGTERM ends the run through its finally: the game and its sway go with it
    signal.signal(signal.SIGTERM, lambda *_: sys.exit("bench.py: terminated"))
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="what", required=True)
    r = sub.add_parser("run")
    r.add_argument("--bin", required=True)
    r.add_argument("--data", default=GAME)
    r.add_argument("--out", required=True)
    r.add_argument("--scenes", default="")
    r.add_argument("--runs", type=int, default=3)
    r.add_argument("--first-run", type=int, default=0,
                   help="the first run's number: runs of two builds made in turn (A B A B) into their folders add up")
    r.add_argument("--renderer", default="vulkan", choices=("vulkan", "gles2", "d3d9", "opengl", "d3d11", "d3d12"),
                   help="d3d9 and opengl: Windows (--ssh)")
    r.add_argument("--size", default="2560x1440")
    r.add_argument("--refresh", type=int, default=60, help="the headless display's refresh rate (Hz)")
    r.add_argument("--settings", default="user", help="user (the player's sa.ini, read only), default or a file")
    r.add_argument("--set", action="append", default=[], help="Key=Value of sa.ini's [Display] or [Game]")
    r.add_argument("--env", action="append", default=[], help="K=V for the game")
    r.add_argument("--user-file", action="append", default=[], help="SRC=DEST: a file into the run's user folder")
    r.add_argument("--secs", type=float, default=20, help="game seconds measured a run, after the warm-up")
    r.add_argument("--timeout", type=float, default=600)
    r.add_argument("--max-load", type=float, default=12.0, help="wait while more threads than this are running (other builds)")
    r.add_argument("--perf", action="store_true", help="perf record -g over the measured part")
    r.add_argument("--shot", action="store_true", help="a screenshot (shot.ppm) after the measured part")
    r.add_argument("--stages", action="store_true",
                   help="the render stages' times in each frame's line too (GTASA_SCENE_BENCH_STAGES)")
    r.add_argument("--cold-cache", action="store_true", help="no shader cache kept between runs")
    r.add_argument("--warm", action="store_true", help="an unmeasured run first, to fill the shader caches")
    r.add_argument("--label", default="")
    r.add_argument("--cooldown", type=float, default=0, help="seconds between runs (a laptop's heat)")
    r.add_argument("--ssh", default="", help="USER@HOST: the runs on that Windows PC (the module's docstring)")
    r.add_argument("--ssh-key", default="", help="the ssh key for --ssh")
    r.add_argument("--remote", default="", help="--ssh: the PC's folder for the runs (C:\\...)")
    r.add_argument("--load-timeout", type=float, default=120, help="--ssh: seconds from the start to the scene")
    r.add_argument("--wpr", action="store_true", help="--ssh: wpr's CPU profile of the measured part (cpu.etl, "
                   "left on the PC: xperf or WPA read it)")
    r.add_argument("--trial", action="store_true",
                   help="a try of the scenes (their shots), not a measurement: no wait for other games or the load")
    m = sub.add_parser("menu", help="the main menu's and the pause menu's frame rate and GPU load (Vulkan)")
    m.add_argument("--bin", required=True)
    m.add_argument("--data", default=GAME)
    m.add_argument("--out", required=True)
    m.add_argument("--which", default="main,pause")
    m.add_argument("--runs", type=int, default=3)
    m.add_argument("--renderer", default="vulkan", choices=("vulkan",))
    m.add_argument("--size", default="2560x1440")
    m.add_argument("--refresh", type=int, default=60, help="the headless display's refresh rate (Hz)")
    m.add_argument("--settings", default="user")
    m.add_argument("--set", action="append", default=[])
    m.add_argument("--env", action="append", default=[])
    m.add_argument("--user-file", action="append", default=[], help="SRC=DEST: a file into the run's user folder")
    m.add_argument("--secs", type=float, default=15)
    m.add_argument("--menu-wait", type=float, default=40, help="seconds from the start to the menu (or Escape)")
    m.add_argument("--pause-wait", type=float, default=240,
                   help="seconds from the start to Escape: after the new game's intro cutscene")
    m.add_argument("--timeout", type=float, default=600)
    m.add_argument("--max-load", type=float, default=12.0)
    m.add_argument("--shot", action="store_true")
    m.add_argument("--trial", action="store_true")
    sh = sub.add_parser("shots", help="each scene's frame at a fixed game state (to compare builds' output)")
    sh.add_argument("--bin", required=True)
    sh.add_argument("--data", default=GAME)
    sh.add_argument("--out", required=True)
    sh.add_argument("--scenes", default="")
    sh.add_argument("--renderer", default="vulkan", choices=("vulkan", "gles2", "d3d9", "opengl", "d3d11", "d3d12"))
    sh.add_argument("--size", default="2560x1440")
    sh.add_argument("--refresh", type=int, default=60)
    sh.add_argument("--settings", default="user")
    sh.add_argument("--set", action="append", default=[])
    sh.add_argument("--env", action="append", default=[])
    sh.add_argument("--user-file", action="append", default=[], help="SRC=DEST: a file into the run's user folder")
    sh.add_argument("--timeout", type=float, default=600)
    sh.add_argument("--ssh", default="")
    sh.add_argument("--ssh-key", default="")
    sh.add_argument("--remote", default="")
    sh.add_argument("--label", default="")
    sh.add_argument("--load-timeout", type=float, default=120)
    sh.add_argument("--cooldown", type=float, default=0)
    cp = sub.add_parser("compare", help="two shots folders compared, pixel for pixel")
    cp.add_argument("a")
    cp.add_argument("b")
    rp = sub.add_parser("report")
    rp.add_argument("dirs", nargs="+")
    sub.add_parser("scenes")
    args = p.parse_args()
    if args.what == "run":
        if args.ssh:
            windows_arguments(args)
        wait_quiet.trial = args.trial
        run(args)
    elif args.what == "menu":
        wait_quiet.trial = args.trial
        menu(args)
    elif args.what == "shots":
        if args.ssh:
            windows_arguments(args)
        shots(args)
    elif args.what == "compare":
        sys.exit(1 if compare(args) else 0)
    elif args.what == "report":
        print(table(args.dirs))
    else:
        for name, s in SCENES.items():
            print("%s: GTASA_SCENE='%s'%s%s" % (name, scene_spec(s), " traffic" if s.get("traffic") else "",
                                                " move %s" % (s["move"],) if s.get("move") else ""))


if __name__ == "__main__":
    main()
