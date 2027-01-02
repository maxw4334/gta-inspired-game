# Breakaway

A small open-world crime sandbox set in **Port Solace**, a stylised Florida-like city with a beach strip, a harbour, the Glades and a chain of keys joined by an overseas highway. It is written from scratch in C++20 on Vulkan 1.3 and runs on Windows and Android, with keyboard/mouse, controller and touch input.

This is a personal test project and is not distributed.

| | |
|---|---|
| ![Aerial](docs/aerial.jpg) | ![Night](docs/night.jpg) |
| ![Coral Keys](docs/keys.jpg) | ![Touch controls](docs/touchcar.jpg) |

## Status: version 0.64.0

Latest changes:
- **0.64:** the World Builder draws water (lakes, creeks, canals and marsh patches with rounded edges, each at a height of its own, with the basin dug for it and a boat lane that turns red where a bridge is too low) and brushes on plants (marsh, coast, city and hills, with new mangroves, pines and sawgrass); one can swim in a lake that lies above the sea; the western marsh is brown and still instead of white with surf; The Slack Tide, a bar and grill on a deck over the water at Neon Beach; one way round the airport terminal; lights at a busy all-way stop; fuller roads and car parks as a test, off unless chosen.
- **0.63:** fences that give way (chain link, wood, railings, site boards: some speed and a dent, and they lie flat where they stood); ways in from the road with the curb dropped for motels, gas stations, parking lots, workshops and yards; police who keep up outside the city, coming from ahead as well as from behind; Auto Drive that goes round what stands in its lane instead of giving up; calmer chrome and dashboards; sirens that step back while the dispatcher talks; no more wheels sinking into the Glades.
- **0.62:** the Traffic view of the World Builder (flow and volume painted on every lane, the five worst jams, what holds them and what would help, where each car is going, which roads are too tight for which car); police who speak on the radio, four agencies with voices of their own; walls, houses and car bodies that muffle, five kinds of road under the tires; Auto Drive that slows for corners, goes round the block, turns round in dead ends and lets go only when one means it; readable gas station, diner and club signs; a calmer tunnel; getting out of a car without a stop.
- **0.61:** sound that comes from where it is made (OpenAL Soft: distance, air, passing by, echoes of seven kinds of place, windows that muffle), an HRTF setting for headphones and a speaker test; the radio stays with the car one gets out of; every street has a name, on signs, GPS, dashboards and the police radio, and can be renamed in the World Builder; traffic that keeps right of way, stops for signs, backs up gently and has somewhere to go; fewer jams; yield, ALL-WAY and CROSS TRAFFIC signs; people on the beach; Y or Triangle in every prompt, tap for the car, hold for the rest.
- **0.60:** the World Builder draws straight, curved, continuous and parallel roads, turns one kind of road into another, shows length, angle, height and grade at the cursor, stamps roundabouts and interchanges, and lays out parking, yards, beaches and aprons of any shape; a loadout wheel for guns and pockets; airliners one can board and have pushed back; crash barrels, bending posts and exit boards where ramps part; a map legend for car services.
- **0.59:** every car's screens are live: map, route, next turn, song, speed and range, on seven kinds of dashboard from a cassette radio to one bent pane of glass, dark at night; a gym with a treadmill and a punching bag one works at, a drive-thru with its board, window and lot, and a modeled airliner at the gates.
- **0.58:** ground that stays under every road and junction whatever the brush does to it, bridges and ramps whose decks follow the road, country corners eased into curves; the World Builder turns things by key, wheel and number, with an arrow that shows the front; six new cars (an electric crossover with a full-width light bar and a two-screen dashboard, a flat-sided electric truck, two family sedans, two hybrids); 21 guns with suppressors, sights and longer magazines, a grenade launcher and a rocket launcher, racks, cases and stat cards in the gun shop; Port Solace International Airport; the owner's January map.
- **0.57:** buildings put together from parts (setback towers, podiums, twin towers with a bridge, round and cut-corner towers, curved and terraced resorts, courts with pools, corner drums, lofts, strip malls, barrel-roofed sheds, tank yards), a working harbor on the north shore where container ships berth, are unloaded by cranes and sail, imported cars on the wharf, three restaurants on the water with moorings and evening boats, more on the beach, rooms behind the windows by day, floodlights that light the ground, and 88 more models in the World Builder with filters by district.
- **0.56:** four planes to fly from the airfield and a seaplane at its mooring, with cockpit and chase views; the World Builder shapes the land (raise, lower, flatten, smooth, slope, new land, shoreline), lays out parking lots, parks and plazas, sets traffic lights and stop signs, raises and lowers bridges, and places missions; the owner's own map is the city now, with its roundabouts, boulevard and new bridges; read-outs for drift, stability control and anti-lock that show what the car does.
- **0.55:** the World Builder changes the city itself: draw streets, avenues, one-way roads, ramps, bridges and roundabouts that couple with what is there (setbacks, round corners, crossings, signs, traffic and GPS), bulldoze buildings, yards, roads or trees one by one or by the box, all with undo; notes that wrap; hover over a car to see why it has stopped. The Palm Isle bridge no longer jams, and people keep off the street when a car comes at them.
- **0.54:** the World Builder (a separate desktop program: the city from above, 59 models to place, move, turn and resize, notes pinned to the map, undo, the game's own graphics settings, and Play Here to try it on the spot), a fenced yard with a lock-up for each of the eleven fences, a starter safehouse with a two-car garage, a sharper map with true road widths, picture icons and legend tabs, and a minimap that can hide or turn into a compass.
- **0.53:** the Glades airfield rebuilt (runway 18/36 with its markings and lights, taxiway, apron, three open hangars, terminal, glazed tower with radar and beacon, fuel farm, fence and gate), four aircraft models, two planes that take off, fly a circuit and land, shooting out of car windows, and a developer menu on F6.
- **0.52:** a street plan with ranks (avenues with a turning lane, collectors with marked parking and bus bays, back streets that end in small squares before the avenues), signals where downtown needs them, house lots with proper front and back yards, drifts you can hold, brakes with bite, a film crew for Auto Drive, fences in every neighborhood with places of their own, bigger takes, guided lessons, signs on both faces, gas pumps with wreckage.
- **0.51:** carjackings you can see (yanked out, shoved out of the far door, hands up, or hanging on to the moving car), wider city streets, solid car doors and buildings for everybody on foot, junctions that stay clear, traffic that untangles itself.
- **0.50:** direction arrows on the road, quicker Auto Drive, painted parking spaces that traffic uses, plastic trim that tears off, a details card for any car you stand beside, police who get past traffic and run when they are stuck, the console on F5.
- **0.49:** payday lenders to rob at three places (a guard to talk down, face down or knock out, tellers behind armoured glass, a staff door to pick, a steel door to blow, a safe of marked bills that only a fence will change), a bandana, and men who stand, walk and run differently: knees nearly straight at rest, level hips, arms driven back, broader shoulders.
- **0.48.1:** car doors that line up with their window pillars on every model, rear door edges that follow the wheel arch, and front doors that open as one piece: panel, window frame, glass and mirror.
- **0.48:** 23 new cars with faces of their own (big SUVs, electric cars, hybrids, 1990s luxury sedans, all-wheel-drive wagons, boxy 4x4s), five kinds of all-wheel drive that behave differently, stability control and tire profiles, front-, rear- and all-wheel-drive cars that each handle their own way, charging bays and quick filling, working dashboards with warning lamps, more pickups in the suburbs and the Glades, and about 3 ms less processor time per frame expected on desktops.
- **0.47 (Windows x64 and ARM; the phone version keeps its own renderer):** temporal anti-aliasing with a sharpness slider, reflections of the scene in wet streets, windows and car paint, light that bounces between streets and walls, and optional light ray tracing for reflections beyond the picture and fine contact shadows. Everyone: call one of your own cars to you or find it with GPS, and sell stolen goods at bars.
- **0.46.1:** explosions that matter (grenades, gas pumps, fuel caps, cars that set each other off), tires that can be shot out one by one and spike strips that work on every car, engines that wear out apart from the bodywork, harder-hitting guns, SWAT helmets that come off, officers who use car doors as cover, far denser traffic around the player, Auto Drive that goes round parked cars, darker places you can see in at night, performance parts at Afterglow Customs, four all-wheel-drive cars, and no more mini game for locks.
- **0.46:** real hand-to-hand fighting (punches, knees, kicks, guard, counter, a blow with the pistol), a green $ on the map and over the door of every shop that can be robbed, clerks who are real people, Circuit Cove electronics stores with eight gadgets, and officers who stop short, give orders and use a stun gun before anything worse.
- **0.45:** talk to strangers (greet, chat, provoke, calm down) and mind who you bump into, gas pumps that fill up and repair, a real beach at Neon Beach, warmer sun with deeper shade, a gun that goes away when nothing is going on, wading, climbing out of pools, and police who no longer turn up on your way out once you have lost them.
- **0.44:** a rebuilt tunnel to Isla Brava with light that changes as you go in and out, island shopfronts and names, cars that lean far less in town, a calmer Auto Drive camera, and districts with their own traffic, people and rhythm.
- **0.43:** rob a gas station from the front (gun on the clerk) or quietly through the back door, robbery reactions in other stores, stolen goods to sell, and police who close in, space out and turn round better in a chase.
- **0.42:** a neck and head that move, legs that no longer pinch in or cross, and lived-in residential streets with fences, awnings, plants, poles and wires.
- **0.41:** a new walk, run and sprint, shoulders and hips that turn against each other, dark clothes that show their folds, and a slower pace again.
- **0.40:** a more deliberate world: people, police, camera and aim lock all have weight, with speed that builds, a moment before a reaction, and eased starts and stops.
- **0.39:** aim lock for controller and touch, with a health ring and flicks between targets; a torso that twists, leans and creases his shirt; swimming in the sea and pools; the car you load back into no longer has a twin.
- **0.38:** quicker, calmer movement on foot and better touch controls; guns that jump in the hands; people fall the way the bullet sends them; a visible sun with lens glare; volumetric clouds on every platform; a suburb and trailer park in the Glades.
- **0.37:** motion capture under the whole of the movement on foot (about 23 minutes of clips, picked by motion matching), with aim, recoil, wounds and foot planting laid over it; different ways of walking; real limps; cloth and hair on springs.
- **0.36:** cars pull the moment the brakes come off and move with more weight; every shot goes through the hands, shoulders and knees, with a real muzzle flash; reloads worked by hand; running, stopping and turning with weight; all garage entrances kept clear.
- **0.35:** wounds that last (a leg hit hobbles, clutches it and gives out); two-stage car theft with a Slim Jim or a smashed window, then the ignition; a status card for the car; Auto Drive along the GPS route with a cinematic camera; people walk on while they call the police.
- **0.34.1 (Android):** shadows no longer flicker when the camera moves.
- **0.34:** bullets hit body parts, with wounds that last (a leg hit trips a runner and leaves a limp, a headshot kills); cheaper, smoother shadows on phones; calmer cars over kerbs; roomier garage menu; targets match their names.
- **0.33:** drive-in garages of four kinds at eight places, spoilers and underglow, a big map sorted by kind of place, one performance overlay for every platform.
- **0.32:** crimes go through a 911 call and dispatch, tackles can be fought off, radio plays WAV, MP3 and FLAC, separate volumes, job retry.
- **0.31:** saves where you are, cover, bailing out of moving cars, locks, alarms and trackers on parked cars.
- **0.30:** Fresh Coat Auto workshop: performance parts, paint, wheels, tint, owned cars.

Next: night and dusk (darker unlit streets, lamps of two colors, brake lights on the asphalt, shutters, bridges led by the skyline), an observatory on the southern hill, the bank's back office and duffel bags.

Working now:
- **World:** a procedural 4×4 km map (seed 1337).
  - Districts: Downtown, Midtown, Palmetto Heights, the Harbor District, the Sawgrass Glades and Neon Beach.
  - Islands: Palm Isle and three Coral Keys linked by a causeway.
  - A road graph with bridges, about 1.5M triangles of buildings, palms, street lamps and parked cars.
- **Rendering:**
  - Vulkan 1.3 (dynamic rendering, sync2), volk and VMA, with a reversed-Z infinite projection and camera-relative coordinates.
  - Two-cascade shadows from the sun and moon, shadows of people, cars, posts and signs from street lamps, headlights and the police searchlight, contact shadows, and an HDR pipeline with ACES tonemapping.
  - Windows only: every pixel knows how it moved, which feeds temporal anti-aliasing that also upscales; screen space reflections; bounced light from 8,192 probes that look through a coarse block model of the city; and, where the graphics card has it (`VK_KHR_ray_query`), rays for what the picture can't show in reflections and for contact shadows, held to a frame rate you choose.
  - Automatic render scale (the default on phones): the resolution follows the GPU's load to hold 60 fps. The frame-rate line on phones shows GPU time by stage.
  - Procedural facade windows that light up at night, and lamp light pools on the streets.
  - Gerstner-wave ocean with depth colour and foam, and a physically based sky with a 48-minute day/night cycle, moon and stars.
- **Physics:** Jolt.
  - Wheeled vehicles with suspension, anti-roll bars, an automatic gearbox and a handbrake.
  - A character controller for walking, sprinting and jumping.
- **Vehicles:** nineteen data-driven models in `data/vehicles.json`, all procedurally modelled, from sedans, sports cars and an SUV to a box truck, police cars and the SWAT van.
  - Curved bodies with panel gaps, trim, lamps and number plates; see-through windows over a full interior (seats, dash, steering wheel, mirrors), and a different wheel for each kind of car.
  - The driver and passengers are visible: hands turn the wheel, and officers ride in police cars. A carjacked driver is the same person who gets out and runs.
  - Brake, tail, reversing and headlamps; traffic signals before turning. Paint has a clear coat that reflects the sky. Burnt-out cars are matt and lose their glass.
  - Crash damage: bodywork bends where it is hit, bonnets fold, paint scrapes to bare metal, lamps and windows break, windscreens craze, mirrors and plates come off, and a hard front hit costs power and pulls the steering. Fresh Coat repairs it.
  - Simpler models take over in the distance (65 m on PC, 32 m on phones).
  - First person sits at the driver's eyes, inside the modelled cabin.
- **Audio:** recordings placed in the world, plus live models for what never stops changing.
  - Gunshots, explosions, crashes, glass, doors, reloads, footsteps, surf, rain, thunder, traffic and the helicopter are recordings (`data/sounds`, credits in `CREDITS.txt`). They pan, dull and arrive late with distance.
  - Engines mix recordings of real ones with a model of each cylinder firing into a ringing exhaust: four, six, V8, sports and diesel all sound different, and the nearest five other cars are heard with Doppler.
  - Echo follows the walls around the listener, from a tight alley to open marsh. Bullets crack past, and loud blasts push the background down.
- **Weather:** regional and dynamic.
  - Showers and thunderstorms form offshore upwind or pop up over land on humid afternoons, drift across the islands and the city with the steering wind, then decay. It can pour on the keys while downtown stays dry.
  - Rain streaks, wet roads with puddles and lamp reflections, cloud shadows, grey rain curtains seen from a distance.
  - Wind that bends palms, rougher sea with whitecaps, lightning bolts and flashes, thunder delayed by distance, and less grip on wet roads.
  - A weather radar on the full map.
- **City layout:** irregular block sizes, merged superblocks and Coral Way, a diagonal boulevard with a planted median that cuts across the grid. Bridges ramp smoothly onto the deck.
- **People:** smooth skinned bodies with faces, hands, hair, hats and layered clothes, generated in code when the game starts. Nobody on the street is an exact copy of anyone else.
  - Animation: walking, jogging and sprinting with planted feet, weapon holds and reloads with the left hand on the gun, crouching, punches, flinches, surrender, and heads that turn to look.
  - Ragdolls: anyone knocked down goes limp, tumbles and settles, then gets up from the position they landed in.
- **Pedestrians:** up to 48 people walk the sidewalks in both directions, look before crossing at corners, flee from gunfire, speeding cars and explosions, and can be knocked down or killed. Dropped cash can be picked up.
- **Traffic:** up to 20 AI cars follow the road graph in the right-hand lane, keep their distance, give way at junctions, go round parked cars, brake for people stepping out, panic and speed off when shot at, and can be carjacked.
- **Weapons:** fists, pistol, SMG, shotgun, assault rifle and grenades, with aiming, reloads, recoil, tracers, muzzle flashes that light the scene, headshots and ragdoll-style knock-downs. Cars take damage, catch fire and explode. Health, body armor, a FLATLINED screen and a hospital respawn.
- **Shops:** walk-in interiors with a clerk and a counter.
- **Robberies:** every gas station has a sales floor, storeroom, office, safe and back door. Go in with a gun, or pick the lock, turn off the alarm and smash the recorder. Cash is carried until you are clear; goods sell at Low Tide Salvage.
  - Gulf Coast Arms: weapons, ammo and body armor.
  - Threadline Clothing: outfits.
  - Mercy General Hospital: treatment.
  - The Rusty Pelican on the keys: food and drink.
  - Sunset Motors: cars delivered to the curb.
  - Garages: Fresh Coat Auto (everything), Apex Motorworks (performance), Afterglow Customs (looks) and Low Tide Salvage (trackers, stolen cars). Drive in, preview parts on the car, drive out.
- **Wanted levels and police:** a 1–5 star system.
  - Crimes need a witness: an officer or patrol car with line of sight, or a bystander nearby. Assaults, gunfire, hitting people with a car, carjacking, ramming police and attacking officers all raise heat, and killing a cop jumps straight to 3 stars.
  - Police units spawn out of sight and route to the player over the road graph with sirens and flashing light bars. They ram getaway cars, and officers get out to chase on foot.
  - At 1 star officers only fire if the player is armed and aiming or shooting; at 2 they also shoot at a getaway car; from 3 they shoot on sight. Accuracy settles in over a few seconds of eye contact and drops at range and against moving targets.
  - Stars blink while the cops have lost sight of the player, and the level clears after 12–28 s unseen. Fresh Coat clears it too, if no officer is watching.
  - ARRESTED at 1–2 stars: officers sprint after a fleeing player and dive to tackle them, or cuff a player who stands still beside them. Released at Police HQ with a fine, minus every weapon but the pistol.
  - In a gunfight officers run to cover behind parked cars and building corners, crouch, pop up over the car or step out from the corner to fire a few shots, duck again, move up to closer cover after a few volleys, and find new cover when flanked. Crouched officers are harder to hit.
  - From 3 stars, roadblocks: two cruisers parked across the road ahead of a fleeing car, officers firing from behind them. From 4 stars a spike strip in front shreds the tyres (a respray fixes them).
  - From 4 stars a police helicopter circles overhead, drops lower when buildings hide the player, lights them up with a searchlight at night, and a marksman fires from the door. Roofs and bridges hide you from it; bullets and grenades can bring it down.
  - At 5 stars, up to two armoured SWAT vans, each with four officers in helmets and vests carrying rifles.
  - A patrol car cruises and beat officers walk the pavements when nobody is wanted. They witness crimes and join the chase.
  - Police cars, officers and the helicopter flash red and blue on the minimap. Stealing a police car is a crime of its own.
- **Places:** a bank with a columned portico, a gas station, a diner, a neon nightclub, a motel, a half-built tower with a crane, a container port with gantry cranes, a beachfront mansion with a pool, and an airstrip in the Glades with a hangar, a control tower and parked planes.
- **Missions:** three contacts (Marlon at the Starlite Diner, Vee at Club Neon, Dutch at the Palm Court Motel) offer jobs on demand: walk into the yellow light on foot with no wanted level.
  - Six job types: a hit on a named target who runs when the shooting starts, a turf war against a whole crew, stealing a car and delivering it (pay drops with damage), a hold-up (keep your gun out until the bag is full, then lose the cops), a courier run through timed checkpoints across the map, and a takedown of a car fleeing at full speed.
  - Jobs rotate through the places so the same location and type don't repeat back to back. Enemy crews fight from cover like the police.
  - Big jobs: after three jobs for a contact, their light turns pink and they offer a three-part job with a large payout (Marlon's Night Shift, Vee's Closing Time, Dutch's The Vault Job).
  - Objective line, timer, minimap blips and MISSION PASSED / FAILED screens; dying or being arrested fails the job.
- **Saved progress:** the game resumes at the same place, in the same car, with an autosave and three slots. Pause menu → New game starts over.
- **Car handling:** a low centre of mass and a roll stabiliser keep cars on their wheels in hard turns, but a heavy hit or a ramp can still roll them all the way over. A car stuck on its side tips back onto its wheels, and the underside is fully modelled.
- **HUD:** minimap, full map, clock, money, weather, speedometer, district names, a pause menu (V-Sync, frame pacing, FPS limit, weather) and a performance overlay with a frame-time graph (F3 / D-pad left).
- **Graphics settings** (pause menu → Graphics settings, saved between launches): anti-aliasing (off, FXAA, MSAA 2×/4×/8×), render scale (0.5–2.0), shadow quality (off to ultra), view distance, field of view, bloom and vignette. Texture filtering isn't offered because surfaces are shaded procedurally rather than from image textures, so there is nothing for it to filter.

## Controls

| Action | Keyboard / mouse | Xbox (XInput) | DualSense | Touch |
|---|---|---|---|---|
| Move / steer | WASD | Left stick | Left stick | Left floating stick |
| Look | Mouse | Right stick | Right stick | Drag on the right side |
| Sprint | Shift | X (hold) | Square | Push stick to the rim / SPRINT |
| Jump | Space | A | Cross | JUMP |
| Enter / exit vehicle | F or E | Y | Triangle | ENTER / EXIT |
| Accelerate | W | RT | R2 | GAS |
| Brake / reverse | S | LT | L2 | BRAKE |
| Handbrake | Space | A or RB | Cross or R1 | HBRAKE |
| Horn | H | L3 | L3 | HORN |
| Look behind while driving | C (hold) | Right stick click (on / off) | R3 (on / off) | REAR (hold) |
| Gun out of the car window (hold) | Right mouse button | LB | L1 | - |
| Fire from the window | Left mouse button | RB | R1 | - |
| Camera (1st/3rd person) | V | View / R3 | Create / R3 | CAM |
| Map | M or Tab | D-pad down | D-pad down | MAP |
| Pause | Esc or P | Start | Options | PAUSE |
| Aim, or guard with bare hands | Right mouse | LT | L2 | AIM (toggle) |
| Fire / punch / pistol blow up close | Left mouse | RT | R2 | FIRE |
| Next weapon | Mouse wheel, 1–6 | LB | L1 | GUN |
| Take cover / leave it | Q | RB | R1 | COVER |
| Radio (in a car) | J | B | Circle | RADIO |
| Car card and Auto Drive (hold) | J, then R or 1 2 3 | B, then D-Pad Up, LT / RT | Circle, then D-Pad Up, L2 / R2 | RADIO, then tap |
| Reload / kick (bare hands) | R | B | Circle | RELOAD |
| Shop at a counter | F or E | Y | Triangle | ENTER |
| Buy / leave (shop menu) | Enter / Esc | A / B | Cross / Circle | Tap an item / Leave |
| Talk: friendly / hostile; at a pump: fill up / repair | G / B | D-pad right / left | D-pad right / left | the two buttons that appear |
| Flip car upright | R (in a car) | D-pad up | D-pad up | — |
| Indicators left / right (in a car) | Z / X | D-pad left / right | D-pad left / right | by the route |
| Fast-forward time | T (hold) | D-pad right (hold, on foot) | D-pad right (hold, on foot) | — |
| FPS counter | F3 | D-pad left (on foot) | D-pad left (on foot) | — |

Alt+Enter or F11 toggles fullscreen. The game starts in borderless fullscreen.

## Building

Dependencies are fetched by CMake: SDL3, Jolt Physics, volk, Vulkan-Headers, VulkanMemoryAllocator, glm, miniaudio, stb and nlohmann/json. To use local copies instead, pass `-DBREAKAWAY_DEPS_DIR=/path` pointing at a folder that holds each dependency under its repo name. Shaders are compiled at build time with `glslangValidator` or `glslc`, which come with the Vulkan SDK.

**Windows (MSVC or MinGW):**
```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build\breakaway.exe
```

**Windows, cross-compiled from Linux:**
```
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake
cmake --build build-win
```

**Windows on ARM (Surface Pro and similar), cross-compiled from Linux:** `pip install ziglang`, then
```
cmake -S . -B build-winarm -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/zig-windows-arm64.cmake -DZIG=/path/to/ziglang/zig
cmake --build build-winarm
```

**Linux:** use the same CMake commands without the toolchain file.

**Android:** needs SDK 35, NDK 29 and CMake 3.22 or newer.
```
cd android
./gradlew assembleRelease          # → app/build/outputs/apk/release/app-release.apk (debug-signed)
adb install -r app/build/outputs/apk/release/app-release.apk
```

### Command-line options (desktop)

| Option | Effect |
|---|---|
| `--time H` | Start at hour H, e.g. `--time 21.5` |
| `--car` | Start in a car |
| `--pos X,Z` | Start at world position X,Z |
| `--yaw D` | Starting heading in degrees |
| `--touch` | Show the touch interface on desktop |
| `--low` | Mobile quality preset |
| `--novsync` | Disable vsync |
| `--validation` | Enable the Vulkan validation layers |
| `--size WxH` | Windowed at W×H |
| `--shot file.png --frames N` | Capture frame N to a PNG, then exit |
| `--weather mode` | `dynamic` (default), `clear`, `rain` or `storm` (rain/storm follow the player) |
| `--weatherseed N` | Fixed weather seed (default: random each launch) |
| `--vehicle id` | Vehicle for `--car` (sedan, sports, muscle, suv, pickup, van, taxi, police) |
| `--wanted N` | Start with N wanted stars |
| `--mission N` | Start a job at once next to its place (0 hit, 1 steal, 2 hold-up, 3 courier, 4 takedown, 5 turf war, 10–12 the big jobs) |
| `--place NAME` | With `--mission`: use the place whose name contains NAME |
| `--run` | Debug: the player jogs in a wide circle (tests tackles) |
| `--god` | Debug: no damage and no arrest |
| `--bot` | Debug: a test bot plays the `--mission` job, then the game exits |
| `--fast` | Debug: run the simulation as fast as possible, without drawing |
| `--save` | Use the saved game even with debug options, which otherwise neither load nor save |
| `--pause` | Debug: open the pause menu after two seconds |
| `--profile` | Print frame-time statistics at exit |

`BK_CAR=w` shows the player's car burnt out, `BK_CAR=h` its hazard lights, and `BK_CARDETAIL=0` the distant car models up close. `--fp` starts in first person.

Debug environment variables print traces to the log: `BK_MISSION_TRACE`, `BK_POLICE_TRACE`, `BK_PED_TRACE` (people hit by cars), `BK_NAV_TRACE` (foot path search times), `BK_ROAD_CHECK` (casts along every lane for obstacles), `BK_SHADE` (night shadows alone), `BK_SEAMS` (ground showing between roads that meet) and `BK_LOT_TRACE` (parked cars that can't reach the road).

## Roadmap

- **M2 – Life:**
  - pedestrians and traffic AI on the road graph;
  - weapons (pistol, SMG, shotgun, rifle, grenades) and melee;
  - explosions and vehicle damage.
- **Weather, still to do:** volumetric storm towers, drops on the camera in first person, splashes from tyres, and rain kept out from under bridges and roofs.
- **M3 – Heat:**
  - done: 1–5 star wanted system, line of sight, pursuit AI, officers on foot with cover and tackles, arrests, roadblocks and spike strips, a police helicopter at 4+ stars, SWAT at 5, patrols;
  - still to do: fire and ambulance dispatch.
- **M4 – Economy:**
  - enterable shops (guns, ammo, health, clothes, cars), Fresh Coat, JSON save games;
  - still to do: safehouses.
- **M5 – Story and polish:**
  - done: contacts and six procedural job types across the map's places, three-part big jobs, saved progress, a graphics settings menu;
  - still to do: a written story arc with cutscenes, boats with buoyancy.

## Layout

```
src/core       logging, file I/O (APK assets on Android), maths helpers, noise
src/render     Vulkan context, renderer, mesh builder, immediate-mode UI
src/platform   unified input: keyboard/mouse, gamepads (rumble), touch overlay
src/world      procedural world generator and the streamed/LOD'd world
src/game       game loop, player, vehicles, physics wrapper, sky model
src/audio      procedural audio synth
shaders/       GLSL (compiled to SPIR-V headers at build time)
data/          data-driven content (vehicles.json)
android/       Gradle project (SDL Java glue + BreakawayActivity)
```

## Motion capture credits
Motion capture: 100STYLE dataset by Ian Mason, Sebastian Starke and Taku Komura (CC BY 4.0, zenodo.org/records/8127870), and the
CMU Graphics Lab Motion Capture Database (mocap.cs.cmu.edu; NSF EIA-0196217). Changed: retargeted, cut and looped. See data/anim/CREDITS.txt.

The clip file is rebuilt with `tools/mocap/convert.py`; `tests/mocap_motion.cpp` measures foot sliding and sudden joint movement.
