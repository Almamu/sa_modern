# 2026-12-31: the data fix packs from the game folder on every platform: the ports' copy notes go (datafix1b)

**Done**
- gtasamf 0.7.3 (#6231) reads `resourcepacks/` from the game folder on Linux and macOS too, as on Windows. So the
  release's two packs install by unpacking the release into the game folder, on every platform.
- **Removed:**
  - the ports' "also copy the packs into the user folder" notes (the release texts, the README, the quickstart,
    docs/saves.md);
  - `save-roundtrip.py full`'s links of the packs into each run's user folder.

**Checked** (Linux x86-64, the scene-hooked build at gtasamf 176fc2c, headless sway with Vulkan; scratch HOME, XDG and
GTASA_USER_DIR, no input, no audio; the packs in the scratch game farm's own `resourcepacks/`, nothing in the user
folder):
- The packs are found in the game folder. Their data files and entries are served, and the map pack is refused
  under the PS2 set. The pull request has the lines.
