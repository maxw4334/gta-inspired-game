# District and waterfront hooks

The normal game and World Builder share the same table. With BK_MAP set, the game reads districts.json from that folder. Otherwise it checks the user map folder, then maps/port_solace/districts.json in the working directory, then the packaged data/map/port_solace/districts.json. Restart after changing that file. Keep the packaged copy identical. Missing rules retain the generator's prior behavior.

The existing district indices remain authoritative. The style field is a descriptive label. prefab_weights is a relative distribution over supported recipes. An excluded ID, zero weight, missing recipe or unsuitable footprint cannot win. When all weights are unavailable the weighted lot stays vacant. Avoid removing the weights entirely if you want exclusions to govern generated buildings. Whole-block parks use the park exclusion. Hand placements and reserved landmarks are independent.

The current recipes are house, duplex (a compact low-rise block), garden_block, resort, promenade, tower, containers, warehouse, parking, terminal and quay. The latter two are warehouse and loading apron layouts. Quay requires nearby water. To add a real pier recipe use chooseFill with a footprint and water clearance predicate. To choose actual prefab IDs from a catalog, pass a predicate that checks the catalog and parcel bounds. Use a stable lot hash as the roll.

The sand_day, sand_evening and sand_night factors apply to existing sand loops from 07–18, 18–23 and 23–07. They do not change the global ped cap or create new paths.

## Optional fields on a POI or placed object

```json
{
  "interior_type": "walkable_hero",
  "roof_features": ["terrace", "vent"],
  "boat_moorings": [
    {"id":"dinner-1","offset":[4,0,9],"yaw":90,
     "arrivals":{"start_minute":1080,"end_minute":1380,"interval_minutes":30}},
    {"id":"guest","offset":[-4,0,9],"yaw":90}
  ]
}
```

Interior values are none (default), parallax and walkable_hero. These describe capabilities, not geometry. A berth ID is unique within its owner. Offset uses local XYZ metres and yaw uses degrees. Apply the owner's scale, rotation and translation as for the mesh. POI offsets use world axes.

Include builder/district.h. visitSites(document, interior, visitor) visits active POIs and objects by ID, position and features. An empty interior filter includes all. For a full document use diningArrivals(document, previous, now, emit). For a live editor layer use placedArrivals(layer, previous, now, emit) instead. The callback receives owner ID, transform, scale, mooring and absolute simulation minute. Use a monotonically increasing clock across midnight. Do not replay elapsed time after loading a save. The start is inclusive and end exclusive. An unscheduled berth is available to visitors. The dock system must check occupancy and approach clearance before spawning a boat.

## Checks

Compile tests/district_rules.cpp with src/builder/document.cpp and src/builder/district_runtime.cpp using C++20 and include paths for src, stb and nlohmann. Run from the repo root with BK_MAP unset. In the game, check Neon Beach near (1303, -1593), Harbor District and Palmetto Heights. Compare the same camera before and after sunset. Verify edited lots, parking, colliders and mission access on the owner's shipped map.
