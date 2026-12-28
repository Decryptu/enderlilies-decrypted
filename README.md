# Ender Lilies Decrypted

A modernized [Archipelago](https://archipelago.gg) `0.6.8+` multiworld randomizer and standalone native UE4 client mod for **Ender Lilies: Quietus of the Knights** (Steam, Unreal Engine 4 Win64).

**Player Hub (Setup, YAML Generator & Live Interactive Map):** https://decryptu.github.io/enderlilies-decrypted/

Built as a continuation and overhaul of [Trexounay/EnderLilies.Archipelago](https://github.com/Trexounay/EnderLilies.Archipelago) and [Trexounay/EnderLilies.Randomizer](https://github.com/Trexounay/EnderLilies.Randomizer) (with tracker inspiration from Lurch9229):

- **Archipelago `0.6.8+` world (`apworld/`):** modernized `enderlilies.apworld` with automated test coverage, logic fixes, and full options support.
- **Standalone native UE4 mod (`mod/`):** drop-in `xinput1_3.dll` (no LiveSplit required) with built-in WebSocket client, DataPackage item/location name resolution, always-visible in-game toast notifications (with sender/receiver usernames & item classification colors), F1 overlay with chat/`!hint`, auto-reconnect, Play Solo, DeathLink, and automatic per-seed save isolation.
- **Interactive Player Hub & PopTracker (`site/`, `tracker/`):** procedurally rendered 168-room Land's End atlas with pan/zoom, live read-only Archipelago WebSocket session tracking, Spoiler.txt log loader, YAML generator, and an IP-clean PopTracker pack.
- **No game assets shipped:** requires your own Steam copy of *Ender Lilies*.

See [ROADMAP.md](ROADMAP.md) for standing scope and [DEVELOPMENT.md](DEVELOPMENT.md) for local build and test instructions.

## License

MIT — see [LICENSE](LICENSE). This project is an independent community mod and is not affiliated with or endorsed by Live Wire, Adglobe, or Binary Haze Interactive.
