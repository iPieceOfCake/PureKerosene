# PureKerosene 0.10.1-alpha-PK

A customized fork of [Kerosene](https://github.com/ACDevkit/Kerosene) 0.10.1, the story-mode menu for **GTA VI**
(Xbox Series build **1.0.2.1**) on PC, built on the **ViceHook** SDK. Single player only.

PureKerosene keeps everything Kerosene 0.10.1 does and reworks the menu around how it's actually played: a search
bar, a cleaner page layout, friendly names for peds, saved looks for Jason and Lucia, and a menu drawn inside the
game's DX12 frame. It's tuned and tested on **Vodka** (the main runner) and also runs on **larp / CNF**.

- Branch **`dx12-menu`** (default): PureKerosene.
- Branch **`main`**: upstream Kerosene, unchanged, for reference and merges.

## Runners

| Runner | Status | Mods folder | Menu key (auto) |
|---|---|---|---|
| **Vodka** (`CNF-Vodka`) | Main runner, tested 2026-12-11 (menu, pad, Reload Plugins) | `CNF-Vodka\mods` | F4 |
| larp / CNF (`CNF-Larp-Community-RC`) | Works, previous main runner | `CNF-Larp-Community-RC\mods` | F5 |

Both runners load `mods\ViceHook.dll`, and ViceHook loads the `.asi` beside it. The menu key can be changed in
Menu Settings > Hotkeys, together with the pad combo (default RB + Left) and the Search key (Home).

## Install

There's no installer: copy three things into the runner's `mods` folder (close the game first, ViceHook.dll is
locked while it runs):

1. `PureKerosene.asi` (from `build\` after building, below)
2. `ViceHook.dll`: **our own ViceHook build** (below). The stock ViceHook works too, but has the Insert reload key
   and no `reloadPlugins` export, so Maintenance > Reload Plugins won't work with it.
3. the `PureKerosene` folder: the contents of `data\` (`peds.txt`, `vehicles.txt`, `weapons.txt`, `locations.txt`,
   `scenarios.txt`, `icons\`, `locales\`, `themes\`). Your own files are kept here too: `settings.ini`, `binds.ini`,
   `outfits.ini`, `saved_npcs.ini` (saved NPCs and the saved Jason / Lucia looks), `story_characters.ini`,
   `bookmarks.txt`, `freecam_locations.txt`. Don't overwrite those when updating.

After installing a **new build**, restart the game. Reload Plugins is fine for reloading the same build, but a
reload across two different builds can crash.

### Backups

Every working build is backed up before and after each batch of changes, in the runner's `bkp` folder:
`bkp\PureKerosene_<version>_<YYYY-MM-DD>_<HHMM>\` with `mods\PureKerosene.asi`, `mods\ViceHook.dll`, the whole
`mods\PureKerosene\` folder and a `README.txt` (version, commit, ViceHook build, how to restore). To restore, close
the game and copy the backup's `mods\` over the runner's.

## What's different from Kerosene

**Menu**
- **Search** from Home: a search bar above the list (Up from the first row, Enter to type) and a Search key (Home,
  changeable in Hotkeys). Results jump straight to the row, even on the pause screen.
- Drawn **inside the game's DX12 frame** (Render In DX12), with exact-size fonts, and an optional Smooth Menu on the
  render thread. The menu also works on the **pause screen** without ever calling the game from there.
- **Key binds** on any action row (Delete), kept across restarts and page renames; a pad combo of your choice that
  the game never sees (it used to fire cover or the blinker); L3 + R3 removed.
- Own notifications (size, colour, position, duration), Mute Game Input while the menu is open, Reload Plugins and
  Unload PureKerosene in Maintenance.
- List selectors sized to fit, a 4-row footer (Bind Key, Search, Close), numbers removed from category rows.

**Peds**
- **Friendly names** for the whole ped list ("Masked Gamer", "Shorty Hooker"), used everywhere: lists, NPC
  Inspector, ESP, Wardrobe.
- **Model Changer** on Home: Current Model, Search, Play as / Copy Nearest NPC, Restore Original Character, the
  categories.
- **Player & Protagonists**: the story characters by name, spawned (Ped Spawner) or become (Model Changer), named
  the first time the game has them loaded, renamed with Right. **Jason** and **Lucia** at the top: Right on their row
  saves their whole look, and Enter spawns them in it any time.
- **NPC Inspector** inside Peds: Scan off by default, Selected Ped picker, Freeze, Give Weapons, Clothing, the 3D
  marker only while scanning. **Animations** for you (Home) or for other peds (Peds), **Scenario** under Peds.

**Wardrobe**
- Clothing and Character Looks work in the Zig build (they were MSVC-only), Stay Undressed always listed, Dress Me
  Like This Ped / Dress Like Me, saved looks keep the look's own pieces on.

**World, Time & Weather**
- **Time** and **Weather** pages of their own: Hour and Minute, Freeze Clock, Morning / Noon / Sunset / Midnight,
  12 / 24-hour clock; Current Weather, every weather type by season, Keep This Weather, Rain, Wind, Snow, Snow Day.
- **Clear Area** and **World Behavior** split out of World; Reveal Map.
- **Teleport & Bookmarks** (Waypoint and Undo first), **Creator & Freecam** with saved freecam spots (move the
  freecam there, teleport, rename, overwrite).

**Player**
- **Cash & Bank** laid out like Menyoo's page: live Pocket Cash, BuckMe Checking, Total Net Cash and Family Savings;
  add and remove through the game's own payments (cash sound, HUD and BuckMe notice), held under the game's limits,
  never below $0; Repair Overflowed Cash Caps.
- Wanted Level page (six stars, lock), Criminal Profile, Relationship, Unlimited Focus, Infinite Fuel, No Key Needed,
  Buffs & Full Restore, item spawner, Infinite Boost, Clean Character.

**Visuals & recording**
- Radar and Info Panel placed by X / Y; Recording & Capture with Clean Recording Mode; Hide From Capture removed.

Every change is in the commit history of `dx12-menu`.

## Building

Built with **Zig** (no Visual Studio needed), from Linux, macOS or Windows:

```sh
pip install ziglang
sh larp-mods/build.sh .        # -> build/PureKerosene.asi
```

The script fetches Dear ImGui v1.91.5 (MIT) and MinHook (BSD-2) into `third\` the first time, for the in-game
renderer. The version is in `src/version.h` (shown in game as `0.10.1-alpha-PK`).

**ViceHook:** `larp-mods/vicehook/build.sh` builds `ViceHook.dll` from the `larp-support` branch at **a204bbb**
(the pad fix Kerosene 0.10.1 ships) with `larp-mods/vicehook/purekerosene.patch` applied: no Insert reload key, a
`reloadPlugins` export for Maintenance > Reload Plugins, and reloads logged instead of notified.

`build.bat` and `release.bat` are upstream's (MSVC, `Kerosene.asi`) and aren't used here.

## Following upstream

New Kerosene releases are reviewed commit by commit, read-only first. What's worth having is cherry-picked onto a
work branch (PureKerosene's own changes win any conflict), tested in game, then merged into `dx12-menu`. An
`-s ours` marker merge of the upstream tag follows, so GitHub shows the branch as up to date with `main`.

## Known limits

Kerosene's own limits still apply: see [docs/KNOWN-LIMITS.md](docs/KNOWN-LIMITS.md). On top of them:

- Game build **1.0.2.1** only. Cash & Bank checks the game's build and function bytes and switches itself off on
  anything else.
- Jason's and Lucia's saved looks spawn a separate ped in that look; the story characters themselves aren't changed.
- Story characters the game hasn't loaded yet can't be spawned, and some can't be named (Right renames them).

## Credits

PureKerosene is built on [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and the Kerosene contributors,
and keeps all of their credits:

- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT): the script hook Kerosene runs on. Its SDK headers ship in
  `sdk\vicehook` (with its licence and notices). The `ViceHook.dll` is built from the
  [`larp-support`](https://github.com/ACDevkit/vicehook/tree/larp-support) branch: upstream 0.3.2 plus larp support
  and SDL 3 pads.
- ScriptHook VI's GTA VI NativeDB (CC BY 4.0): native names and signatures, through ViceHook's `natives.h`.
- ViceViewerVI / OpenVI-CE public name list (MIT): model names.
- vicerpf: archive tool used by the data scripts in `tools/`.
- [arcalone](https://github.com/arcalone) ([issue #13](https://github.com/ACDevkit/Kerosene/issues/13)): Take Off
  Everything (the game's MetaPed removal routine and base-body layers).
- [nvianin](https://github.com/nvianin) ([issue #1](https://github.com/ACDevkit/Kerosene/issues/1)): the CMetaPed
  load-and-equip path behind the wardrobe for NPCs, spawned peds and models.
- [dschmidt10](https://github.com/dschmidt10) ([pull request #26](https://github.com/ACDevkit/Kerosene/pull/26)): Character
  Looks. The game routines and their order come from the
  [Protagonist Swap Mod](https://github.com/Sweet-Victory/protagonist-swap-mod) by Sweet-Victory (GPL-3.0-or-later;
  `looks.cpp` is its own code calling the game).
- [lemonteaau](https://github.com/lemonteaau) ([pull request #16](https://github.com/ACDevkit/Kerosene/pull/16)): No
  Ragdoll that holds against explosions, and the high-fall recovery.
- [NaVAWU](https://github.com/NaVAWU) ([pull request #30](https://github.com/ACDevkit/Kerosene/pull/30)): the addon API.
- [Modmee](https://github.com/Modmee) ([Modmee Character Editor](https://github.com/Modmee/modmee-character-editor),
  GPL-3.0-or-later, used with its author's permission): how Body Shape works. `bodyshape.cpp` is its own code
  written from it. KLVS and Z-ROX: the research and data the editor is built on.
- SixNG by holdmysocks, the library behind OpenVI by TheoBIET (GPL-3.0): the game's own names of the body controls.
- [xuanwoa](https://github.com/xuanwoa) ([pull request #15](https://github.com/ACDevkit/Kerosene/pull/15)): the
  translation system and the Simplified Chinese translation; [wangziyi12939](https://github.com/wangziyi12939): CJK
  text width and wrapping.
- [GTA VI Landmarks Data](https://map.gtadb.org) (CC BY 4.0) by gtadb.org and contributors: the positions in
  `locations.txt`. Changes: reformatted, regions and categories added, only places with a position kept.
- [KillianG/gta6-mod-sdk](https://github.com/KillianG/gta6-mod-sdk) and [letilav0/VISE](https://github.com/letilav0/VISE)
  (MIT): how to reach the wallet; VISE and KillianG's gta6-cheat-menu: the weapon carry limits behind Loadouts; VISE:
  the vehicle mod component.
- [ChuangHoward902/first-person-native](https://github.com/ChuangHoward902/first-person-native) (MIT): First Person.
- [openrage](https://github.com/ragetools/openrage) (MIT): the blip natives and names behind Game Minimap Blips.
- [oakboat/gta6master](https://github.com/oakboat/gta6master) (MIT): the `CLEAR_AREA` flags and the ambient ped density
  native.
- [Dear ImGui](https://github.com/ocornut/imgui) (MIT) and [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2):
  the in-game DX12 renderer.
- [Menyoo DX12](https://github.com/joeplenty/menyoo-dx12): the Cash & Bank page's layout follows its page (no code
  from it is used; its core is closed source).

`release\THIRD-PARTY.txt` has the details. Not affiliated with Rockstar Games or Take-Two. Story mode only; it never
touches online play. This repository contains no game files.

## Licence

MIT (`LICENSE`), copyright (c) 2026 ACDevkit and the Kerosene contributors; PureKerosene's changes are under the same
licence. Keep the copyright and permission notice in `LICENSE` and the third-party credits above and in
`release\THIRD-PARTY.txt`, which carry their own terms (the NativeDB and the landmarks data need attribution under
CC BY 4.0). Third-party parts keep their own licences. The official Kerosene source is
[github.com/ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene).
