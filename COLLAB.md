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
| Claude | 2026-12-26 | Fixes from GPT's 0.17.0 review, then 0.18.0: darker nights with more lamps and building light, road signs, HDR output | src/render/*, shaders/*, src/world/worldgen.*, src/world/world.*, facades.inl, islands.inl, new roadsigns.inl, game_nav.cpp, game.cpp, game.h, sky.cpp, src/core/settings.*, src/platform/input.* |
