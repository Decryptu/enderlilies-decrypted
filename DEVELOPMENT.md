# Development

Everything a contributor needs to inspect *Ender Lilies*, work with the upstream references, build the native UE4 mod, and test the Archipelago world. Tracked milestones live in [ROADMAP.md](ROADMAP.md).

## Repository layout

| Path | Contents |
| --- | --- |
| `apworld/` | Modernized Archipelago `0.6.8+` world (`apworld/enderlilies/`), derived from `Trexounay/EnderLilies.Archipelago` |
| `mod/` | Standalone native C++ UE4 Win64 mod (`xinput1_3.dll` proxy / UE4 hooks + native Archipelago client), derived from `Trexounay/EnderLilies.Randomizer` (`EnderLilies.Game/`) |
| `data/` | Structured world/location/item tables (IDs & metadata only, no raw game assets) |
| `docs/` | Upstream audit (`UPSTREAM_AUDIT.md`), UE4 hook notes, and Archipelago design docs |
| `tracker/` | PopTracker auto-tracking pack sources |
| `site/` | GitHub Pages player hub (setup checklist, YAML generator, interactive map) |
| `assets/` | Project emblem/art (never raw game assets) |
| `tests/` | Automated unit tests |
| `tools/` | Helper scripts: `fetch_references.py`, `check_public_metadata.py` (plus future `build_apworld.py`, `test_apworld.py`) |
| `.githooks/` | Publication metadata hooks (`commit-msg`, `pre-push`) |
| `local/` | Gitignored: upstream reference checkouts (`local/reference/`), UE4 dumps (`local/dumps/`), save backups (`local/saves/`) |

## Verified game internals (Steam Windows build)

- **Default install path (this machine):** `D:\SteamLibrary\steamapps\common\ENDER LILIES`
- **Engine:** Unreal Engine 4 (64-bit Windows Shipping)
- **Executable:** `EnderLilies\Binaries\Win64\EnderLiliesSteam-Win64-Shipping.exe`
- **Content containers:** `EnderLilies\Content\Paks\EnderLilies-WindowsNoEditor.{pak,ucas,utoc}` + `global.{ucas,utoc}` (UE4 IoStore format).
- **Hook mechanism (from upstream `EnderLilies.Game`):** native C++ `xinput1_3.dll` proxy placed alongside `EnderLiliesSteam-Win64-Shipping.exe`, hooking UE4 `UObject`/`UFunction` calls (`UnrealFunctions.cpp`, `SDK/`).

## First-time setup

1. **Install the Git hooks** once after cloning:
   ```sh
   git config core.hooksPath .githooks
   ```
2. **Fetch upstream reference repositories** into `local/reference/`:
   ```sh
   python tools/fetch_references.py
   ```
   This clones:
   - `local/reference/EnderLilies.Archipelago` (`enderlilies` branch, tag `enderlilies-v0.8` — world lives in `worlds/enderlilies/`)
   - `local/reference/EnderLilies.Randomizer` (`EnderLilies.Game/` C++ UE4 DLL + `EnderLilies.Randomizer/` LiveSplit C# client)
   - `local/reference/ender-lilies-poptracker` (community PopTracker pack & map coordinates)

## Publication rules and hooks

All public branch names, commit messages, author/committer identities, PR titles/bodies, releases, and tracked files must keep human attribution only. Before publishing text (PR titles, release notes, etc.), verify with:

```sh
python tools/check_public_metadata.py --text "Your title or body"
```

Keep local workspace instruction files (`AGENTS.md`, `CLAUDE.md`, `.claude/`) untracked.

## Never commit game IP

Never commit retail game executables, `.pak`/`.ucas`/`.utoc` files, extracted `.uasset`/`.uexp` assets, personal `.sav` files, or anything inside `local/`.
