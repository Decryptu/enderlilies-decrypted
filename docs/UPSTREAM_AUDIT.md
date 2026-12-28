# Upstream Audit (`EnderLilies.Archipelago` & `EnderLilies.Randomizer`)

Audit of Trexounay's upstream *Ender Lilies* Archipelago world (`enderlilies-v0.8`, commit `73114d8`, based on Archipelago `0.6.2`) and native UE4 / LiveSplit randomizer (`EnderLilies.Randomizer`, commit `f8b7e8a`), verified against Archipelago `0.6.8` and the current Steam Windows 64-bit Shipping binary.

---

## 1. Steam UE4 Shipping Binary Verification

Inspected `EnderLilies\Binaries\Win64\EnderLiliesSteam-Win64-Shipping.exe` from the current Steam installation:

| Property | Verified Value |
| --- | --- |
| File size | `75,985,920` bytes |
| SHA-256 | `9b939a44457d78af1f5e8b90ef0f88b95d7dbc35a330350f2ef1e100cdd48329` |
| PE Timestamp | `2022-05-30 07:55:28 UTC` (v1.1.6 Shipping build) |
| Proxy import | `xinput1_3.dll` present in import table (`0x4079824`) |

### Global Symbol RVAs vs. Upstream `InitSdk116()`

All five RVAs hardcoded in `EnderLilies.Game/SDK/BasicHelper.cpp` (`InitSdk116()`) **still match** the current Steam binary:

| Symbol | Upstream `InitSdk116()` RVA | Pattern-Verified RVA | Status |
| --- | --- | --- | --- |
| `GUObjectArray` (`GObjects`) | `0x451C068` | `0x451C068` | Exact match |
| `FNamePool` (`GNames`) | `0x4503AC0` | `0x4503AC0` | Exact match |
| `UWorld::GWorld` (`GWorld`) | `0x46555D0` | `0x46555D0` | Exact match |
| `GEngine` (used in C# `GameTracker.cs`) | `0x4651D00` | `0x4651D00` | Exact match |
| `FName::ConstructorInternal` | `0xEDD150` | `0xEDD150` (valid prologue) | Exact match |
| `FName::ToStringInternal` | `0xEEAE00` | `0xEEAE00` (valid prologue) | Exact match |

`InitSdk115()` (`0x451C028` / `0x4503A80` / `0x4651CC0`) is obsolete dead code. Even though v1.1.6 RVAs currently match, M3.1 should replace hardcoded RVAs with AOB pattern scans so any future Steam patch or alternate build cannot silently corrupt memory.

---

## 2. Upstream Archipelago World Audit (`worlds/enderlilies/`)

### Inventory Summary
- **Files (10 Python modules):** `__init__.py`, `Options.py`, `Items.py`, `Locations.py`, `Regions.py`, `Rules.py`, `EntranceRandomizer.py`, `StartingLocations.py`, `Names.py`, `DataExtractor.py`, plus `docs/` and `tools/EnderLilies.Randomizer.json`.
- **Items:** 162 unique item definitions (`0x7171E5`–`0x717286`), 354 total copies including 8 `unused=True` items (7 unused relics + `Amulet Jewel`).
- **Locations:** 763 total `LocationData` entries — **334 addressable checks** (`0x7171E5`–`0x717332` including `Starting Spirit`) and **429 non-addressable entries** (room transitions, respite landmarks, and `Ending_A` / `Ending_B` / `Ending_C`).

### Bugs & Archipelago `0.6.8+` Compatibility Issues

1. **Broken `BaseClasses` import (`Options.py:2`):**
   - `from BaseClasses import Item, Location, Dict` — `Dict` is not part of `BaseClasses` in modern Archipelago (immediately shadows with `from typing import Dict` on line 3). Fails with `ImportError` on AP `0.6.8+`.
2. **Invalid `get_filler_item_name()` (`__init__.py:253`):**
   - Returns `"nothing"`, which does not exist in `items` / `item_name_to_id`. Calling `create_filler()` falls through to `EnderLiliesEvent("nothing", ItemClassification.progression, None, self.player)`, producing a `code=None` progression event instead of a valid filler item. Breaks AP `0.6.8+` unit tests and filler generation.
3. **Item pool size mismatch with `item_pool_priority: all` (`Options.py:167`, `__init__.py:103`):**
   - There are 346 vanilla items (354 with `add_unused_items`) for 333 unfilled locations (after `Starting Spirit` is locked). When `item_pool_priority` is set to `all`, `sort_items_list` returns the entire oversized pool without trimming to `len(unfilled_locations)`, which fails strict AP `0.6.8+` pool-size checks.
4. **Operator precedence bug in `post_fill()` (`__init__.py:183`):**
   - `if not location.locked and location.can_fill(self.multiworld.state, tablet) and location.item == None or not location.item.advancement`
   - Because `and` binds tighter than `or`, `or not location.item.advancement` bypasses both `not location.locked` and `location.can_fill(...)`. Additionally, `StoneTabletsPlacement.place_tablets_in_regions()` calls `next(...)` without a fallback, raising `StopIteration` if a region has no eligible location (e.g. via `exclude_locations`).
5. **Empty-list crash in `generate_early()` (`__init__.py:82`):**
   - When `early_maneuver == local` and all maneuver items for the chosen `starting_location` are listed in `non_local_items`, `self.random.choice(avail_local_maneuver)` raises `IndexError`.
6. **Broken `Starting Spirit` item rule (`Rules.py:782`):**
   - `'Starting Spirit': lambda item: item.player == p and item.name.startswith('Spirit.')` checks `item.name` (human-readable, e.g. `"Umbral Knight"`) instead of the internal key (`"Spirit.s5000"`). It only succeeds today because `assign_starting_items()` bypasses rules via `place_locked_item()`.
7. **Implicit star-import reliance & class-level mutable state (`__init__.py`):**
   - `Tuple`, `Type`, and `el` are used in `__init__.py` without explicit imports (leaked from `from .Options import *`).
   - `randomized_entrances: Dict[str, str] = {}` is declared as a mutable class attribute on `EnderLiliesWorld`.
   - Custom `@option("name")` decorator + `get_option()` helper bypasses idiomatic `PerGameCommonOptions` dataclass attribute access (`self.options.<name>`).
8. **Universal Tracker (`interpret_slot_data`) double-registration (`__init__.py:140-177`):**
   - When `generation_is_fake` is set, `create_regions()` adds every entrance as a locked event `Location` instead of a `Region` exit, and then `interpret_slot_data()` separately connects the regions. This leaves duplicate event locations in the fake multiworld.
9. **Entrance randomizer issues (`EntranceRandomizer.py`):**
   - `@timing` decorator prints timing lines to stdout during every generation.
   - `Randomize()` runs an $O(N^2)$ swap loop whose `can_complete()` check assumes all items are owned (`has() -> True`, `count() -> 1000`), verifying only full-inventory reachability rather than progression solvability or avoiding softlock loops.
10. **Missing/unfinished options & metadata:**
    - No `archipelago.json` manifest (needed for AP `0.6.8+` `.apworld` metadata and `minimum_ap_version`).
    - No `death_link` YAML option (`DeathLink`), even though the game client implements DeathLink.
    - `DashBeforeLance` is commented out as `# not implemented yet`.
    - `DataExtractor.py` uses broken relative paths (`worlds/enderlilies/...`) and bare `from Locations import locations` imports.
    - `docs/setup_en.md` still directs players to LiveSplit and the old C# zip.

---

## 3. Upstream Native C++ Mod Audit (`EnderLilies.Game/`)

### Architecture Overview
- Deployed as a Win64 `xinput1_3.dll` proxy alongside `EnderLiliesSteam-Win64-Shipping.exe`, forwarding XInput exports to `%SystemRoot%\System32\xinput1_3.dll`.
- Uses Microsoft Detours (`lib/detours.h`, `lib/detours.lib`) to hook `UObject::ProcessEvent` (vtable index 67 on `UWorld`) and replaces `UFunction::Func` pointers directly on four `Zenith` UFunctions:
  - `Function Zenith.SaveSubsystem.SaveGameAsync`
  - `Function Zenith.InventoryComponent.HasItem`
  - `Function Zenith.GameModeZenithBase.NotifyGameEndingReached`
  - `Function Zenith.ZenithPlayerController.OnPawnDeathEvent`
- On `PC_Base_C::ReceiveTick`, polls actors in the current level (`BP_Character_Boss_Base_C`, `BP_Interactable_Item_C`, `BP_Interactable_Treasure_C`, `BP_WorldTravelVolume_C`, `BP_Interactable_WorldTravel_C`), swaps their `FDataTableRowHandle` entries according to `EnderLiliesSeed.txt`, tracks `UClearableComponent::bCleared`, and exchanges data with LiveSplit via 3 Windows `MemoryMappedFile` buffers.

### Bugs, Fragile Offsets & Technical Debt

1. **Dangerous `FreeLibraryAndExitThread` in `HackMain` (`dllmain.cpp:277`):**
   - Immediately after `DoDetour()` succeeds, `HackMain()` calls `FreeLibraryAndExitThread(hModule, 0)`. Because `xinput1_3.dll` is imported by the game it survives only by load-count inertia; if loaded dynamically or under a different loader, this unloads the DLL while live Detours hooks still jump into its code.
2. **Thread creation inside `DllMain` (`dllmain.cpp:307`):**
   - `new std::thread(HackMain, hModule)` is called inside `DLL_PROCESS_ATTACH` (loader-lock hazard) and leaks the `std::thread*`.
3. **Hardcoded bytecode patch in `HasItem` (`dllmain.cpp:153`):**
   - Patches 5 bytes at `(_detours[HasItem] + 0x88)` with `0x90` (NOP) to prevent `UInventoryComponent::HasItem` from auto-adding missing items. No signature check is performed before patching.
4. **Hardcoded struct & array offsets (`Randomizer.cpp`):**
   - `GameInstance->SubSystems[0x1F]` (`UWorldLoaderSubsystem`) and `GameInstance->SubSystems[25]` (`USoundSubsystem`) rely on fixed subsystem array indices.
   - `FindTableRow()` and `RemoveItem()` index `AGameModeZenithBase` via raw byte offsets (`0x320`–`0x350`) instead of the typed SDK members (`GameMapTable`, `ItemGenericTable`, `ItemParameterTable`, `ItemAptitudeTable`, `ItemSpiritTable`, `ItemPassiveTable`, `ItemTipTable`).
   - `ModifySpawnPoints()` swaps raw memory `[0x0268, 0x03D9)` between `ABP_EnemySpawnPoint_C` objects.
   - `MainLevel` GUID `{ 1674253860, 1178503981, -1366124878, -652381037 }` is hardcoded.
5. **Out-of-bounds crash & save corruption risk in `NewMap()` (`Randomizer.cpp:294`):**
   - Forces fast-travel (`EVT_ev02`) by overwriting `pc->PlayedEvents[0]` when not found — crashes if `PlayedEvents` is empty, or clobbers the first recorded event.
6. **Per-frame performance & memory leaks (`Randomizer.cpp`):**
   - `Update()` runs `STATIC_GetAllActorsOfClass` for 5 blueprint classes on every single tick, plus `CG::FName("i_passive_stamina_up")` does a full linear `FNamePool` scan on first call.
   - `~Randomizer()` leaks `_deathlink_memory`.
   - `ReadSeedFile()` leaks heap-allocated `FTableRowProxy` chains for comma-separated progressive items.
7. **Ending detection bug (`Randomizer.cpp:1380`):**
   - `OnEndingReached()` checks `gm->DidReachGameEnding(EndingC, false)` then `EndingB` else `EndingA`. Because this queries cumulative endings on the save rather than the ending just triggered, re-clearing a save with multiple endings can misreport the ending.
8. **Convoluted DeathLink state machine (`Randomizer.cpp:1006-1040`):**
   - `OnDie()` only updates `_deathlink_memory->header` locally without writing to shared memory; the write happens as a side effect of `_deathlink_memory->Read()` in `UpdateDeathlink()`.
9. **No save isolation or backup:**
   - Modifies the active vanilla save slot in place; switching between vanilla and Archipelago or between seeds risks corrupting or cross-contaminating saves.
10. **Build system issues (`EnderLilies.Game.vcxproj`):**
    - Hardcodes `PlatformToolset = v143` (VS 2022) and outputs to `$(SolutionDir)bin\$(Configuration)\Components\`, with a post-build copy into `Update\Components\`.
    - `xinput.cpp` is an empty stub; `xinput1_3_asm.asm` is unused; `xinput1_3.def` unnecessarily exports `DllMain @1`.
    - Links a precompiled `lib/detours.lib` (x64 MSVC static library).

---

## 4. Upstream C# LiveSplit Client & IPC Protocol Audit (`EnderLilies.Randomizer/`)

The old C# component (`EnderLilies.Randomizer`, built as a LiveSplit plugin using `Archipelago.MultiClient.Net` + `Newtonsoft.Json` + `WebSocketSharp`) is being retired in M3.2 in favor of a native C++ client inside `mod/`. Its protocol contract is documented here as the migration specification:

### Connection & `slot_data` Contract
- **Game name:** `"Ender Lilies"`
- **ItemsHandling:** `IncludeStartingInventory | RemoteItems` (`0b111` / `0b101` — specifically `0b101` in `Archipelago.MultiClient.Net`: `RemoteItems | IncludeStartingInventory`, i.e., `ItemsHandlingFlags.RemoteItems` = 1, `IncludeStartingInventory` = 4 -> `5`; note that in AP protocol `0b111` also receives own-world items from server if we want unified delivery, whereas upstream places own-world items in-world via `EnderLiliesSeed.txt` and only sends remote items + starting inventory!).
  - **Important architectural note for M3.2:** Upstream splits item delivery: local-world items are placed physically into world actors via `EnderLiliesSeed.txt`, while remote-world items (`AP.<Player>|<Game>|<Item>`) are replaced with a dummy `ItemTipTable` entry (`AddToInventory = false`) and received items from other worlds arrive via `ReceivedItems`.
- **`slot_data` keys consumed by the client:**
  - `AP.victory`: `List[str]` of victory event names (`["Ending_A"]`, `["Ending_B"]`, `["Ending_C"]`, or all three).
  - `AP.key_to_address`: `Dict[str, int]` mapping actor check key (e.g. `Church_12_GAMEPLAY.BP_Interactable_Item_Tip1`) to AP location ID (`0x7171E5`+).
  - `AP.key_to_code`: `Dict[str, int]` mapping internal item key (e.g. `Aptitude.double_jump`) to AP item ID (`0x7171E5`+).
  - `SEED`: seed string (truncated to 19 chars, parsed as `uint64 % INT_MAX`).
  - `SETTINGS:*`: `shuffle_slots`, `shuffle_enemies`, `minibosses_chapter`, `NG+`, `shuffle_upgrades`, `force_ancient_souls`, `shuffle_bgm`, `balance_enemies`, `start_chapter`, `max_chapter`, `starting_room`, `override_skin`.
  - `<Map>.<Actor>`: item key (`<Table>.<Row>`), `AP.<Player>|<Game>|<Item>`, or destination entrance (`Map.<map_id>.<PlayerStartTag>`).
- **DataStorage persistence:**
  - `Scope.Slot`, key `"ItemSavedCount"` tracks the count of received items already persisted to the player's save file (preventing duplicate item grants on reload).

### Legacy Shared-Memory IPC (To Be Removed in M3.2)
- `EnderLilies.Game.SharedMemory` (16 KB, mutex `*_mtx`): C++ writes newline-separated completed check keys + ending strings; C# polls every 300 ms and calls `CompleteLocationChecks` / `StatusUpdate(ClientGoal)`.
- `EnderLilies.Randomizer.SharedMemory` (16 KB, mutex `*_mtx`): C# writes 4-byte `ItemSavedCount` header + newline-separated received item keys; C++ reads every 10 ticks and writes back updated `ItemSavedCount` on `SaveGameAsync`.
- `EnderLilies.Deathlink.SharedMemory` (256 B, mutex `*_mtx`): 4-byte Unix timestamp header exchanged bidirectionally.
- **Buffer overflow hazard:** A full run with ~334 checks or ~350 received items can exceed the fixed 16 KB shared-memory buffer if check/item keys average >48 bytes (and C++ sends the entire `_completedChecks` set on every check!). Dropping shared memory for an in-process C++ client eliminates this completely.

---

## 5. Actionable Plan for M1.2–M3

- **M1.2 (Baseline `apworld/enderlilies/`):** Import `worlds/enderlilies/` cleanly into `apworld/enderlilies/`, add `tools/build_apworld.py` and `tools/test_apworld.py`.
- **M1.3 (Baseline `mod/`):** Import `EnderLilies.Game/` cleanly into `mod/` with a CMake/MSBuild build that compiles with the installed VS 2019 BuildTools (`v142`) and outputs `xinput1_3.dll`.
- **M2 (Modernize `apworld/`):** Fix `Options.py` `Dict` import, `get_filler_item_name()`, `item_pool_priority: all` trimming, `post_fill()` operator precedence & `StopIteration` guard, `generate_early()` empty list guard, `Starting Spirit` item rule, `archipelago.json`, `DeathLink` option, and pytest suite against AP `0.6.8+`.
- **M3 (Standalone Native Mod):** Replace hardcoded RVAs/offsets with AOB scans and typed SDK access, fix `FreeLibraryAndExitThread` / `DllMain` / `PlayedEvents[0]` / `OnEndingReached` bugs, embed a native C++ Archipelago WebSocket client (removing LiveSplit, shared memory, and `EnderLiliesSeed.txt`), add DX11/ImGui overlay + Play Solo, and isolate AP saves with rolling backups.
