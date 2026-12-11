# PureKerosene v0.10.1-alpha-PK

A story-mode menu for **GTA VI** (Xbox Series build **1.0.2.1**) running under **Vodka** (our main runner) and
**larp** (listed as CNF), built on the **ViceHook** SDK. Offline only. PureKerosene is a fork of
[Kerosene](https://github.com/ACDevkit/Kerosene) 0.10.1 by ACDevkit: everything Kerosene does, with the menu reworked
around how we play. Kerosene's support for **VIctory**, **foxhound**, **darner**, larp's forks (GIMZZY's build,
**larp-amd**) and **Ocean Drive** is still in the code, but PureKerosene is only tested on Vodka and larp.

**New in PureKerosene:** **Search** from anywhere (a search bar on Home and a Search key, even on the pause screen);
the menu drawn **inside the game's DX12 frame**; **key binds** on any row; a pad combo the game never sees; **friendly
names** for every ped; **Model Changer** on Home; the story characters by name in **Player & Protagonists**, with
**saved looks for Jason and Lucia** (save once, spawn them dressed any time); NPC Inspector, Animations and Scenario
inside **Peds**; their own **Time** and **Weather** pages (12 / 24-hour clock, every weather by season, Keep This
Weather); **Clear Area** and **World Behavior**; **Teleport & Bookmarks** and saved **freecam spots**; **Cash & Bank**
laid out like Menyoo's page, through the game's own payments; and our own **ViceHook** build (no Insert reload key,
Reload Plugins in the menu, the Bluetooth pad fix). See [What's different from Kerosene](#whats-different-from-kerosene).

**From Kerosene 0.10.1:** Vodka support, Play as Nearest NPC and Copy Nearest NPC, Saved NPCs, Saved Character
Looks, Unlimited Focus, Infinite Fuel and No Key Needed, Criminal Profile, Relationship, six wanted stars with a
lock, and Reveal Map.

**From Kerosene 0.10.0: Addons.** Other plugins can add their own pages to PureKerosene's menu. Drop an addon's `.asi`
next to `PureKerosene.asi` and its pages show under **Addons** on the main menu; making your own takes one C header
and two functions (see [Addons](#addons), [docs/ADDONS.md](docs/ADDONS.md) and
[kerosene.gg/addons](https://kerosene.gg/addons/)). The addon API is by [NaVAWU](https://github.com/NaVAWU).

Also from 0.10.0: the menu shows in full screen again; **Body Shape** for Jason and Lucia (body sliders, size, face,
clothes fit and bounce); the **Wardrobe works on any ped** (NPCs, spawned peds, a model you became) and lists the
game's whole catalog, unowned pieces included; **Character Looks**; **Simplified Chinese**; **No Ragdoll** holds
against explosions; **310 animals** by class and habitat, with **controls to attack, jump, call and fly** as one;
**Run Speed** goes up to 5x; Cash & Bank on its own page; the Police Stockade and Tempesta spawn with their bodies
again. Everything, PureKerosene's changes and Kerosene's, is in the [changelog](CHANGELOG.md).

Branches: **`dx12-menu`** (default) is PureKerosene; **`main`** is upstream Kerosene, unchanged, for reference and
merges.

<!--
## Install

Hidden until PureKerosene has releases. For now: close the game, then copy into the runner's `mods` folder
(`CNF-Vodka\mods` or larp's `mods`): `PureKerosene.asi` (built below), our `ViceHook.dll` (see
[ViceHook](#vicehook)), and the folder `PureKerosene` (the contents of `data\`). Your own files live in that folder
too (`settings.ini`, `binds.ini`, `outfits.ini`, `saved_npcs.ini`, `story_characters.ini`, `bookmarks.txt`,
`freecam_locations.txt`): don't overwrite them when updating. After a new build, restart the game (Reload Plugins
is for the same build only; reloading across two builds can crash).
-->

## Features

- **Search:** every row of every page by name, from a search bar on Home (Up from the first row) or the Search key
  (Home) from anywhere, menu closed or open, pause screen included. A result opens its page on that row.
- **Spawning:** all 327 vehicles of the game in its own categories, 20 police, coast guard, military and taxi versions
  (Police Lowline, Stanier, Buffalo, Granger, Lurepredator...), and 2,535 peds by friendly name ("Masked Gamer",
  "Shorty Hooker"), searchable by friendly or model name. 310 of the peds are animals, by class (mammals, birds,
  reptiles, fish...) and habitat (land, water, sky); as one you can attack, jump, call and, as a bird, fly.
  Every vehicle goes to a clear spot (never into another car), one at a time with Despawn Previous, or parked side by
  side up to a limit without it. Spawned vehicles come without a tracker (No Trackers, on by default), and Vehicle
  Options > Remove Tracker takes it off any car you're in
- **Peds:** **Model Changer** on Home (become any ped and keep control, Play as / Copy Nearest NPC, Restore Original
  Character; with Keep My Money & Weapons, a model uses Jason's or Lucia's money, weapons and items, like a skin). **Player & Protagonists** lists the story characters by name, to spawn or become, named the first time
  the game has them loaded and renamed with Right. **Jason** and **Lucia** sit at the top: Right on their row saves
  their whole look, and Enter spawns them in it any time. Saved NPCs, Saved Character Looks, Delete Last / All Spawned
- **NPC Inspector** (inside Peds): scan nearby peds (off until you turn it on), pick one, freeze, lock tasks, arm,
  **dress them** (Clothing: the whole wardrobe for that ped), next / previous outfit, make them flee or attack.
  **Animations** for you (Home) or for the selected ped, nearest ped or everyone nearby (Peds), and **Scenario**
- **Player and weapons:** god mode, No Ragdoll (explosions included), Run Speed up to 5x, invisibility, wanted level
  with six stars and a lock, Criminal Profile, Relationship, Unlimited Focus, Noclip, First Person (even in vehicles),
  Buffs & Full Restore, every weapon by name, infinite ammo, explosive / incendiary rounds, one-hit kills, **Loadouts**
- **Cash & Bank:** live Pocket Cash, BuckMe Checking and Total Net Cash, each as "balance / limit" with the save's own
  limits read from the game (a Limits page of their own), and Family Savings; add and remove by account through the
  game's own payments (cash sound, HUD and BuckMe notice), filling up to the limit and never below $0; Repair
  Overflowed Cash Caps, which never cuts below the save's limits
- **Vehicles:** No Key Needed, Unlock (No Key), Refuel, Infinite Fuel, Infinite Boost
- **Bodyguards:** armed guards that follow you, ride with you and stay and fight, and never turn on you (police outfits can't be guards in this game)
- **Wardrobe:** the game's whole 6,311-piece clothing catalog by name, for anyone: Jason and Lucia from their wardrobe,
  and any other ped (NPCs, peds you spawn, a model you became) on its live look. Put any piece on, owned or
  not, or take any piece off where they stand, see everything they wear (an NPC's own clothes too), Take Off Everything, Stay
  Undressed, Put Clothes Back, saved outfits, and copy a look between you and an NPC (Dress Like Me, Dress Me Like
  This Ped; the path for any ped by [nvianin](https://github.com/nvianin)).
  **Character Looks** puts any of a model's own looks on it, even ones the game never picks (Mandy's look 1; by
  [dschmidt10](https://github.com/dschmidt10)). **Body Shape** (EXP) reshapes Jason and Lucia: Body Fat and
  Body Muscle, 36 body sliders (chest, belly, hips and butt, legs, arms, back), Body Size, 30 face sliders, Clothes Fit
  and Bounce, each character with their own (from the [Modmee Character Editor](https://github.com/Modmee/modmee-character-editor))
- **Director tools:** Creator & Freecam (Camera Mode, Ghost Observer, Detached Freecam, saved freecam spots you can
  move the camera to, teleport to, rename or overwrite), Clean Recording Mode for OBS, slow-mo and game speed,
  Speedometer, Visuals, a Radar and Info Panel placed by X / Y, and Game Minimap Blips
- **Time & Weather:** Hour and Minute, Freeze Clock, Morning / Noon / Sunset / Midnight, a 12 or 24-hour clock; the
  current weather, every weather type of the game by season (set at once and kept), Keep This Weather, rain, wind,
  snow and Snow Day
- **World:** Clear Area (radius, what, spare story missions, keep it clear), World Behavior (freeze traffic, riots,
  peds flee, no random police, densities, gravity), Reveal Map, **Teleport & Bookmarks** (waypoint, undo, saved
  places), 1,414 named Locations, 1,424 scenario animations. Every teleport lands you on the ground (or the water),
  never under it
- **Menu:** drawn inside the game's DX12 frame (Render In DX12) with exact-size fonts, or by ViceHook's overlay; works
  on the pause screen; **key binds** on any action row (Delete); its own notifications; Mute Game Input while open;
  Reload Plugins, Unload PureKerosene and a read-only Model Swap Watch (research log) in Maintenance
- **Languages:** English and Simplified Chinese (Menu Settings > Language), translated by [xuanwoa](https://github.com/xuanwoa)
- **Addons:** other people's pages in the menu. Drop an addon's `.asi` next to `PureKerosene.asi` and it shows under
  **Addons**, switched on and off in Addon Settings, with every call guarded (see [Addons](#addons))
- Custom themes (`themes\*.ini`), keyboard and Xbox / PlayStation pads

Every Kerosene feature, with its status, is in [docs/FEATURES.md](docs/FEATURES.md).

### What's different from Kerosene

- **Layout:** Home is Search, Player, Wardrobe, Model Changer, Peds, Time, Weather and the rest; World, Locations and
  NPC Inspector moved into pages where they're used. Category rows show no counts, list selectors are sized to fit,
  and the footer shows Bind Key, Search and Close.
- **Peds:** friendly names everywhere (lists, NPC Inspector, ESP, Wardrobe); the story characters and saved looks for
  Jason and Lucia above; NPC Inspector and Animations reworked as above.
- **Pads:** the menu's pad combo is hidden from the game while you press it (RB + d-pad used to also take cover or
  work the blinker), under larp and under Vodka (which loads SDL itself), and L3 + R3 is gone from the choices.
- **Zig build:** clothing for peds, Character Looks, Body Shape, carry, First Person, Relationship and vehicle mods
  were compiled only by MSVC; they now work in the Zig build too.
- **Hidden, kept in the code:** Locations > Accuracy, the ped Clothing Note, and Model Changer's Model Check.

### ViceHook

PureKerosene ships with its own `ViceHook.dll`, built by `larp-mods/vicehook/build.sh` from the
[`larp-support`](https://github.com/ACDevkit/vicehook/tree/larp-support) branch at **a204bbb** (the build Kerosene
0.10.1 ships, with its Bluetooth pad fix) plus `larp-mods/vicehook/purekerosene.patch`:

- **No Insert reload key.** Stock ViceHook reloads every plugin on Insert, which is easy to hit by accident in game.
- **A `reloadPlugins` export,** so Maintenance > Reload Plugins can reload PureKerosene from the menu.
- **Reloads are logged** in `ViceHook.log` instead of shown as a notification.

The stock ViceHook works too, but then Reload Plugins in the menu doesn't. The console (`` ` ``, `reload`) is
unchanged.

## Translation

PureKerosene ships in English (US) and **Simplified Chinese** (简体中文), translated by [xuanwoa](https://github.com/xuanwoa) (Kerosene 0.10.0, [pull request #15](https://github.com/ACDevkit/Kerosene/pull/15)).
English is the default. To switch, open **Menu Settings > Language**, pick 简体中文 and restart the game (it's saved
as `language=zh-CN` in `PureKerosene\settings.ini`). Menus, descriptions, notifications, ESP and overlay labels and the
names of vehicles, peds, weapons, places, animations and wardrobe items are translated; anything that isn't yet
shows in English. PureKerosene's own pages and the friendly ped names aren't translated yet.

To add or update a translation, follow [docs/TRANSLATING.md](docs/TRANSLATING.md). Translation changes should
keep game-facing identifiers such as model names, hashes and location IDs unchanged.

## Addons

An addon adds its own pages to PureKerosene's menu: a separate `.asi`, made by anyone, whose pages show under **Addons**
on the main menu (Kerosene 0.10.0, the addon API by [NaVAWU](https://github.com/NaVAWU),
[pull request #30](https://github.com/ACDevkit/Kerosene/pull/30)).

- **Install one:** copy its `.asi` into your mods folder next to `PureKerosene.asi`, then restart the game (or use
  Maintenance > Reload Plugins) and open **Addons**. Delete the file to remove it. Its files go in
  `mods\PureKerosene\addons\<id>\`.
- **Addons > Addon Settings:** switch each addon on or off (it's remembered), see its status and last error, rescan,
  and set limits. An addon that crashes is caught; three crashes in 30 seconds switch it off until you switch it on
  again.
- **Only install addons you trust:** an addon is native code running inside the game, like any plugin.
- **Make one:** a single C header (`include/kerosene_addon.h`) and two exported functions. Add buttons, switches,
  numbers, lists and text prompts, keep settings between sessions, add vehicles, peds, places and themes to the
  menu's lists, run code every frame, and hear about spawns, teleports and Turn Everything Off. Start with the two
  examples in `examples\` (double-click their `build.bat`) and [docs/ADDONS.md](docs/ADDONS.md) (also at
  [kerosene.gg/addons](https://kerosene.gg/addons/)): installing, a first addon in a few minutes, how it works and the
  full reference. Addons made for Kerosene work in PureKerosene: the API is the same.

## Controls

| | Keyboard | Pad (Xbox / PlayStation) |
|---|---|---|
| Open / close | F4 under Vodka, F5 under larp* | RB + d-pad left (R1 + left)* |
| Search | Home* | Up from the first Home row, then A |
| Move | Up / Down (or Num 8 / 2) | d-pad |
| Change value / page long lists | Left / Right (Num 4 / 6) | d-pad left / right |
| Select | Enter (Num 5) | A (cross) |
| Back | Backspace (Num 0) | B (circle) |
| Bind the selected row to a key | Delete* | |
| Clean recording mode | F3 under Vodka, F8 under larp* | |
| Ghost Observer on / off | F2 under Vodka, F4 under larp* | |
| Noclip on / off | F11* | |
| First Person on / off | F12* | |
| Noclip | WASD (where the camera looks), Space/E up, Ctrl/Q down, Shift fast, Alt slow | left stick, triggers |
| Freecam | WASD, Space/E up, Ctrl/Q down, Shift fast, Alt slow, mouse or arrows look, Z/X zoom | left stick, triggers, right stick look |

\* Hotkeys, the Search key, the Bind key and the pad combo can be changed in Menu Settings > Hotkeys (press a row,
then the new key) or in `PureKerosene\settings.ini` (`menu_key`, `clean_key`, `ghost_key`, `noclip_key`,
`first_person_key`, `search_key`, `bind_key`, `pad_menu_combo`: F1-F12, Home, End, Page Up, Page Down, Delete,
Num * / - +, Scroll Lock, Pause, `none` or `auto`). Vodka uses F5 to F10 for its own on-foot, cursor, first-person,
camera, HUD and menu keys; larp F6 (lets the mouse go), F7 (its first-person view), F9 and F10. Those can't be
PureKerosene hotkeys there. ViceHook uses ` for its console (our build has no Insert reload key, see [ViceHook](#vicehook)).
The pad combo can be RB or LB with a d-pad direction, RB + A, RB + X, LB + RB or Back + Start; whichever it is, the
game doesn't see it while you press it.
Pads: Xbox pads (and anything DS4Windows or Steam shows as one), and every pad Vodka or larp reads itself through
SDL 3, PlayStation pads included (Vodka ships `SDL3.dll`; larp reads PlayStation pads only when `SDL3.dll` is in its
`bin` folder).

Text prompts (bookmark names, searches, coordinates): type, Enter saves, Esc cancels.

## Badges

- **(no badge)**: built on natives that were checked in the running game (by ViceMenu, ViceHook or ScriptHook VI).
- **EXP**: built on natives that exist in your build but whose GTA VI arguments haven't been confirmed in game.
  They're on by default; *Menu Settings > Experimental Options* locks them.
- **N/A**: no native for it exists in 1.0.2.1 yet. The row explains why and names the working alternative.

*Menu Settings > Diagnostics* checks every feature's natives live in your game.

## Known limits (alpha)

These need a native function GTA VI 1.0.2.1 doesn't have, or one nobody has found yet. The rows are in the menu,
marked **N/A**, and say what to use instead. The full list, with the reasons, is in [docs/KNOWN-LIMITS.md](docs/KNOWN-LIMITS.md).

- Custom RGB vehicle paint, liveries and part upgrades (engine power and top speed work).
- Playing a single animation clip. On Jason and Lucia, hairstyles, hair colour, makeup and tattoos can be changed
  but not taken off. Clothing on NPCs, spawned peds and models is EXP: a piece made for another body may not show,
  and the game can dress an ambient ped again when it reloads it.
- Aborting a mission or skipping a checkpoint directly, hiding the game's own HUD.
- Cash & Bank is for game build 1.0.2.1 only (it checks the build and switches itself off on any other). Pocket cash
  and BuckMe are held to the save's own limits, read from the game ($20,000 and $100,000 early in the story). Family
  Savings is shown, not changed. While you play as another model, money belongs to that model's own inventory. See [research/cash/NOTES.md](research/cash/NOTES.md).
- Keep My Money & Weapons (EXP): ammo is shared and counted right, but after a swap the HUD shows the reserve one clip
  too high (clip + reserve) until the game is restarted. **Don't save while you're a model**: the save loads as Lucia.
  Restore Original Character first.
- Jason's and Lucia's saved looks spawn a separate ped in that look; the story characters themselves aren't changed.
  Story characters the game hasn't loaded yet can't be spawned, and some can't be named from the game (Right
  renames them).
- Vehicle Spawner > Placement > On the Road is EXP (the game's road nodes, not yet checked in game); Beside You is the default.
- World: Clear Area works; Spare Story Missions and the game's own `CLEAR_AREA` flags aren't confirmed in game, and densities, Peds Flee, No Random Police and Gravity are EXP.
- Body Shape is EXP and for Jason and Lucia only (never a model you became); don't run it together with the Modmee
  Character Editor itself.
- Bodyguards: police outfits can't be guards (the game turns them on you when you're wanted). See [research/bodyguards/POLICE.md](research/bodyguards/POLICE.md).
- After installing a new build, restart the game: Reload Plugins is for reloading the same build, and a reload
  across two different builds can crash.
- larp only: larp can stop with "GPU device removed"; the fix is the NVIDIA driver setting 0x001abc0f. larp's own
  first person (F7) and PureKerosene's First Person (F12) are two ways to one view: use one; the same goes for
  Vodka's own first person. See [research/larp/NOTES.md](research/larp/NOTES.md).

## Building from source

PureKerosene builds with **Zig** (no Visual Studio needed), on Windows, Linux or macOS:

1. Install Python 3 and Zig's Python package: `pip install ziglang`.
2. In the source folder, run `sh larp-mods/build.sh .` (on Windows, from Git Bash). It builds against the ViceHook SDK
   in `sdk\vicehook` and writes `build\PureKerosene.asi`.

The first build also fetches [Dear ImGui](https://github.com/ocornut/imgui) v1.91.5 (MIT) and
[MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2) into `third\` for the in-game DX12 renderer.
`larp-mods/vicehook/build.sh` builds our `ViceHook.dll` (see [ViceHook](#vicehook)).

The version lives in `src\version.h` (shown in game as `0.10.1-alpha-PK`): bump it for every build you hand out.
`build.bat` and `release.bat` are Kerosene's MSVC scripts; they still name the output `Kerosene.asi` and aren't used
for PureKerosene.

How the code is organised, the data files and the research notes are in [docs/DEVELOPING.md](docs/DEVELOPING.md). Writing your own menu pages as an addon: [docs/ADDONS.md](docs/ADDONS.md); the examples are in `examples\`.

**Following Kerosene:** new Kerosene releases are reviewed commit by commit; what's worth having is cherry-picked onto
a work branch (PureKerosene's own changes win any conflict), tested in game, and merged into `dx12-menu`.

## Credits

- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and the Kerosene contributors: the menu PureKerosene
  is built on, and everything credited below.
- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT): the script hook PureKerosene runs on. Its SDK headers ship in
  `sdk\vicehook` (with its licence and notices). Our `ViceHook.dll` is built from the
  [`larp-support`](https://github.com/ACDevkit/vicehook/tree/larp-support) branch: upstream 0.3.2 (which merged the
  darner support, [pull request #3](https://github.com/0x000NULL/vicehook/pull/3)) plus larp support and SDL 3 pads,
  with our patch on top (see [ViceHook](#vicehook)).
- ScriptHook VI's GTA VI NativeDB (CC BY 4.0): native names and signatures, through ViceHook's `natives.h`.
- ViceViewerVI / OpenVI-CE public name list (MIT): model names, and the friendly ped names made from them.
- vicerpf: archive tool used by the data scripts in `tools/`.
- [arcalone](https://github.com/arcalone) ([issue #13](https://github.com/ACDevkit/Kerosene/issues/13)): found why Take
  Off Everything failed and the game's MetaPed removal routine and base-body layers behind the new one, and tested it.
- [nvianin](https://github.com/nvianin) ([issue #1](https://github.com/ACDevkit/Kerosene/issues/1)): the CMetaPed
  load-and-equip path (item key, all-LOD mask, loading, RemoveMetaPedItem, ped checks) behind the wardrobe for NPCs,
  spawned peds and models, tested under larp, and the crash to avoid with the game's own async equip.
- [dschmidt10](https://github.com/dschmidt10) ([pull request #26](https://github.com/ACDevkit/Kerosene/pull/26)): Character
  Looks, any ped in one of its model's own looks, tested in game. The game routines and their order come from the
  [Protagonist Swap Mod](https://github.com/Sweet-Victory/protagonist-swap-mod) by Sweet-Victory (GPL-3.0-or-later;
  `looks.cpp` is its own code calling the game).
- [lemonteaau](https://github.com/lemonteaau) ([pull request #16](https://github.com/ACDevkit/Kerosene/pull/16)): No Ragdoll that holds against explosions, and the
  high-fall recovery, tested in game.
- [NaVAWU](https://github.com/NaVAWU) ([pull request #30](https://github.com/ACDevkit/Kerosene/pull/30)): the addon API
  (`include/kerosene_addon.h`, `src/addons.cpp`, `docs/ADDONS.md`, the two examples and their simulator test).
- [Modmee](https://github.com/Modmee) ([Modmee Character Editor](https://github.com/Modmee/modmee-character-editor),
  GPL-3.0-or-later, used with its author's permission): how Body Shape works, the body controls, size, the pose hook,
  face shape, clothes fit, bounce and standing height. `bodyshape.cpp` is its own code written from it.
- KLVS and Z-ROX: the research and data the Modmee Character Editor is built on (the body-control store, the setter and
  the bone look-up).
- SixNG by holdmysocks, the library behind OpenVI by TheoBIET (GPL-3.0): the game's own
  names of the body controls.
- [xuanwoa](https://github.com/xuanwoa) ([pull request #15](https://github.com/ACDevkit/Kerosene/pull/15)): the translation system (`src/i18n.cpp`, `data/locales`,
  `docs/TRANSLATING.md`, `tools/validate_locales.py`) and the Simplified Chinese translation.
- [wangziyi12939](https://github.com/wangziyi12939): an independent zh-CN implementation shared on pull request #15
  (CJK text width and wrapping, non-Latin titles in the normal font), which the Chinese wrapping follows.
- [GTA VI Landmarks Data](https://map.gtadb.org) (CC BY 4.0) by gtadb.org and contributors: the positions in
  `locations.txt`. Changes: reformatted, regions and categories added, only places with a position kept.
- [KillianG/gta6-mod-sdk](https://github.com/KillianG/gta6-mod-sdk) and [letilav0/VISE](https://github.com/letilav0/VISE)
  (MIT): how to reach the wallet (Add / Set Cash, BuckMe); VISE and KillianG's gta6-cheat-menu: the weapon carry limits
  behind Loadouts; VISE: the vehicle mod component the `vmod` probe reads.
- [ChuangHoward902/first-person-native](https://github.com/ChuangHoward902/first-person-native) (MIT): the camera fields
  and call behind First Person.
- [openrage](https://github.com/ragetools/openrage) (MIT): the blip natives and names behind Game Minimap Blips.
- [oakboat/gta6master](https://github.com/oakboat/gta6master) (MIT): the `CLEAR_AREA` flags and the ambient ped density
  native used by World.
- [Dear ImGui](https://github.com/ocornut/imgui) (MIT) and [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2):
  the in-game DX12 renderer.
- [Menyoo DX12](https://github.com/joeplenty/menyoo-dx12): the layout of the Cash & Bank page follows its page (no
  code from it is used).

Each finding was checked against the game exe, and the code is its own; `release\THIRD-PARTY.txt` has the details.

Not affiliated with Rockstar Games or Take-Two. Story mode only; PureKerosene never touches online play. This repository
contains no game files: the scripts in `tools/` read your own copy.

### Kerosene

PureKerosene wouldn't exist without Kerosene. Its official links:

[Watch the Kerosene 0.9.0 showcase](https://www.youtube.com/watch?v=_8GTZNQ_laI)

[Download the latest Kerosene release](https://github.com/ACDevkit/Kerosene/releases/latest) · [kerosene.gg](https://kerosene.gg)

**Community:** [Discord](https://discord.gg/sDN7XhsYy7) · [Fluxer](https://fluxer.gg/FzUNNmdM) · [YouTube](https://www.youtube.com/@GetKerosene) · [X](https://x.com/KEROSENEGG)

## Licence

PureKerosene is MIT-licensed (`LICENSE`), copyright (c) 2026 ACDevkit and the Kerosene contributors; PureKerosene's
changes are under the same licence. The official Kerosene source is
[github.com/ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene) and its official site is [kerosene.gg](https://kerosene.gg).
Forks and rebuilds are welcome under the MIT terms: keep the copyright and permission notice in `LICENSE`, and keep the
third-party credits above and in `release\THIRD-PARTY.txt`, which carry their own terms (the NativeDB and the landmarks
data need attribution under CC BY 4.0). Third-party parts keep their own licences.
