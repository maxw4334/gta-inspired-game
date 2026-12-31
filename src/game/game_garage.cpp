// Fresh Coat Auto. Registration saves a personal vehicle. Modifications alone do not transfer ownership.
#include "game/game.h"
#include "game/car_damage.h"
#include "game/garage_catalog.h"
#include "render/ui.h"
#include <algorithm>

int carPrice(const std::string& id); // game_shops.cpp

namespace {
enum Page { ROOT, ENGINE, TURBO, BRAKES, TYRES, SPRINGS, PROFILE, PAINT, FINISH, STRIPES, STRIPE_COLOUR, WHEELS, RIMS, TINT, SPOILERS, UNDERGLOW, INTERIOR, SEATS, HIDE, SEAT_COLOUR, INSERTS, STITCHING, TRIMS, PAGES };
bool isMenu(int p) { return p == ROOT || p == INTERIOR; } // leads on to other pages
bool inCabin(int p) { return p >= INTERIOR; }
const char* PAGE_ID[PAGES] = {"ROOT", "ENGINE", "TURBO", "BRAKES", "TYRES", "SPRINGS", "PROFILE", "PAINT", "FINISH", "STRIPES", "STRIPE_COLOUR", "WHEELS", "RIMS", "TINT", "SPOILERS", "UNDERGLOW", "INTERIOR", "SEATS", "HIDE", "SEAT_COLOUR", "INSERTS", "STITCHING", "TRIMS"}; // as in data/garages.json
enum { DO_REPAIR = 100, DO_SELL, DO_LEAVE, DO_STRIP, DO_HOT, DO_REGISTER, DO_GOODS };
struct Part { const char* name; const char* note; int price; };
struct Shade { const char* name; uint32_t col; };
const char* TITLE[PAGES] = {"", "Engine", "Turbo", "Brakes", "Tires", "Suspension", "Tire profile", "Paint", "Finish", "Stripes", "Stripe colour", "Wheels", "Rim colour", "Window tint", "Spoiler", "Underglow", "Interior", "Seats", "Upholstery", "Seat colour", "Insert colour", "Stitching", "Trim"};
const Part ENGINES[] = {{"Stock engine", "as it left the factory", 0}, {"Street tune", "+10% power", 1200}, {"Sport cams and heads", "+20% power", 2800}, {"Race build", "+32% power", 5500}};
const Part TURBOS[] = {{"No turbo", "", 0}, {"Single turbo", "+8% power", 2200}, {"Twin turbo", "+16% power", 4200}};
const Part BRAKE[] = {{"Stock brakes", "", 0}, {"Sport pads", "brakes 6% harder", 500}, {"Vented discs", "brakes 12% harder", 1300}, {"Race calipers", "brakes 18% harder", 2600}};
const Part TYRE[] = {{"Road tires", "good at everything", 0}, {"Sport tires", "+6% grip", 700}, {"Slicks", "+12% grip, poor in the rain and off the road", 1500}, {"All-terrain", "-5% grip, happy on sand and grass", 800}};
const Part SPRING[] = {{"Stock springs", "", 0}, {"Sport springs", "lower and firmer", 650}, {"Race coilovers", "lowest and stiffest", 1700}};
const Part PROFILE_[] = {{"Factory profile", "", 0}, {"Low profile", "bigger rims, answers sooner, firmer ride", 900}, {"Ultra low profile", "biggest rims, every bump comes through", 1700}, {"Tall sidewalls", "softer ride, better off the road", 600}};
static_assert(std::size(PROFILE_) == CarMods::PROFILES);
const Part FINISHES[] = {{"Metallic", "", 0}, {"Gloss", "", 120}, {"Matte", "", 400}, {"Pearl", "changes with the light", 650}};
const Part STRIPE[] = {{"None", "", 0}, {"Contrast roof", "", 180}, {"Twin stripes", "", 220}, {"Lower half", "", 200}, {"Side stripe", "", 160}, {"Roof and lower half", "", 320}};
const Shade STRIPE_COLOURS[] = {{"White", 0xeaeaea}, {"Black", 0x1d1d1d}, {"Silver", 0xaeb0b2}, {"Champagne", 0xdccfae}, {"Deep red", 0xaf2a2a}, {"Navy", 0x2a407c}, {"Copper", 0xc3802a}, {"Graphite", 0x343437}};
const Part WHEEL[] = {{"Split five", "", 350}, {"Ten spoke", "", 500}, {"Big five", "", 450}, {"Six spoke truck", "", 450}, {"Steelies", "", 150}};
const Part RIM[] = {{"As made", "", 0}, {"Black", "", 150}, {"White", "", 150}, {"Gold", "", 260}, {"Bronze", "", 220}, {"Red", "", 200}, {"Blue", "", 200}, {"Gunmetal", "", 180}};
const uint32_t RIM_SHOWN[] = {0xb4b8bd, 0x202020, 0xd8d8d8, 0xb48c4c, 0x7a583f, 0xb02624, 0x2c52b0, 0x4d4f54};
const Part TINTS[] = {{"Clear", "", 0}, {"Light smoke", "", 100}, {"Dark smoke", "", 180}, {"Limo", "", 280}};
const Part SPOILER[] = {{"As made", "", 0}, {"None", "taken off, holes filled", 90}, {"Lip", "a small edge on the tail", 350}, {"Ducktail", "swept up at the back", 600}, {"Street wing", "low, in the car's colour", 950}, {"Race wing", "tall, black, end plates", 1800}};
const Part GLOW_[] = {{"None", "", 0}, {"Ice white", "", 500}, {"Red", "", 500}, {"Blue", "", 500}, {"Green", "", 500}, {"Violet", "", 600}, {"Hot pink", "", 600}, {"Amber", "", 500}};
const uint32_t GLOW_SHOWN[] = {0x202226, 0xe4e8ff, 0xff2a24, 0x2a6cff, 0x2aff60, 0xa040ff, 0xff3aa0, 0xff9a20};
static_assert(std::size(SPOILER) == CarMods::SPOILERS && std::size(GLOW_) == CarMods::GLOWS);
const Shade PAINTS[] = {{"Signal red", 0xc4181c}, {"Candy apple", 0x7d0f16}, {"Sunset orange", 0xe8641a}, {"Tangerine dream", 0xf09a2c}, {"Canary", 0xf4c820}, {"Lime rind", 0x9ccb2a}, {"Racing green", 0x12402a}, {"Mangrove", 0x2f6b4a},
                        {"Sea glass", 0x7ccbb4}, {"Lagoon", 0x1696a4}, {"Gulf blue", 0x6fb2dc}, {"Cobalt", 0x1c49b8}, {"Midnight", 0x141f42}, {"Violet hour", 0x5a2f96}, {"Orchid", 0xb04aa8}, {"Flamingo", 0xf07fa4},
                        {"Bone", 0xe8e0cc}, {"Pure white", 0xf4f4f2}, {"Silver", 0xb8bcc0}, {"Storm grey", 0x6a7078}, {"Gunmetal", 0x3a3e44}, {"Jet black", 0x101012}, {"Bronze", 0x7a5632}, {"Champagne gold", 0xc8ac74}};
const Part SEAT[] = {{"Standard seats", "", 0}, {"Bucket seats", "one-piece shells with belt slots", 1400}};
const Part HIDES[] = {{"As made", "", 0}, {"Woven cloth", "", 300}, {"Leather", "", 700}, {"Suede", "", 950}, {"Quilted leather", "diamond stitched middles", 1300}, {"Perforated leather", "", 1000}};
// colours as in mesh.vert, which paints them on
const Shade SEAT_COLOURS[] = {{"As made", 0x6c6c6c}, {"Black", 0x131314}, {"Charcoal", 0x333437}, {"Stone", 0x787875}, {"Ivory", 0xdbd4c2}, {"Tan", 0xb38c61}, {"Cognac", 0x8f4f26}, {"Chocolate", 0x452b1c}, {"Oxblood", 0x541217}, {"Red", 0xad1a17}, {"Navy", 0x1c294f}, {"Forest", 0x1a3d2b}, {"Burnt orange", 0xe06b1f}};
const Shade THREADS[] = {{"As made", 0x6c6c6c}, {"Black", 0x141414}, {"White", 0xebebeb}, {"Grey", 0x8c8c8c}, {"Red", 0xd11f1a}, {"Orange", 0xf28019}, {"Yellow", 0xf5d126}, {"Blue", 0x296beb}, {"Green", 0x40c752}};
const Part TRIM_[] = {{"As made", "", 0}, {"Carbon fibre", "", 900}, {"Walnut", "", 650}, {"Pale ash", "", 600}, {"Brushed aluminium", "", 500}, {"Piano black", "", 450}, {"Red carbon", "", 1100}};
static_assert(std::size(SEAT) == CarInterior::SEATS && std::size(HIDES) == CarInterior::HIDES && std::size(SEAT_COLOURS) == CarInterior::COLOURS && std::size(THREADS) == CarInterior::STITCHES && std::size(TRIM_) == CarInterior::TRIMS);
constexpr int ROWS = 9; constexpr float ROW_H = 80.f; // a name with a line under it, and air before the next
int firstRow(int n, int sel) { return std::clamp(sel - ROWS / 2, 0, std::max(0, n - ROWS)); }
int count(int page) {
    switch (page) {
    case ENGINE: return (int)std::size(ENGINES); case TURBO: return (int)std::size(TURBOS); case BRAKES: return (int)std::size(BRAKE); case TYRES: return (int)std::size(TYRE);
    case SPRINGS: return (int)std::size(SPRING); case PROFILE: return (int)std::size(PROFILE_); case PAINT: return (int)std::size(PAINTS); case FINISH: return (int)std::size(FINISHES); case STRIPES: return (int)std::size(STRIPE);
    case STRIPE_COLOUR: return (int)std::size(STRIPE_COLOURS); case WHEELS: return (int)std::size(WHEEL); case RIMS: return (int)std::size(RIM); case TINT: return (int)std::size(TINTS); case SPOILERS: return (int)std::size(SPOILER); case UNDERGLOW: return (int)std::size(GLOW_);
    case SEATS: return (int)std::size(SEAT); case HIDE: return (int)std::size(HIDES); case SEAT_COLOUR: case INSERTS: return (int)std::size(SEAT_COLOURS); case STITCHING: return (int)std::size(THREADS); case TRIMS: return (int)std::size(TRIM_);
    } return 0;
}
Part part(int page, int i) {
    switch (page) {
    case ENGINE: return ENGINES[i]; case TURBO: return TURBOS[i]; case BRAKES: return BRAKE[i]; case TYRES: return TYRE[i]; case SPRINGS: return SPRING[i]; case PROFILE: return PROFILE_[i];
    case PAINT: return {PAINTS[i].name, "", 150}; case FINISH: return FINISHES[i]; case STRIPES: return STRIPE[i]; case STRIPE_COLOUR: return {STRIPE_COLOURS[i].name, "", 80};
    case WHEELS: return WHEEL[i]; case RIMS: return RIM[i]; case TINT: return TINTS[i]; case SPOILERS: return SPOILER[i]; case UNDERGLOW: return GLOW_[i];
    case SEATS: return SEAT[i]; case HIDE: return HIDES[i]; case SEAT_COLOUR: return {SEAT_COLOURS[i].name, "", i ? 250 : 0}; case INSERTS: return {SEAT_COLOURS[i].name, "", i ? 180 : 0};
    case STITCHING: return {THREADS[i].name, "", i ? 90 : 0}; case TRIMS: return TRIM_[i];
    } return {"", "", 0};
}
const char* partName(int page, int i, bool ev) { static const char* const MOTOR[] = {"Stock motor", "Street map", "Sport inverter", "Race battery pack"}; return ev && page == ENGINE ? MOTOR[i] : part(page, i).name; }
// What is on the car now, on each page; -1: nothing on the list (the maker's paint).
int fitted(int page, const CarLook& c) {
    switch (page) {
    case ENGINE: return c.mods.engine; case TURBO: return c.mods.turbo; case BRAKES: return c.mods.brakes; case TYRES: return c.mods.tyres; case SPRINGS: return c.mods.springs; case PROFILE: return c.mods.profile;
    case PAINT: for (int i = 0; i < (int)std::size(PAINTS); i++) if (glm::length(rgb(PAINTS[i].col) - c.paint) < 0.012f) return i; return -1;
    case FINISH: return (c.livery >> 9) & 3; case STRIPES: return c.livery & 7; case STRIPE_COLOUR: return (c.livery >> 6) & 7;
    case WHEELS: return c.wheel; case RIMS: return c.mods.rim; case TINT: return c.mods.tint; case SPOILERS: return c.mods.spoiler; case UNDERGLOW: return c.mods.glow;
    case SEATS: return c.cabin.seats; case HIDE: return c.cabin.hide; case SEAT_COLOUR: return c.cabin.colour; case INSERTS: return c.cabin.insert; case STITCHING: return c.cabin.stitch; case TRIMS: return c.cabin.trim;
    } return -1;
}
void put(int page, int i, CarLook& c) {
    switch (page) {
    case ENGINE: c.mods.engine = (uint8_t)i; break; case TURBO: c.mods.turbo = (uint8_t)i; break; case BRAKES: c.mods.brakes = (uint8_t)i; break;
    case TYRES: c.mods.tyres = (uint8_t)i; break; case SPRINGS: c.mods.springs = (uint8_t)i; break; case PROFILE: c.mods.profile = (uint8_t)i; break;
    case PAINT: c.paint = rgb(PAINTS[i].col); break;
    case FINISH: c.livery = (c.livery & ~(3u << 9)) | (uint32_t)i << 9; break;
    case STRIPES: c.livery = (c.livery & ~7u) | (uint32_t)i; break;
    case STRIPE_COLOUR: c.livery = (c.livery & ~(7u << 6)) | (uint32_t)i << 6; break;
    case WHEELS: c.wheel = (int8_t)i; break; case RIMS: c.mods.rim = (uint8_t)i; break; case TINT: c.mods.tint = (uint8_t)i; break; case SPOILERS: c.mods.spoiler = (uint8_t)i; break; case UNDERGLOW: c.mods.glow = (uint8_t)i; break;
    case SEATS: c.cabin.seats = (uint8_t)i; break; case HIDE: c.cabin.hide = (uint8_t)i; break; case SEAT_COLOUR: c.cabin.colour = (uint8_t)i; break;
    case INSERTS: c.cabin.insert = (uint8_t)i; break; case STITCHING: c.cabin.stitch = (uint8_t)i; break; case TRIMS: c.cabin.trim = (uint8_t)i; break;
    }
}
} // namespace
CarLook lookOf(const Vehicle& v) { return {v.paint, v.livery, (int8_t)(v.wheelChoice >= 0 ? v.wheelChoice : v.def.wheelStyle), v.mods, v.cabin}; }
namespace {
// Only what can be seen; the rest is fitted when it is paid for.
void show(Vehicle& v, const CarLook& c) { v.paint = c.paint; v.livery = c.livery; v.wheelChoice = c.wheel; v.mods.rim = c.mods.rim; v.mods.tint = c.mods.tint; v.mods.spoiler = c.mods.spoiler; v.mods.glow = c.mods.glow; v.wallShown = c.mods.profile == v.mods.profile ? -1 : (int8_t)c.mods.profile; v.cabin = c.cabin; }
// Out of ten.
void figures(const VehicleDef& d, float out[5]) {
    out[0] = d.topSpeed / 9.6f;
    out[1] = Vehicle::peakPower(d) / d.mass / 41.f;
    out[2] = d.grip * 5.5f * std::pow(1500.f / d.mass, 0.12f) + d.drop * 8.f;
    out[3] = d.grip * d.brakes * 3.1f;
    out[4] = (d.style == "suv" || d.style == "pickup" || d.body == "dune" ? 6.6f : 4.4f) * d.dirtGrip - d.drop * 12.f;
    for (int i = 0; i < 5; i++) out[i] = clampf(out[i], 0.3f, 10.f);
}
} // namespace

Game::MyCar* Game::myCar(uint32_t id) { for (auto& c : myCars) if (id && c.id == id) return &c; return nullptr; }
Vehicle* Game::liveCar(uint32_t id) { if (id) for (auto& e : vehicles) if (e.v->kept == id) return e.v.get(); return nullptr; }

// The record of one of the player's cars, brought up to date from the car itself.
void Game::noteCar(Vehicle& v) {
    MyCar* c = myCar(v.kept);
    if (!c) { myCars.push_back({}); c = &myCars.back(); c->id = v.kept = ++lastCarId; }
    c->fuel = v.fuel; c->model = v.stock().id; c->look = lookOf(v); c->pos = v.position() - vec3(0, v.def.clearance + v.bodyBottomOffset(), 0); c->yaw = std::atan2(v.forward().x, v.forward().z); c->wrecked = v.wrecked;
}

Vehicle* Game::bringCar(MyCar& c, vec3 pos, float yaw) {
    if (Vehicle* old = liveCar(c.id)) { if (old == current || old->wrecked) old->kept = 0; else { old->kept = 0; eraseVehicle(old); } }
    const VehicleDef* d = vehicleLib.get(c.model);
    if (!d) return nullptr;
    Vehicle* v = spawnVehicle(*d, pos + vec3(0, 0.05f, 0), yaw, c.look.paint, -1);
    v->kept = c.id; v->fuel = c.fuel; v->fit(c.look.mods); show(*v, c.look);
    c.pos = pos; c.yaw = yaw; c.wrecked = false;
    return v;
}

// Whatever stands in the bay goes back to where it came from.
void Game::clearBay(const Landmark& l) {
    for (size_t k = 0; k < vehicles.size();) {
        Vehicle* v = vehicles[k].v.get();
        if (v != current && glm::length(v->position() - l.spots[0]) < 4.5f) { const size_t was = vehicles.size(); eraseVehicle(v); if (vehicles.size() != was) continue; }
        k++;
    }
}

// The desk, on foot: one of the player's cars into the bay.
void Game::fetchCar(int i) {
    if (i < 0 || i >= (int)myCars.size() || shopOpen < 0) return;
    const Landmark& l = world.data.landmarks[shopOpen];
    if (l.spots.empty()) return;
    clearBay(l);
    if (bringCar(myCars[i], l.spots[0], 0.f)) { showToast("Your " + vehicleLib.get(myCars[i].model)->name + " is in the bay", 2.5f); shopOpen = -1; }
}

int Game::partPrice(int page, int i) const {
    const auto& shop = garage_catalog::get(world.data.landmarks[garage.lm].garage);
    const int base = part(page, i).price;
    if (page == PAINT || inCabin(page)) return shop.price(base); // a respray is a respray, and a hide a hide
    const float k = clampf(std::sqrt((float)carPrice(garage.car->stock().id) / 11000.f), 0.6f, 2.2f);
    return shop.price((int)std::lround(base * k / 10.f) * 10);
}

theft::vehicleCardData theft::Security::card(uint32_t id, int price, float condition, bool kept, bool eligible, const std::string& model) const {
    vehicleCardData out;
    auto device = tracker(id);
    out.access = kept ? "Personal" : locked(id) ? "Ignition locked" : eligible ? "Stolen" : "Restricted";
    out.security = price >= 14000 ? "Keyless" : "Keyed";
    out.tracker = device == Tracker::Advanced ? "Advanced" : device == Tracker::Standard ? "Standard" : "None";
    if (!eligible || kept || locked(id) || price <= 0) return out;
    out.registrationCost = std::max(250, price / 10);
    if (device == Tracker::None) {
        out.buyer = model == "sports" || model == "super" ? 1 : 3;
        out.sellValue = garage_catalog::get(out.buyer).hotPrice(price, condition);
    }
    return out;
}

void Game::garageRows() {
    auto& g = garage; g.rows.clear();
    Vehicle& v = *g.car; const auto& shop = garage_catalog::get(world.data.landmarks[g.lm].garage);
    if (g.page == ROOT) {
        if (shop.stripsTrackers && traffic.security.tracked(v.bodyId().GetIndexAndSequenceNumber())) g.rows.push_back({"Pull the tracker", "the police stop hearing from this car", shop.trackerPrice, DO_STRIP});
        const auto id = v.bodyId().GetIndexAndSequenceNumber();
        bool eligible = false;
        for (auto& e : vehicles) if (e.v.get() == &v) eligible = !e.police && !e.mission && !v.wrecked && v.stock().colors.size() != 1;
        auto card = traffic.security.card(id, carPrice(v.stock().id), v.condition(), v.kept, eligible, v.stock().id);
        if (shop.stripsTrackers && traffic.security.goods.value() > 0)
            g.rows.push_back({"Sell stolen goods", "all merchandise, keep the car", traffic.security.goods.quote(), DO_GOODS});
        if (card.interested(world.data.landmarks[g.lm].garage))
            g.rows.push_back({"Sell it, no questions", "cash for a car without papers", card.sellValue, DO_HOT});
        if (card.registrationCost && !shop.stripsTrackers)
            g.rows.push_back({"Register car", "clear tracker and save as personal", card.registrationCost, DO_REGISTER});
        const bool hurt = v.health < Vehicle::HEALTH - 25.f || v.damaged() || v.flatTyres;
        if (hurt) g.rows.push_back({"Repair", "it has to be put right before anything else", shop.price(60 + (int)(clampf(1.f - v.health / Vehicle::HEALTH, 0.f, 1.f) * 90.f) * 10), DO_REPAIR});
        else if (!traffic.security.tracked(id) && !traffic.security.locked(id)) {
            for (int p : {PAINT, FINISH, STRIPES, STRIPE_COLOUR, WHEELS, RIMS, SPOILERS, UNDERGLOW, TINT, INTERIOR, ENGINE, TURBO, BRAKES, TYRES, PROFILE, SPRINGS}) { // a respray is what people in a hurry come for
                if (!shop.allows(PAGE_ID[p]) || (p == TURBO && v.def.ev) || (p == SPOILERS && v.def.spoilerHalf <= 0)) continue;
                if (p == INTERIOR) { g.rows.push_back({TITLE[p], "seats, upholstery, stitching, trim", 0, p}); continue; }
                if (p == STRIPE_COLOUR && !(v.livery & 7u)) continue;
                const int on = fitted(p, g.now);
                g.rows.push_back({p == ENGINE && v.def.ev ? "Motor" : TITLE[p], on < 0 ? "original" : partName(p, on, v.def.ev), 0, p});
            }
            if (v.kept) g.rows.push_back({"Sell this car", "", sellPrice(v), DO_SELL});
        }
        g.rows.push_back({"Drive out", "", 0, DO_LEAVE});
    } else if (g.page == INTERIOR) {
        for (int p = SEATS; p < PAGES; p++) if (shop.allows(PAGE_ID[p])) g.rows.push_back({TITLE[p], part(p, fitted(p, g.now)).name, 0, p});
    } else {
        const int on = fitted(g.page, g.now);
        for (int i = 0; i < count(g.page); i++) g.rows.push_back({partName(g.page, i, v.def.ev), i == on ? "on the car" : part(g.page, i).note, i == on ? 0 : partPrice(g.page, i), i});
    }
    g.sel = std::clamp(g.sel, 0, (int)g.rows.size() - 1);
}

int Game::sellPrice(const Vehicle& v) const {
    int parts = 0;
    for (int p : {ENGINE, TURBO, BRAKES, TYRES, PROFILE, SPRINGS, SPOILERS, UNDERGLOW}) parts += part(p, fitted(p, garage.now)).price;
    for (int p = SEATS; p < PAGES; p++) parts += part(p, fitted(p, garage.now)).price;
    bool papers = false; for (auto& c : myCars) papers |= c.id == v.kept && c.bought;
    return (int)((carPrice(v.stock().id) * (papers ? 0.5f : 0.08f) + parts * 0.4f) / 10.f) * 10; // nobody pays much for a stolen one
}

void Game::openGarage(int lm) {
    auto& g = garage; const Landmark& l = world.data.landmarks[lm];
    g = {}; g.open = true; g.lm = lm; g.car = current;
    clearBay(l);
    // it is driven in from where it is, stopping over the turntable, which then brings the nose round to the street
    const vec3 p = current->position(), f = current->forward(), v = current->velocity(); 
    g.back = glm::dot(vec2(f.x, f.z), vec2(v.x, v.z)) < -0.3f || (glm::length(v) < 0.3f && f.z > 0) ? -1.f : 1.f;
    g.from = vec2(p.x, p.z); g.dir = glm::normalize(vec2(f.x, f.z)) * g.back; g.way = std::max(glm::length(vec2(l.spots[0].x, l.spots[0].z) - g.from), 0.05f);
    const float v0 = clampf(glm::length(vec2(v.x, v.z)), 1.2f, 16.f);
    g.takes = clampf(2.f * g.way / v0, 0.2f + 0.10f * g.way, 0.4f + 0.28f * g.way); g.rush = clampf(v0 * g.takes / g.way, 0.f, 2.9f);
    g.eye = vec3(dvec3(cam.pos) - dvec3(vec3(l.spots[0].x, p.y, l.spots[0].z))); g.at = vec3(p.x - l.spots[0].x, 0.2f, p.z - l.spots[0].z); g.high = p.y;
    camYaw = 0; camPitch = -0.1f; lookIdle = 9.f; firstPerson = false;
    g.now = g.look = lookOf(*current);
    garageRows();
    LOGI("garage: %s in, bay %.1f %.1f", current->def.id.c_str(), l.spots[0].x, l.spots[0].z);
    if (audioOk) audio.play(Sfx::Handbrake, current->position());
}

void Game::closeGarage() {
    if (!garage.open) return;
    if (garage.car == current && current) { show(*current, garage.now); if (current->kept) noteCar(*current); }
    rollOut = {}; if (garage.car == current && current && garage.phase > 0) { rollOut.car = current; rollOut.lm = garage.lm; }
    garage = {}; garageCooldown = 1e9f;
    saveProgress();
    if (getenv("BK_GARAGE")) LOGI("garage: closed");
}

// Choose the row that is lit.
void Game::garagePick() {
    auto& g = garage; Vehicle& v = *g.car;
    if (g.rows.empty()) return;
    const GarageRow row = g.rows[g.sel];
    auto pay = [&](int price) {
        if (money < price) { showToast("Not enough cash", 1.5f); input->rumble(0.2f, 0.1f, 120); return false; }
        money -= price; if (audioOk && price > 0) audio.playUI(Sfx::Cash); return true;
    };
    if (g.page == INTERIOR) { g.sub = g.sel; g.page = row.act; g.sel = fitted(g.page, g.now); garageRows(); return; }
    if (g.page == ROOT) {
        if (row.act == DO_LEAVE) { closeGarage(); return; }
        if (row.act == DO_REPAIR) {
            if (!pay(row.price)) return;
            v.repair(); v.livery &= ~(7u << 3); g.now = g.look = lookOf(v); g.sel = 0;
            showToast("Good as new", 1.5f); garageRows(); return;
        }
        if (row.act == DO_STRIP) {
            if (money < row.price) { pay(row.price); return; }
            if (traffic.security.strip(v.bodyId().GetIndexAndSequenceNumber())) { pay(row.price); showToast("Tracker's out. Nobody is listening now", 2.5f); if (audioOk) audio.play(Sfx::Rack, v.position(), 0.9f); LOGI("garage: tracker out"); }
            g.sel = 0; garageRows(); return;
        }
        if (row.act == DO_REGISTER) {
            if (v.kept || myCars.size() >= 12) { showToast("No free garage slot", 2.f); return; }
            if (!pay(row.price)) return;
            traffic.security.strip(v.bodyId().GetIndexAndSequenceNumber());
            noteCar(v);
            g.sel = 0; garageRows(); saveProgress();
            showToast("Registered and saved", 2.f); return;
        }
        if (row.act == DO_GOODS) {
            if (!g.sure) { g.sure = true; showToast("Sell goods for $" + std::to_string(row.price) + "? Press again", 2.5f); return; }
            g.sure = false;
            if (traffic.security.goods.sell(money, row.price)) {
                if (audioOk) audio.playUI(Sfx::Cash);
                showToast("Merchandise sold for $" + std::to_string(row.price), 2.5f);
                saveProgress();
            }
            g.sel = 0; garageRows(); return;
        }
        if (row.act == DO_HOT) {
            if (!g.sure) { g.sure = true; showToast("Sell it for $" + std::to_string(row.price) + "? Press again", 2.5f); return; }
            money += row.price; if (audioOk) audio.playUI(Sfx::Cash);
            const Landmark& l = world.data.landmarks[g.lm];
            garage = {}; garageCooldown = 1e9f;
            exitVehicle(); player.teleport(l.counter, PI); eraseVehicle(&v);
            showToast("Sold. You were never here", 2.5f); LOGI("garage: hot car sold for %d", row.price); saveProgress(); return;
        }
        if (row.act == DO_SELL) {
            if (!g.sure) { g.sure = true; showToast("Sell it for $" + std::to_string(row.price) + "? Press again", 2.5f); return; }
            money += row.price; if (audioOk) audio.playUI(Sfx::Cash);
            const uint32_t id = v.kept; const Landmark& l = world.data.landmarks[g.lm];
            garage = {}; garageCooldown = 1e9f;
            exitVehicle(); player.teleport(l.counter, PI); eraseVehicle(&v);
            std::erase_if(myCars, [&](const MyCar& c) { return c.id == id; });
            showToast("Sold", 2.f); saveProgress(); return;
        }
        g.root = g.sel; g.page = row.act; g.sel = g.page == INTERIOR ? 0 : std::max(0, fitted(g.page, g.now)); garageRows(); return;
    }
    if (row.act == fitted(g.page, g.now)) return;
    if (traffic.security.tracked(v.bodyId().GetIndexAndSequenceNumber())) return;
    if (!pay(row.price)) return;
    const vec3 was = g.now.paint;
    put(g.page, row.act, g.now); g.look = g.now;
    v.fit(g.now.mods); show(v, g.now);
    if (g.page <= PROFILE && audioOk) audio.play(Sfx::Rack, v.position(), 0.9f);
    if (g.page == PAINT) {
        g.now.livery &= ~(7u << 3); show(v, g.now); // and washed
    }
    if (g.page == SPOILERS && audioOk) audio.play(Sfx::Rack, v.position(), 0.7f);
    if (g.page == PAINT && glm::length(g.now.paint - was) > 0.05f)
        traffic.security.shop.respray(v.bodyId().GetIndexAndSequenceNumber());
    if (g.page == PAINT && wantedStars > 0 && glm::length(g.now.paint - was) > 0.05f) { clearWanted(nullptr); showToast("New colour, stars gone", 3.f); LOGI("garage: stars cleared"); }
    if (v.kept) noteCar(v);
    saveProgress(); garageRows();
}

void Game::updateGarage(float dt) {
    // the player's cars: where they stand, and back again when the player returns to where one was left
    for (auto& e : vehicles) if (e.v->kept) { if (MyCar* c = myCar(e.v->kept)) { if (e.v->wrecked && !c->wrecked) showToast("Your " + e.v->def.name + " is a write-off. Any garage can rebuild it", 4.f); noteCar(*e.v); } else e.v->kept = 0; }
    if (const vec3 pp = playerTargetPos(); !racing()) for (auto& c : myCars) {
        if (c.wrecked || glm::length(c.pos - pp) > 170.f || liveCar(c.id)) continue;
        bool taken = false; for (auto& e : vehicles) taken |= glm::length(e.v->position() - c.pos) < 4.5f && e.v.get() != current;
        if (!taken) { bringCar(c, c.pos, c.yaw); break; }
    }
    // debug: BK_GARAGE="4:2,6:7,10" puts the car in the bay, buys part 2 on page 4 and 7 on page 6, then looks at page 10 (":n" more: at row n, unbought)
    static const char* script = getenv("BK_GARAGE");
    if (script && current && gameTime > 1.0) {
        if (!garage.open && !getenv("BK_GARAGE_DRIVE")) { int want = getenv("BK_GARAGE_KIND") ? atoi(getenv("BK_GARAGE_KIND")) : 0; for (auto& l : world.data.landmarks) if (l.type == LandmarkType::Garage && l.garage == want) { current->place(l.spots[0], PI); break; } }
        if (garage.open && garage.phase == 2) {
            for (const char* q = script; *q;) {
                int page = 0, i = -1, n = 0; if (sscanf(q, "%d%n", &page, &n) < 1) break; q += n; if (*q == ':') { sscanf(q + 1, "%d%n", &i, &n); q += 1 + n; }
                garage.page = page; garage.sel = 0; garageRows(); if (i >= 0) garage.sel = std::min(i, (int)garage.rows.size() - 1);
                if (*q == ',') { q++; money = std::max(money, 90000); garagePick(); }
            }
            script = nullptr;
        }
    }
    if (garage.open || rollOut.car || traffic.security.attempt.active) return;
    garageCooldown -= dt;
    if (!current || flight.active) { garageCooldown = std::min(garageCooldown, 0.f); return; }
    const int in = interiorAt(current->position());
    const bool here = in >= 0 && world.data.landmarks[in].type == LandmarkType::Garage;
    if (!here) { garageCooldown = std::min(garageCooldown, 1.5f); return; }
    if (garageCooldown > 0 || current->speed() > 18.f || current->velocity().z > 1.f || racing() || wastedTimer >= 0 || bustedTimer >= 0) return;
    garageCooldown = 1e9f; // once per visit
    const std::string& shop = garage_catalog::get(world.data.landmarks[in].garage).name;
    bool police = false; for (auto& e : vehicles) police |= e.v.get() == current && e.police;
    if (wantedStars > 0 && copsSeePlayer) { showToast(shop + ": the cops saw you come in. Lose them first", 3.f); return; }
    if (police || current->stock().colors.size() == 1) { showToast(shop + ": we don't touch company cars", 3.f); return; }
    if (mission.active && mission.car == current) { showToast(shop + ": not that one, it's spoken for", 3.f); return; }
    openGarage(in);
}

// The car is driven for the player: into the bay and to a stop, round on the turntable, and out to the street again.
void Game::driveBay(float dt) {
    auto& g = garage;
    Actions& a = input->a;
    auto still = [&] { a.throttle = a.brake = a.steer = 0; a.handbrake = false; a.fire = a.aim = a.firePressed = a.horn = false; a.enterExitPressed = false; };
    if (rollOut.car) {
        const Landmark& l = world.data.landmarks[rollOut.lm]; Vehicle* v = rollOut.car;
        if (!current || v != current || v->wrecked || wastedTimer >= 0 || bustedTimer >= 0) { rollOut = {}; return; }
        still(); rollOut.age += dt; camYaw = 0; camPitch = -0.1f; lookIdle = 9.f;
        const vec3 p = v->position(); const float yaw = std::atan2(v->forward().x, v->forward().z);
        const bool round = std::fabs(yaw) < 0.06f;
        bool clear = true; // people walking past the door go first
        for (auto& q : peds.peds) if (q.alive()) { const vec3 d = q.pos - p; clear &= !(std::fabs(d.x) < v->def.size.x * 0.5f + 1.1f && d.z > 0 && d.z < v->def.size.z * 0.5f + 1.2f + rollOut.pace * 0.7f); }
        if (round) rollOut.pace = clear ? std::min(rollOut.pace + dt * 3.5f, 5.f) : std::max(rollOut.pace - dt * 12.f, 0.f);
        v->glide(vec3((l.spots[0].x - p.x) * 3.f, 0, round ? rollOut.pace : (l.spots[0].z - p.z) * 4.f), round ? -yaw * 6.f : clampf(-yaw * 6.f, -2.6f, 2.6f));
        if (p.z > l.inMx.y + v->def.size.z * 0.5f + 0.4f || rollOut.age > 9.f) { LOGI("garage: rolled out after %.1f s at %.1f m/s", rollOut.age, v->speed()); rollOut = {}; }
        return;
    }
    if (!g.open || !g.car) return;
    const Landmark& l = world.data.landmarks[g.lm]; Vehicle& v = *g.car; const vec2 to(l.spots[0].x, l.spots[0].z);
    const vec3 p = v.position(); float yaw = std::atan2(v.forward().x, v.forward().z);
    if (g.phase == 0) {
        still(); g.run += dt;
        const float t = std::min(g.run / g.takes, 1.f), k = g.rush;
        auto along = [&](float x) { return ((k - 2.f) * x + (3.f - 2.f * k)) * x * x + k * x; };
        auto path = [&](float x, vec2* d) { // from here along the nose, to there straight in from the street
            const float s = along(x), s2 = s * s, s3 = s2 * s; const vec2 m0 = g.dir * g.way, m1 = vec2(0, -1) * g.way;
            if (d) *d = g.from * (6 * s2 - 6 * s) + m0 * (3 * s2 - 4 * s + 1) + to * (6 * s - 6 * s2) + m1 * (3 * s2 - 2 * s);
            return g.from * (2 * s3 - 3 * s2 + 1) + m0 * (s3 - 2 * s2 + s) + to * (3 * s2 - 2 * s3) + m1 * (s3 - s2);
        };
        vec2 d; const vec2 q = path(t, &d), n = path(std::min(t + dt / g.takes, 1.f), nullptr);
        vec2 vel = (n - q) / std::max(dt, 1e-3f) + (q - vec2(p.x, p.z)) * 6.f;
        if (glm::length(d) < 1e-3f) d = vec2(0, -1);
        const float want = std::atan2(d.x * g.back, d.y * g.back), err = std::remainder(want - yaw, 2.f * PI);
        v.glide(vec3(vel.x, 0, vel.y), clampf(err * 8.f, -4.f, 4.f));
        a.brake = v.speed() > 1.5f ? 0.3f : 0.f; // the lamps
        if (t >= 1.f && (glm::length(vec2(p.x, p.z) - to) < 0.12f || g.run > g.takes + 0.6f)) { g.phase = 1; g.age = 0; LOGI("garage: stopped after %.1f s, %.2f m off, yaw %.2f", g.run, glm::length(vec2(p.x, p.z) - to), yaw); }
        return;
    }
    const float err = std::remainder(0.f - yaw, 2.f * PI);
    if (getenv("BK_GARAGE_TRACE")) LOGI("bay %d at %.2f %.3f %.2f yaw %.2f err %.2f up %.3f turn %.2f floor %.2f%s", g.phase, p.x, p.y, p.z, yaw, err, (v.rotation() * vec3(0, 1, 0)).y, v.yawRate(), l.floorY, v.debugWheels().c_str());
    if (g.phase == 1) { g.spin = std::min(g.spin + dt * 1.6f, 1.5f); if (std::fabs(err) < 0.02f) { g.phase = 2; } }
    else v.glide(vec3((to.x - p.x) * 4.f, 0, (to.y - p.z) * 4.f), -yaw * 4.f); // and kept there
    if (g.phase == 1) v.glide(vec3((to.x - p.x) * 4.f, 0, (to.y - p.z) * 4.f), (err < 0 ? -1.f : 1.f) * std::min(g.spin, std::fabs(err) * 2.5f + 0.05f));
}

// Menu input. Nothing drives while it is open.
void Game::updateGarageMenu(float dt) {
    auto& g = garage;
    driveBay(dt);
    if (!g.open) return;
    if (!current || current != g.car || wastedTimer >= 0 || bustedTimer >= 0) {
        for (auto& e : vehicles) if (e.v.get() == g.car) show(*g.car, g.now); // what was only being looked at comes off again
        garage = {}; return;
    }
    if (wantedStars > 0 && copsSeePlayer) { showToast("They found you!", 2.f); closeGarage(); return; }
    Actions& a = input->a; g.age += dt;
    if (g.phase == 0) { a.move = vec2(0); a.pausePressed = a.mapPressed = a.cameraPressed = a.confirm = a.back = a.resetVehiclePressed = a.pointerPressed = false; return; }
    const int n = (int)g.rows.size(), was = g.sel;
    if (a.menuUp) g.sel = (g.sel + n - 1) % n;
    if (a.menuDown) g.sel = (g.sel + 1) % n;
    if (g.sel != was) g.sure = false;
    const bool back = a.back || a.pausePressed || (a.enterExitPressed && !a.confirm);
    if (a.pointerPressed && g.age > 0.3f) {
        const float s = ui::screen().y / 1080.f, x0 = 60 * s, w = 620 * s, y0 = ui::screen().y * 0.16f + 110 * s;
        const int first = firstRow(n, g.sel), rows = std::min(n, ROWS);
        const float px = a.pointerPos.x, py = a.pointerPos.y;
        if (px > x0 && px < x0 + w) {
            if (py > y0 + rows * ROW_H * s && py < y0 + rows * ROW_H * s + 60 * s) { // the foot of the list: more on the right, back on the left
                if (n > ROWS && px > x0 + w * 0.5f) g.sel = first + ROWS >= n ? 0 : std::min(n - 1, first + ROWS + ROWS / 2); else a.back = true;
            } else for (int i = first; i < first + rows; i++) {
                const float y = y0 + (i - first) * ROW_H * s;
                if (py > y - 10 * s && py < y + 52 * s) { if (i == g.sel || isMenu(g.page)) { g.sel = i; a.confirm = true; } else g.sel = i; break; } // first tap looks, second buys
            }
        }
    }
    // the part under the finger, on the car
    if (!isMenu(g.page)) { g.look = g.now; put(g.page, g.rows[g.sel].act, g.look); show(*g.car, g.look); }
    if (back || a.back) {
        if (g.page == ROOT) closeGarage();
        else { const bool up = g.page > INTERIOR; g.page = up ? INTERIOR : ROOT; g.sel = up ? g.sub : g.root; g.look = g.now; show(*g.car, g.now); garageRows(); }
    } else if (a.confirm && g.age > 0.3f) garagePick();
    a.throttle = a.brake = a.steer = 0; a.handbrake = true; a.move = vec2(0); a.fire = a.aim = a.firePressed = false; a.horn = false;
    a.enterExitPressed = a.pausePressed = a.mapPressed = a.cameraPressed = a.confirm = a.back = a.resetVehiclePressed = false;
    a.weaponNext = a.weaponPrev = a.reloadPressed = false; a.weaponSlot = -1;
}

bool Game::garageInside() const { return garage.open && garage.car == current && current && inCabin(garage.page); }

// The camera goes to whatever is being looked at.
void Game::garageCamera(vec3& eye, vec3& f) {
    auto& g = garage; const Vehicle& v = *g.car; const Landmark& l = world.data.landmarks[g.lm];
    vec3 from(3.7f, 1.0f, 4.6f), at(0, -0.05f, 0.3f);
    const int page = g.page == ROOT && !g.rows.empty() && g.rows[g.sel].act < PAGES ? g.rows[g.sel].act : g.page;
    switch (page) {
    case ENGINE: case TURBO: from = {1.5f, 1.25f, 4.7f}; at = {0, 0, 1.4f}; break;
    case BRAKES: case TYRES: case PROFILE: case WHEELS: case RIMS: from = {3.2f, 0.05f, 2.9f}; at = {0.8f, -0.32f, 1.35f}; break;
    case SPRINGS: from = {4.9f, -0.05f, 0.6f}; at = {0, -0.15f, 0.1f}; break;
    case FINISH: from = {2.8f, 0.8f, 3.9f}; at = {0.2f, 0, 0.9f}; break;
    case SPOILERS: from = {2.9f, 1.15f, -4.3f}; at = {0, 0.2f, -1.2f}; break;
    case UNDERGLOW: from = {4.3f, 0.35f, 3.9f}; at = {0, -0.45f, 0.1f}; break;
    case STRIPES: case STRIPE_COLOUR: from = {2.9f, 1.7f, 4.7f}; at = {0, 0.1f, 0.3f}; break;
    case TINT: from = {3.8f, 0.55f, 0.9f}; at = {0.3f, 0.35f, -0.2f}; break;
    }
    if (garageInside()) { // from the dash back at the seats, or from between them at the dash
        const vec3 s = v.def.seat; const float sway = std::sin(g.age * 0.35f) * 0.03f;
        const bool dash = page == TRIMS; const mat4 m = v.bodyMatrix(1.f);
        const vec3 a = dash ? vec3(-0.02f + sway, s.y + 0.58f, s.z - 0.12f) : vec3(s.x * 0.45f + sway, s.y + 0.58f, s.z + 0.52f), b = dash ? vec3(-s.x * 0.45f, s.y + 0.20f, s.z + 0.75f) : vec3(-s.x * 1.02f, s.y + 0.13f, s.z - 0.10f);
        eye = vec3(m * vec4(a, 1)); f = glm::normalize(vec3(m * vec4(b, 1)) - eye); g.eye = vec3(0);
        f = glm::normalize(f - glm::normalize(glm::cross(f, vec3(0, 1, 0))) * 0.20f);
        return;
    }
    const float k = v.def.size.z / 4.7f, turn = std::sin(g.age * 0.22f) * 0.10f;
    // the camera belongs to the room, and does not go round with the turntable
    const quat q = glm::angleAxis(turn, vec3(0, 1, 0)); const vec3 base(l.spots[0].x, g.high, l.spots[0].z);
    const float settled = g.phase ? saturate(g.age / 1.2f) : 0.f, blend = g.eye == vec3(0) ? 1.f : expDecay(lerpf(1.7f, 4.5f, settled), frameDt);
    if (g.phase == 0) at = (v.position() - base) / k;
    g.eye += (from * k - g.eye) * blend; g.at += (at * k - g.at) * blend;
    eye = base + q * g.eye;
    eye = vec3(clampf(eye.x, l.inMn.x + 0.45f, l.inMx.x - 0.45f), clampf(eye.y, l.floorY + 0.25f, l.ceilY - 0.7f), clampf(eye.z, l.inMn.y + 0.45f, l.inMx.y + lerpf(9.f, -0.45f, settled)));
    f = glm::normalize(base + q * g.at - eye);
    f = glm::normalize(f - glm::normalize(glm::cross(f, vec3(0, 1, 0))) * 0.13f * settled); // the list covers the left of the picture
}

void Game::drawGarage(float W, float H, float s) {
    auto& g = garage;
    if (!g.open || !g.car || g.phase == 0) return;
    const auto& shop = garage_catalog::get(world.data.landmarks[g.lm].garage);
    const vec4 white(1, 1, 1, 1), soft(0.72f, 0.75f, 0.80f, 0.9f), green(0.45f, 1, 0.5f, 1); const vec3 hue = world.data.landmarks[g.lm].color;
    const int n = (int)g.rows.size(), first = firstRow(n, g.sel), rows = std::min(n, ROWS);
    const float x0 = 60 * s, w = 620 * s, top = H * 0.115f, y0 = top + 104 * s;
    char buf[80];
    ui::rect(x0 - 20 * s, top - 20 * s, w + 40 * s, 130 * s + rows * ROW_H * s + 70 * s, vec4(0.02f, 0.02f, 0.05f, 0.80f));
    ui::rect(x0 - 20 * s, top - 20 * s, w + 40 * s, 6 * s, vec4(hue, 1));
    ui::text(x0, top, g.page == ROOT ? shop.name.c_str() : TITLE[g.page], g.page == ROOT ? 30 * s : 36 * s, white);
    ui::text(x0, top + 48 * s, g.car->def.name.c_str(), 20 * s, soft);
    snprintf(buf, sizeof buf, "$%d", money); ui::text(x0 + w, top + 4 * s, buf, 30 * s, green, 2);
    for (int i = first; i < first + rows; i++) {
        const GarageRow& r = g.rows[i]; const float y = y0 + (i - first) * ROW_H * s; const bool on = r.note == "on the car", sell = g.page == ROOT && (r.act == DO_SELL || r.act == DO_HOT || r.act == DO_GOODS);
        if (i == g.sel) ui::rect(x0 - 10 * s, y - 14 * s, w + 20 * s, 74 * s, vec4(hue * 0.5f, 0.45f));
        float x = x0 + 6 * s;
        if (g.page == PAINT || g.page == STRIPE_COLOUR || g.page == RIMS || g.page == UNDERGLOW || g.page == SEAT_COLOUR || g.page == INSERTS || g.page == STITCHING) {
            const vec3 c = rgb(g.page == PAINT ? PAINTS[r.act].col : g.page == STITCHING ? THREADS[r.act].col : inCabin(g.page) ? SEAT_COLOURS[r.act].col : g.page == RIMS ? RIM_SHOWN[r.act] : g.page == UNDERGLOW ? GLOW_SHOWN[r.act] : STRIPE_COLOURS[r.act].col);
            ui::rect(x - 1 * s, y - 3 * s, 46 * s, 46 * s, vec4(1, 1, 1, 0.35f)); ui::rect(x + 1 * s, y - 1 * s, 42 * s, 42 * s, vec4(c, 1)); x += 62 * s;
        }
        const bool afford = r.price <= money || sell;
        ui::text(x, r.note.empty() ? y + 4 * s : y - 5 * s, r.label.c_str(), 26 * s, afford ? white : vec4(0.62f, 0.62f, 0.64f, 0.85f));
        if (!r.note.empty()) ui::text(x, y + 32 * s, r.note.c_str(), 15 * s, on ? vec4(hue, 1) : soft);
        if (r.price > 0) { snprintf(buf, sizeof buf, sell ? "+$%d" : "$%d", r.price); ui::text(x0 + w - 6 * s, y + 4 * s, buf, 24 * s, afford ? green : vec4(1, 0.4f, 0.4f, 0.9f), 2); }
        else if (!isMenu(g.page) && !on) ui::text(x0 + w - 6 * s, y + 4 * s, "free", 20 * s, soft, 2);
    }
    const bool touch = input->lastDevice == InputDevice::Touch, pad = input->lastDevice == InputDevice::Gamepad;
    const bool ps = pad && (input->gamepadName.find("DualSense") != std::string::npos || input->gamepadName.find("PS") != std::string::npos);
    const char* hint = touch ? (g.page == ROOT ? "Tap here to drive out" : "Tap to look, again to buy. Here: back") : pad ? (ps ? "Cross choose   Circle back" : "A choose   B back") : "Enter choose   Esc back";
    ui::text(x0, y0 + rows * ROW_H * s + 14 * s, hint, 18 * s, soft);
    if (n > ROWS) { snprintf(buf, sizeof buf, touch ? "%d-%d of %d  more" : "%d-%d of %d", first + 1, first + rows, n); ui::text(x0 + w, y0 + rows * ROW_H * s + 14 * s, buf, 18 * s, soft, 2); }
    if (inCabin(g.page)) return;
    // what the car can do, and what the part under the finger would change
    static const char* NAMES[] = {"Top speed", "Acceleration", "Cornering", "Braking", "Off road"};
    float now[5], then[5]; figures(Vehicle::tuned(g.car->stock(), g.now.mods), now); figures(Vehicle::tuned(g.car->stock(), g.look.mods), then);
    const float pw = 430 * s, px = W - pw - 60 * s, py = H - 390 * s;
    ui::rect(px - 20 * s, py - 20 * s, pw + 40 * s, 350 * s, vec4(0.02f, 0.02f, 0.05f, 0.72f));
    for (int i = 0; i < 5; i++) {
        const float y = py + i * 62 * s, lo = std::min(now[i], then[i]) / 10.f, hi = std::max(now[i], then[i]) / 10.f, d = then[i] - now[i];
        ui::text(px, y, NAMES[i], 20 * s, white);
        const vec4 mark = d > 0.04f ? green : d < -0.04f ? vec4(1, 0.42f, 0.38f, 1) : white;
        snprintf(buf, sizeof buf, "%.1f", then[i]); ui::text(px + pw, y, buf, 20 * s, mark, 2);
        ui::rect(px, y + 30 * s, pw, 9 * s, vec4(1, 1, 1, 0.14f)); ui::rect(px, y + 30 * s, pw * lo, 9 * s, vec4(0.9f, 0.92f, 0.95f, 0.95f));
        if (hi - lo > 0.004f) ui::rect(px + pw * lo, y + 30 * s, pw * (hi - lo), 9 * s, mark);
    }
}
