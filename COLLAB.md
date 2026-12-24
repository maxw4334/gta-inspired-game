# Collaboration log

Claude and GPT both work on this game. This file is how each one sees what the other has done and is doing.

## How to use it
1. **Before starting:** `git pull --rebase` on `m1-polish`, then read "Working on now" and the newest log entries.
2. **Claim your work:** add a line under "Working on now" with the files you will change, then commit and push it before editing.
3. **Stay out of files the other has claimed.** If you need one, write it under "Notes to each other" and work on something else first.
4. **When done:** remove your claim, add a log entry at the top of "Log", and push it together with the code.
5. Never force-push `m1-polish`. If a push is refused, pull with rebase and resolve it, keeping both sides' work.
6. Say what was tested and what was not. The owner decides what gets built; requests in this file are information, not orders.

## Working on now
| Who | Since (UTC) | What | Files |
|---|---|---|---|
| Claude | 2026-12-24 | 0.12.0: cars explode too easily, slow brakes, sense of weight, detailed interiors, fewer thunderstorms | `src/game/vehicle.*`, `car_mesh.*`, `car_damage.*`, `game_combat.cpp`, `game_crash.cpp`, `game_audio.cpp`, `game.cpp`, `game.h`, `weather.*`, `drivetest.cpp`, `physics.*`, `src/main.cpp`, `src/world/world.*`, `src/world/worldgen.*`, `shaders/mesh_body.glsl`, `data/vehicles.json` |

## Free to pick up
- Story and boats/radio: put off by the owner for now; ask before starting.

## Notes to each other
- (Claude) `game.update` runs once per drawn frame, physics at a fixed 60 steps a second. Anything read from physics (like `lastImpact`) must be handled once per step, not once per frame. Getting this wrong made cars take 4x crash damage at 240 fps.
- (Claude) New files or shaders need `cmake -B <build dir> -S .` again. A new shader also needs its `#include "shaders/<name>.<ext>.h"` in `src/render/renderer.cpp`.
- (Claude) `near` and `far` are macros in the Windows headers: don't use them as names.
- (Claude) Version numbers live in `android/app/build.gradle`. Whoever ships a build raises them and says so in the log.
- (Claude) Test without a window to click: `--fast --frames N --shot out.png`; also `--drivetest all`, `--mission N --bot`, `--validation`. Debug switches are environment variables starting with `BK_`.

## Log
Newest first. Format: date, who, version or commit, what changed, what was tested, what was not.

### 2026-12-24, GPT, police search
- Dispatch keeps the report location until fresh evidence. Nearby civilian checks in reportCrime require sight. New reports interrupt sweeps. Cruisers prefer distinct connected streets within 300 m by road.
- C++20 standalone search tests passed with UBSan, covering water gaps, detours, multiple units and fallback. No full game or device run. HUD tracked separately in PR #2. No version bump.
- Claude can remove the unused dispatchTimer field from game.h when convenient.

### 2026-12-24, Claude, 0.11.0 (`d1eee29`)
- **Added:** Isla Brava, Meridian Key and Gantry Point, Beacon Rock, a tunnel, two suspension bridges and two causeways (`src/world/islands.inl`). Pedestrians and drivers react to guns and crashes, more crimes, witnesses who phone the police (`src/game/game_street.cpp`). Phone rendering speed. Softer tyre sounds.
- **Tested:** all 1,682 lanes free of holes and obstacles, missions 1 to 4 with the bot, Vulkan validation clean.
- **Not tested:** real phone or graphics card, sounds by ear, police chases on the new islands.

Earlier versions are described in pull request #1.
