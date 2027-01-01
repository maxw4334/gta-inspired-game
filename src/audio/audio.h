#pragma once
// Sound: recordings (data/sounds) played as voices placed in the world, plus engines, tyres, wind and sirens that are
// modelled live because they never stop changing. The game hands over an AudioScene once a frame and calls play() for events.
#include "core/common.h"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum class Sfx : uint8_t {
    Pistol, Smg, Shotgun, Rifle, Click, ReloadMag, ReloadPistol, ReloadShell, Rack, Whiz, Explosion, ThunderNear, ThunderMid, ThunderFar,
    Wave, DoorOpen, DoorClose, CarStart, Handbrake, Crash, Smash, TyrePop, Bump, Glass, HitMetal, HitStone, Punch, Fall, Step, StepSoft, Cash, Chime, Honk, HonkLong,
    COUNT
};

// One for each sort of vehicle; vehicles.json picks by these names. The order is that of tools/engine_synth.cpp.
enum class EngineKind : uint8_t { Four, Cab, Six, V8, Cruiser, Truck, Sports, Van, Diesel, COUNT };
constexpr const char* ENGINE_NAMES[(int)EngineKind::COUNT] = {"four", "cab", "six", "v8", "cruiser", "truck", "sports", "van", "diesel"};
struct EngineVoice { float idle, redline, starter, horn; }; // rpm it really turns at; pitch of its starter motor and horn
extern const EngineVoice ENGINE_VOICES[(int)EngineKind::COUNT];

enum Surface : uint8_t { SURF_ASPHALT, SURF_CONCRETE, SURF_GRAVEL, SURF_SAND, SURF_WET, SURFACES };
constexpr const char* SURFACE_NAMES[SURFACES] = {"asphalt", "concrete", "gravel", "sand", "wet_asphalt"};
enum Barrier : uint8_t { WALL_NONE, WALL_GLASS, WALL_CAR, WALL_WOOD, WALL_DRYWALL, WALL_CONCRETE, WALL_BRICK, WALLS };
constexpr const char* WALL_NAMES[WALLS] = {"", "glass", "car_shell", "wood", "drywall", "concrete", "brick"};
struct AudioMaterials { vec2 through[WALLS]; struct Road { float roll = 1, hiss = 0.25f, grit = 0.02f, squeal = 1; } road[SURFACES]; float fade = 0.15f; static const AudioMaterials& get(); }; // data/audio_materials.json. through: what a wall lets by, all of it and of the highs
struct CarSound {              // one running car near the listener
    uint64_t key = 0;          // which car (0 = none); a slot fades out before it takes on another
    vec3 pos{0}, vel{0};
    float rpm = 0, load = 0, speed = 0, slip = 0; // slip 0..1: tyres dragged sideways or spinning
    float brake = 0;           // 0..1: how hard the brakes work against rolling wheels
    float wet = 0, scrape = 0;     // scrape 0..1: bodywork dragged along something
    float motor = -1;          // electric drive: how hard it works, 0..1; below 0: has none
    EngineKind kind = EngineKind::Four;
    Surface surface = SURF_ASPHALT; Barrier wall = WALL_NONE; // what it rolls on; what stands between it and the ear
    bool offRoad = false, engineOn = true;
};
struct SirenSound { uint64_t key = 0; vec3 pos{0}, vel{0}; bool yelp = false; Barrier wall = WALL_NONE; };

enum Zone { ZONE_OPEN, ZONE_TUNNEL, ZONE_OVERPASS, ZONE_BAR, ZONE_MART, ZONE_BANK, ZONE_HANGAR, ZONES };
constexpr const char* ZONE_NAMES[ZONES] = {"open_exterior", "tunnel", "overpass", "bar", "tiled_gas_mart", "bank_lobby", "hangar"};
constexpr int AUDIO_CARS = 6, AUDIO_SIRENS = 3;
struct AudioScene {
    vec3 ear{0}, right{1, 0, 0}, vel{0};
    CarSound cars[AUDIO_CARS];     // [0] is the player's own
    SirenSound sirens[AUDIO_SIRENS];
    float sirenDuck = 1;       // sirens step back while somebody talks on the police radio
    vec3 heliPos{0}; bool heli = false; Barrier heliWall = WALL_NONE;
    vec3 planePos{0}, planeVel{0}; float plane = 0; int planeKey = 0; bool planeJet = false; // the nearest plane; 0..1 how hard its engine works
    float rain = 0, wind = 0, city = 0, swamp = 0;
    float airSpeed = 0;            // rush of air past a driving listener, m/s
    float muffle = 0;              // 0..1 sat inside a car or a building
    float enclosure = 0;           // 0 open country .. 1 walls all around (drives the echo)
    float roomSize = 40;           // metres to those walls
    vec3 forward{0, 0, 1}; float overhead = 0, tunnel = 0; bool indoors = false; // overhead 0..1: how much of the sky is shut off
    vec3 radioPos{0}, radioVel{0}; float radioOut = 0; // 1: the music comes out of a car standing there, not from around the listener
    int zone = 0;                  // of data/acoustics.json, see ZONES
    bool horn = false; float hornPitch = 1;
};

class AudioMixer; class Spatial;

class Audio {
public:
    Audio();
    ~Audio();
    bool init();
    void shutdown();
    void pause(bool p);
    const char* updateRadio(bool driving, bool toggle, bool left = false); // left: a car one has got out of still plays it
    const char* radioStatus() const;
    bool radioTitle(std::string& title) const; // false: it is off; the song that plays, or nothing when there is none
    void setScene(const AudioScene& s);
    // Something happens at a place. vol 1 = as loud as it naturally is; it fades, dulls and arrives later with distance.
    void play(Sfx s, vec3 pos, float vol = 1.f, float pitch = 1.f);
    void playUI(Sfx s, float vol = 1.f, float pitch = 1.f, float pan = 0.f);
    // A message over the police radio: names of recordings under data/sounds without .ogg, spoken one after the other through one set.
    float dispatch(const std::vector<std::string>& words, float vol = 1.f); // how long it takes in seconds. One missing: nothing is said, only the set clicks, and it is 0
    bool spatialOn() const; const char* hrtfStatus() const; // what the device really does now
    void setHrtf(int mode);        // 0 off, 1 as the device says, 2 on whatever it says
    void testSpeakers(); const char* testing() const; // left, right, front, behind, above; which one sounds just now
    std::function<Barrier(vec3)> wallTo; // asked when something happens somewhere: what stands between it and the ear
    static int soundTest(const char* outDir); // renders set scenes to WAV files without a sound device
private:
    std::unique_ptr<AudioMixer> mixer; std::unique_ptr<Spatial> spatial; // spatial goes first: it plays from the mixer
    int lastRadioStatus = -1;
    void* device = nullptr;
};
