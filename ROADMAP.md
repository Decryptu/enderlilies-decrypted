# Roadmap

Ordered milestones, current status, and standing scope decisions for **Ender Lilies Decrypted**. Keep this file updated as milestones complete so any contributor immediately knows the next task.

## Goal

Finish, modernize, and enhance the abandoned *Ender Lilies* Archipelago randomizer: an up-to-date `enderlilies.apworld` (Archipelago `0.6.8+`), a standalone native UE4 Win64 mod (no LiveSplit required) with in-game Archipelago UI/chat/hints/DeathLink and QoL features, PopTracker/Universal Tracker integration, and a self-hosted GitHub Pages player hub.

## Current Status

- **Completed:**
  - **M0 — Repository scaffold & upstream references:** repo layout, `.githooks/` + `tools/check_public_metadata.py`, and `tools/fetch_references.py` cloning `Trexounay/EnderLilies.Archipelago` (`enderlilies` branch, tag `enderlilies-v0.8`), `Trexounay/EnderLilies.Randomizer` (UE4 C++ `xinput1_3.dll` mod + LiveSplit client), and `lurch9229/ender-lilies-poptracker` into gitignored `local/reference/`.
- **Next up (start here):**
  - **M1.1 — Audit upstream codebase & current Steam binary:** inspect `local/reference/EnderLilies.Archipelago/worlds/enderlilies/` and `local/reference/EnderLilies.Randomizer/EnderLilies.Game/`, document what works, what is broken or unfinished on modern Archipelago (`0.6.8+`) and the current Steam UE4 Shipping binary (`EnderLiliesSteam-Win64-Shipping.exe`), and write `docs/UPSTREAM_AUDIT.md`.

---

## Milestones

### M1 — Upstream Audit & Clean Baseline Import
- [ ] **M1.1** Audit `local/reference/EnderLilies.Archipelago/worlds/enderlilies/` (items, locations, regions, rules, options, entrance randomizer, `DataExtractor.py`) and `local/reference/EnderLilies.Randomizer/EnderLilies.Game/` (UE4 `SDK/`, `UnrealFunctions.cpp`, `Randomizer.cpp`, `SharedMemory.cpp`, `xinput.cpp`). Document findings, broken APIs/offsets, and missing features in `docs/UPSTREAM_AUDIT.md`.
- [ ] **M1.2** Import `worlds/enderlilies/` into `apworld/enderlilies/` and add build/test scripts (`tools/build_apworld.py`, `tools/test_apworld.py`) targeting Archipelago `0.6.8+`.
- [ ] **M1.3** Import and verify the C++ UE4 mod baseline (`EnderLilies.Game/`) into `mod/` with a clean CMake or MSBuild build configuration, verifying it compiles and loads cleanly into the current Steam `EnderLiliesSteam-Win64-Shipping.exe`.

### M2 — Modernize `apworld/enderlilies/` for Archipelago `0.6.8+`
- [ ] **M2.1** Migrate deprecated Archipelago APIs (`Options`, `World`, `Rule` helpers, `WebWorld`, YAML/slot data) so `enderlilies.apworld` loads cleanly and passes strict `0.6.8+` tests.
- [ ] **M2.2** Audit and fix logic, entrance randomizer edge cases, starting locations, progressive aptitudes, relic slot costs, and goal conditions (Endings A, B, C, and custom goals).
- [ ] **M2.3** Add automated generation & logic tests (`pytest`) covering solo, multiworld, and every major option combination.

### M3 — Standalone Native UE4 Mod (Drop LiveSplit)
- [ ] **M3.1** Verify all UE4 object/function hooks and memory patterns in `mod/` against the current Steam build (`EnderLiliesSteam-Win64-Shipping.exe`), replacing fragile hardcoded offsets with pattern scans / UE4 reflection where possible.
- [ ] **M3.2** Embed a native C++ Archipelago WebSocket client directly inside `mod/` (removing the LiveSplit + shared-memory C# bridge completely).
- [ ] **M3.3** Add an in-game overlay/UI (DirectX 11 hook / ImGui or native UE4 HUD) for Archipelago connection setup, room chat, `!hint`, classification-colored item/check feed, and **Play Solo** offline seeds.
- [ ] **M3.4** Implement isolated Archipelago save slots and automatic rolling save backups so vanilla saves are never overwritten.

### M4 — Enhancements, DeathLink & Quality of Life
- [ ] **M4.1** Implement full DeathLink (sending and receiving cleanly without softlocking boss fights or transitions).
- [ ] **M4.2** Finish and polish unfinished upstream features (entrance randomizer visual indicators, respite warp/fast-travel QoL, map check pins / room completion indicators, optional traps and pacing toggles).
- [ ] **M4.3** End-to-end playtesting of solo and multiworld runs across Endings A, B, and C.

### M5 — Tracker, Player Hub & Releases
- [ ] **M5.1** Update/package PopTracker auto-tracking pack (`tracker/`, informed by `local/reference/ender-lilies-poptracker`) and Universal Tracker support.
- [ ] **M5.2** Build the GitHub Pages player hub (`site/`) with branching setup checklist, option-synced YAML generator, and interactive map.
- [ ] **M5.3** Set up GitHub Actions CI for `apworld` tests, C++ mod builds, and matched release packaging (`dist/`).

---

## Standing Decisions

- **Target build:** Steam Windows 64-bit UE4 Shipping (`D:\SteamLibrary\steamapps\common\ENDER LILIES\EnderLilies\Binaries\Win64\EnderLiliesSteam-Win64-Shipping.exe`).
- **Target Archipelago:** `0.6.8` or newer.
- **Drop LiveSplit:** Players should drop one plugin/mod into the game folder and connect directly in-game—no LiveSplit setup required.
- **No game assets in Git:** never commit `.pak`, `.ucas`, `.utoc`, `.uasset`, `.sav`, retail `.exe`/`.dll` files, or `local/`.
- **Credit upstream cleanly:** preserve attribution to Trexounay's `EnderLilies.Archipelago` and `EnderLilies.Randomizer` (and Lurch9229's PopTracker pack) in docs and licenses.
