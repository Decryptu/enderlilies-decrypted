# Ender Lilies Decrypted Setup Guide

This guide covers installing the standalone native UE4 mod (`xinput1_3.dll`) and connecting to an Archipelago Multiworld — no LiveSplit required.

## Required Software

- Steam copy of **ENDER LILIES: Quietus of the Knights** (Windows 64-bit, or Linux / Steam Deck via Proton)
- **Ender Lilies Decrypted** release (`xinput1_3.dll` + `enderlilies.apworld`)
- [Archipelago 0.6.8+](https://github.com/ArchipelagoMW/Archipelago/releases) (for hosting or generating a multiworld)

## Installing the Standalone Mod

### Windows (Steam)

1. Locate your *Ender Lilies* Steam installation folder:
   `...\steamapps\common\ENDER LILIES\EnderLilies\Binaries\Win64\`
2. Copy `xinput1_3.dll` next to `EnderLiliesSteam-Win64-Shipping.exe`.
3. Launch the game normally through Steam.

### Linux / Steam Deck (Proton)

1. Copy `xinput1_3.dll` into `.../steamapps/common/ENDER LILIES/EnderLilies/Binaries/Win64/`.
2. In Steam, open **Properties -> General -> Launch Options** for *ENDER LILIES* and set:
   ```sh
   WINEDLLOVERRIDES="xinput1_3=n,b" %command%
   ```
3. Launch the game with Proton.

## Connecting to Archipelago In-Game

1. Press **F1** (or **Insert**) to toggle the in-game Archipelago overlay, or **F2** for the compact mini-HUD pill.
2. Enter your **Server** (`host:port` or `archipelago://...`), **Slot Name**, and **Password** (if any), then click **Connect**.
   - Click **Auto: ON** to automatically reconnect on future launches.
   - Use **Ctrl+V** to paste, **Ctrl+C** to copy, and **Ctrl+A** / **Ctrl+Backspace** to clear focused fields.
3. Start a new save or continue your Archipelago save (vanilla saves are automatically backed up with crash-safe isolation).
4. Use the overlay chat bar for room chat, `!hint <item>`, `/status`, `/deathlink`, `/reconnect`, `/help`, DeathLink toggle, and **Play Solo** offline seeds.

## Tracker

A PopTracker auto-tracking pack is included in releases (`enderlilies-poptracker.zip`) and supports native Archipelago auto-tracking as well as Universal Tracker.
