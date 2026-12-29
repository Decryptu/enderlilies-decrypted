# Roadmap

Standing scope and future enhancements for **Ender Lilies Decrypted**.

## Status

**v1.2.0 released** — all M1–M5 milestones (upstream audit, Archipelago `0.6.8+` world modernization, standalone native C++ `xinput1_3.dll` mod with built-in WebSocket client / DX11 overlay / F2 mini-HUD / always-on toast notifications / DataPackage name resolution / auto-connect & auto-reconnect / offline check sync / hot-reload / Play Solo / crash-safe save isolation / DeathLink, IP-clean PopTracker pack with procedural Land's End room atlas, GitHub Pages player hub with *Ender Lilies* in-game UI / native SVG room map / live WebSocket session tracker and spoiler log support, and CI/release packaging) are complete.

## Future Ideas (Post-v1.0)

- [ ] **Custom goals:** spirit-count / boss-hunt / tablet-count goal variants in `apworld/enderlilies/`.
- [ ] **Additional pacing & trap options:** optional Blight traps, boss rush scaling, and relic loadout presets.
- [ ] **In-game map check pins:** render remaining room check markers directly on the in-game UE4 map widget.
- [x] **Linux / Steam Deck Proton guide:** document `WINEDLLOVERRIDES="xinput1_3=n,b"` setup in `setup_en.md`.

## Standing Decisions

- **Target build:** Steam Windows 64-bit UE4 Shipping (`EnderLiliesSteam-Win64-Shipping.exe`, v1.1.6+).
- **Target Archipelago:** `0.6.8` or newer.
- **Standalone mod:** one `xinput1_3.dll` drop-in, no LiveSplit required.
- **No game assets in Git:** never commit `.pak`, `.ucas`, `.utoc`, `.uasset`, `.sav`, retail `.exe`/`.dll` files, or `local/`.
- **Credit upstream cleanly:** preserve attribution to Trexounay's `EnderLilies.Archipelago` and `EnderLilies.Randomizer` (and Lurch9229's PopTracker pack) in docs and licenses.
