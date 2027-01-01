# Revolt - [Syndicate (1993)](https://en.wikipedia.org/wiki/Syndicate_(1993_video_game)) remaster

![Screenshot](screenshot.png)

## Improvements

Make it playable with modern controls and high-resolution screens.

- Fullscreen by default, preserving aspect ratio as in the original DOS game.
- Configurable scaling. Set for example scale_factor = 3 in user.conf. Default is calculated depending on resolution.
- See more of the map in a zoomed out view, pixel-perfect integer scaled.
- Hold down Tab (or the middle mouse button) to pan the view using the mouse.
- Smooth panning with WASD keys.
- High framerate. If you have a 144 Hz monitor scrolling is 144 fps (for example).
- Faster menu transitions.
- Double press key 1-4 to center on agent.
- Data files from [GOG](https://www.gog.com/en/game/syndicate) works.
- Accurate game logic verified against the original (In Progress).
- Uses original .GAM save file format, fully compatible with DOS version. 

## Credits
This project is a fork of [FreeSynd](https://freesynd.sourceforge.io).

The disassembly in [syndicatfx](https://github.com/swfans/syndicatfx) was used as reference.

## Controls

### World map
 * Left / Right : Move the mission selector on the map screen.
 * Up / Down : Increase / decrease the tax rate of the selected country by 1%.
   Holding Control while clicking the on-screen button changes the rate by 10%.
   Rates above 30% make the population rebellious (the mission must be played
   again); rates below 30% upgrade the population status to "very happy".

### Agent equipment
 * Right click on an agent number : (de-)activates the agent.
 * Right click and drag a weapon onto an agent number : exchange the weapon.

### In mission
 * 1 - 4: select the corresponding agent. Press the same key again quickly to
   center the view on that agent; hold Control to add/remove the agent from the
   current selection.
 * 0 (or the top-left key):
   select all agents, or only the leader.
 * Arrow keys or W A S D: scroll the map.
 * Hold Tab (or the middle mouse button) and move the mouse: pan the view.
 * Mouse wheel: raise or lower the Adrenaline, Perception and Intelligence
   levels of all selected agents.
 * Page Up / Page Down: increase or decrease the display scale (1x-5x, capped
   so the in-game HUD stays fully visible).
 * Backspace: cycle the in-game HUD layout.
 * End: show/hide the agent names above the agent cards in the modern layout.
 * Home: show/hide the NC date/time clock in the top-right corner.
 * P: pause the game.
 * Q: save a screenshot to `~/.revolt/screenshots`.
 * Ctrl + D: self-destruct the selected agent(s). A Mod Chest v2/v3 will
   explode and damage everything nearby.
 * F1 - F8: select/deselect an inventory item.
 * Left click an inventory item: (de-)select or activate it.
 * Right click an inventory item: drop it on the ground.
 * Left click the ground: order the selected agent(s) to walk there in tight
   formation. Left click on an agent's own tile: a group that is still
   together disperses into a wide diamond around the click.
 * Right click: shoot at the target or point under the cursor.
 * Hold both mouse buttons: Panic Mode. The selected agents draw their best
   weapon and their Adrenaline/Perception/Intelligence effects are pinned to
   the maximum.
 * Left click an item on the map: order the agent(s) to pick it up.
 * Left click a vehicle: order the agent(s) to enter or leave it.
 * Left click on a person: order the agent(s) to follow him/her.
 * Space: continue after a mission succeeds or fails.
 * Escape: abort the current mission.

## Data files
Original game data files are needed and are **not** included with this project.

See [DATA.md](DATA.md) for where to put them.

## Configuration

Revolt stores a single per-user `user.conf` and the save games in a `.revolt`
folder in your home directory:

- Linux / macOS: `~/.revolt/user.conf`, saves in `~/.revolt/save/`
- Windows: `%USERPROFILE%\.revolt\user.conf`, saves in `%USERPROFILE%\.revolt\save\`

Saves use the **original DOS `.GAM` format** (`NN.GAM`, slots 0..9), so they can
be dropped in without renaming: a save made by the original loads in Revolt, and
a save made by Revolt loads in the original. Revolt writes uppercase `NN.GAM`
and also finds lowercase `NN.gam`.

The file is created on first run.

### Command-line options

| Option | Argument | Description |
| --- | --- | --- |
| `-n`, `--nosound` | — | Disable sound and music. |
| `-m`, `--mission` | `<id>` | Start directly on the given mission (1–50). |
| `-c`, `--cheat` | `<codes>` | Colon-separated cheat codes (e.g. `-c "STACKED:DO IT AGAIN"`). |
| `-l`, `--log` | `<flag>` | Log flags separated by `:`. **Debug builds only**. |
| `-h`, `--help` | — | Show help and exit. |

### `user.conf` settings

| Key | Type / values | Default | Description |
| --- | --- | --- | --- |
| `fullscreen` | bool | `true` | Run in fullscreen mode. |
| `scale_factor` | int | `0` | Forced integer pixel scale; `0` picks a factor from the screen resolution. |
| `hud_layout` | int `0`–`2` | `0` | In-game HUD layout: `0` = modern, `1` = classic, `2` = hidden. |
| `hud_names` | bool | `true` | Show the agent names above the cards in the modern HUD layout. Toggled with End in game. |
| `hud_time` | bool | `true` | Show the NC date/time clock in the top-right corner during a mission. Toggled with Home in game. |
| `language` | `en`, `fr`, `it`, `de`, `es` | `en` | UI language. |
| `cheat_codes` | colon-separated codes | empty | Cheat codes activated on every launch.|
| `sfx_volume` | int 0–100 | `100` | Sound-effects volume.|
| `music_volume` | int 0–100 | `100` | Music volume. |
| `play_intro` | bool | `true` | Play the introduction. Set to `false` automatically after the first launch. |
| `original_data_dir` | path | empty | Path to the original Syndicate "DATA" directory. Empty means auto-detect. |

## Cheat codes

| Code | Effect | Agent loadout | In the original? |
| --- | --- | --- | --- |
| `DO IT AGAIN` | Replay completed missions; complete the current one instantly. | — | Yes |
| `NUK THEM` | Unlock all missions. | — | Yes |
| `ROB A BANK` | Add $100,000,000 to funds. | — | Yes |
| `TO THE TOP` | Funds, all missions, all weapons and mods unlocked. | — | Yes |
| `COOPER TEAM` | Funds, all missions, all weapons and mods unlocked, female recruits. | All V3 mods + fancy weapon set. | Yes |
| `WATCH THE CLOCK` | Accelerate time (faster research). | — | Yes |
| `STACKED` | Funds, all missions, all weapons and mods unlocked. | All V3 mods + Minigun + MediKit. | No |

## Build dependencies

### Must be installed beforehand
* [CMake](https://cmake.org/) >= 3.28
* [Git](https://git-scm.com/)
* [SDL3](https://github.com/libsdl-org/SDL)
* [SDL3_image](https://github.com/libsdl-org/SDL_image)
* [SDL3_mixer](https://github.com/libsdl-org/SDL_mixer)

### Optional
* [Catch2](https://github.com/catchorg/Catch2)
* [dylibbundler](https://github.com/auriamg/macdylibbundler)

### Downloaded automatically if missing
* [CLI11](https://github.com/CLIUtils/CLI11)
* [utfcpp](https://github.com/nemtrif/utfcpp)
* [CRC++](https://github.com/d-bahr/CRCpp)
* [libADLMIDI](https://github.com/Wohlstand/libADLMIDI)

```bash
cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_MAKE_PROGRAM=ninja -G Ninja -B build
cmake --build build --target all -j 6
```

### Start with lots of cash and all weapons and mods unlocked
./revolt -m 18 -c "STACKED"

## TODO
* No edge panning if Windowed mode.
* Clock and active paused text should only show in modern hud mode, not in classic and hidden
* Improve accuracy of game logic, agent AI, NPC AI, pathfinding etc.
* American Revolt support.

## Wild ideas
* American Revolt expansion has 10 multiplayer maps. I never got to experience NetBIOS multiplayer in Syndicate back in the day. It is the end goal of this project to be able to play Syndicate LAN TCP/IP multiplayer.
* Option to see inside buildings when agent enter a building. Should be possible to do with agent/npc brown drawn outline when inside.
* DONE Modern HUD layouts that can be cycled with Backspace in game. Bottom corners HUD layout.
* DONE Display agents names in HUD.
* Interpolate the animations of agents, NPCs, cars etc. Smoother animations without affecting game speed.
* DONE Option to render menus/intro 320x200, 640x400, 1:1.2 fullscreen (like today), or CRT shader scaled.
* DONE Active pause.
* Make research, world map, clock, equip exist "in mission", as interactive popout UI. So you can research, change taxes etc while playing a mission.
* WASD for agent walking instead of panning?
* Make the map/scanner click to expand, to view a much larger chunk of the map.
* Excessive burning effects feature. Much longer burn time and larger fires than the original, on for example cars.
* Mod support. In addition to DATADISK (American Revolt) there could exist additional folders with custom made maps, missions, campaign, etc.
* Investigate palettes. Could a "night mode" be implemented?
