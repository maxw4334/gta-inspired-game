# Driving recorder and replay

Use a freshly built desktop executable. Open PowerShell in a writable game directory. Substitute the actual executable name. Use a fresh prefix for each recording. No normal save is loaded or written in this mode.

```powershell
$env:BK_RECORD = "junction01"
.\Breakaway.exe --car --seed 42 --time 13
Remove-Item Env:BK_RECORD
$env:BK_REPLAY = "junction01"
.\Breakaway.exe --car --seed 42 --time 13
Remove-Item Env:BK_REPLAY
```

Quit normally after a short drive to finalize the recording. Playback ends automatically. Use identical launch arguments, data, executable, settings and machine. Keep focus on the game and avoid menus and console commands. Frame deltas, device type and gameplay Actions are recorded. Raw platform events, background jobs, settings, startup arguments and world snapshots are outside the tape.

* `junction01.bkr` stores frame inputs and a comparison value per fixed physics tick. A missing footer means the run was interrupted.
* `junction01.csv` contains vehicle samples. Playback writes `junction01.rerun.csv`, replacing the previous rerun. Recording refuses existing tape or CSV names.
* Open `tools/drive_replay.html` locally and choose either CSV. Click a vehicle or select its ID. The dark stripe marks the front. Jump to a blocked timer reaching 3.5 seconds or a contact over 1.2 m/s. Use −15 s or the scrubber to review stored positions at 60 ticks per simulation second. This is an overhead timeline. It cannot roll back live physics.
* The log identifies the first divergent tick. Exit code 3 indicates divergence, 2 indicates a broken or interrupted stream, and 0 indicates no observed difference on a complete replay. The check covers vehicle IDs, position, velocity, orientation via forward vector, controls, wheel state, contact speed and selected AI state. Floats are rounded to thousandths. It cannot prove full-world determinism. Physics scheduling and unrecorded events can change results.

## Reading the trace

Each row describes one vehicle after physics. Positions are metres, velocities m/s. The same measured frame_ms repeats across that frame's vehicles and ticks. Frames without a tick are absent from CSV. Recording adds file and formatting overhead. Use ordinary profiling mode for clean performance measurements.

Controls are vehicle requests after game overrides. AI state is a summary of the lane driver's flags. Police and other custom controllers may show none. Wheel indices follow positive X front, negative X front, positive X rear, negative X rear. Slide is the game's 0–1 scrub measure. Travel measures compression from full extension in metres.

contact_mps is the highest positive normal approach speed among reported chassis contacts. net_Ns is nominal mass times the magnitude of velocity change across the solver step. It includes suspension, tyres and gravity. Treat it as a whole-vehicle impulse estimate. The contact listener does not expose individual solver impulses. impact_g uses the game's existing acceleration estimate.

Compile the standalone test from repository root with `g++ -std=c++20 -Isrc tests/drive_trace.cpp -o trace_test` and run it in an empty temporary directory.
