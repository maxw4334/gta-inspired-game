# World Builder v1

Run from the Breakaway root on desktop. Copy maps/port_solace to maps/my_city and set BK_MAP=maps/my_city for an isolated edit. Keep data/prefabs beside maps. An absent default map exports once. An explicit missing path or incompatible layout falls back to generation. Never ship a copy step that overwrites working maps.

The city is a procedural base plus a surveyed layer. Use seed 1337. IDs are stable within that generator revision. Treat node and edge order, survey objects, existing POI positions and building lots as read-only. Node control is none/lights/yield/all-way (0 through 3). Tier 1 to 4 means highway, arterial, collector, local. The two absolute cubic controls initially describe a straight segment. Geometry rebaking, terrain painting and lot rezoning are future work. R16 is an export of flattened elevation. Splat RGB is inferred from water level and district. Alpha drives district lookup. Preserve all four channels.

The desktop adapter applies traffic controls, tiers, district indices and POI names. Name-based gameplay can depend on exact spellings. Fence sites are normally chosen by Game::initBuyers after physics startup. Append a POI of kind fence with the exact name (for example Fence - Watch Repair) to supply its counter position before that step. Leave 11 metres clear along +X. Other mission and robbery metadata is for the inspector.

## Editor

See src/builder/document.h for record fields. Load catalog(directory) before load(mapDirectory,catalog). Retain both for the life of History. Use a temporary transform during dragging and commit only on release. Reject exceptions at the editor boundary. Do not save previews. A .writing or .previous sibling after a crash should be inspected and recovered before saving again.

Use builder::live(catalog,publish) in builder/live.h for full CPU staging. Publish receives replacement WorldData including mesh buffers, collision boxes, filtered parking and node adjacency. Return false to discard. The host must stage and swap Jolt bodies, GPU buffers, traffic and path caches at a simulation boundary. Never keep references into replaced vectors. Do not invoke this expensive path every frame.

## Custom assets

Add an array of prefab records to a JSON file in data/prefabs. Use one recipe or a sibling .bmesh file. The latter is JSON with vertices in metres and faces [i,j,k,RGB24] using zero-based indices and integer colors. The winding gives the face normal. Set collision to box or none. See street.json and bollard.bmesh. New object records use baked=false, XYZ metres, Euler degrees and positive XYZ scale. Place on clear land. Parking is removed conservatively, streets are not rerouted.

## Verification

Build export.cpp or tests/builder.cpp as separate C++20 console mains with the game's generator, common, mesh, aircraft, weaponShape and builder modules and dependency include paths. Run tests with assertions enabled. The exporter accepts a new output directory and refuses replacement. The integration test uses builder-test-output and refuses an existing directory.

## The editor, as built

`breakaway_editor` (src/editor) is a program beside the game. It keeps what is placed by hand in data/map/port_solace.json and the player's own changes in maps/port_solace/edits.json in the user folder (src/builder/layer.h), and swaps the whole layer in the running world, so none of the above is needed for placing things. The map folder and `live()` are for roads and terrain, the next step.

Tests: `breakaway_editor --shot out.png --frames 60 --script "look 1152 -1700 60; hold house.a; click .5 .5; save"`. The orders are in `Editor::order`.
