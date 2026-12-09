# larp-mods: our changes on top of Kerosene

Branch `main` follows the upstream project (ACDevkit/Kerosene). This branch adds, on top of 0.10.0-alpha:

- `src/extras.cpp`: item spawner (Apple, Protein Bar, Protein Shake, Raine Water), Infinite Boost / Restore Boost, Clean Character, Buffs & Full Restore
- `src/toasts.cpp`: own notifications (on/off, size, bar colour, position, duration) under Menu Settings > Notifications
- key binds on action rows, clearable hotkeys, Mute Game Input While Open (src/ui.cpp, src/settings.cpp, src/core.h)
- Minute row steps by 1

Build (Zig, no Visual Studio): `larp-mods/build.sh .`  ->  `build/Kerosene.asi`

To update: merge the new upstream release into this branch (`git merge upstream/main`), fix any conflicts, rebuild.
