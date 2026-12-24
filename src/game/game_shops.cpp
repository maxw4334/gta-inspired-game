// Walk-in shops (gun shop, clothing, hospital, bar, car dealer) and the drive-in Fresh Coat.
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>

namespace {
enum ShopKind { K_WEAPON, K_AMMO, K_ARMOR, K_HEAL, K_DRINK, K_OUTFIT, K_CAR, K_LEAVE };

struct OutfitDef { const char* name; int price; uint32_t shirt, pants, shoes, shirt2; uint8_t top, bottom, shoe; };
const OutfitDef OUTFITS[] = {
    {"Original look",     0,   0xe8e2d0, 0x2c3a55, 0xf0f0f0, 0xf2f2f0, TOP_TEE, BOT_JEANS, SHOE_SNEAKER},
    {"Beach casual",      120, 0x2fa59a, 0xc8b48a, 0xf4f4f4, 0xf2efe6, TOP_FLORAL, BOT_SHORTS, SHOE_SNEAKER},
    {"Street hoodie",     200, 0x222226, 0x3a4a6a, 0xc02020, 0xf0f0f0, TOP_HOODIE, BOT_JEANS, SHOE_SNEAKER},
    {"Neon nights",       350, 0xff3fa0, 0x1a1a22, 0xf0f0f0, 0x18181c, TOP_JACKET, BOT_JEANS, SHOE_SNEAKER},
    {"Linen suit",        550, 0xe6dcc4, 0xe6dcc4, 0x6a4a30, 0xf4f4f0, TOP_SUIT, BOT_SLACKS, SHOE_DRESS},
    {"Midnight business", 800, 0x1c2438, 0x1c2438, 0x101010, 0xe8ecf2, TOP_SUIT, BOT_SLACKS, SHOE_DRESS},
};

struct CarPrice { const char* id; int price; };
const CarPrice CARS[] = {{"sedan", 3500}, {"van", 5000}, {"pickup", 6500}, {"suv", 9000}, {"muscle", 14000}, {"sports", 24000}};

// The same person behind the same counter every time, dressed for the job.
Outfit clerkOutfit(const Landmark& l) {
    Rng r((uint64_t)((int)l.type * 7919 + (int)(l.pos.x * 3.f) + 5));
    Outfit o = randomPerson(r);
    o.hat = HAT_NONE; o.shades = false; o.bottom = BOT_SLACKS; o.shoe = SHOE_DRESS;
    auto wear = [&](uint8_t top, uint32_t shirt, uint32_t shirt2, uint32_t pants, uint32_t shoes) {
        o.top = top; o.shirt = rgb(shirt); o.shirt2 = rgb(shirt2); o.pants = rgb(pants); o.shoes = rgb(shoes);
    };
    switch (l.type) {
    case LandmarkType::GunShop:   wear(TOP_POLO, 0x4a5a3a, 0xe0d8c0, 0x3a3a3a, 0x2a2018); o.shoe = SHOE_BOOT; o.hat = HAT_CAP; o.hatColor = rgb(0x3a4a2c); break;
    case LandmarkType::Hospital:  wear(TOP_SCRUBS, 0x8ad0d0, 0xf0f0f0, 0x8ad0d0, 0xf0f0f0); o.shoe = SHOE_SNEAKER; break;
    case LandmarkType::Clothes:   wear(TOP_JACKET, 0x202022, 0xe58aa6, 0x202022, 0x101010); break;
    case LandmarkType::Bar:       wear(TOP_SHIRT, 0xf4f0e8, 0x1a1a1a, 0x1a1a1a, 0x1a1a1a); break;
    case LandmarkType::CarDealer: wear(TOP_SUIT, 0x30406a, 0xf2f2f0, 0x30406a, 0x2a1e16); break;
    default: break;
    }
    return o;
}

bool inRect(vec3 p, vec2 mn, vec2 mx) { return p.x > mn.x && p.x < mx.x && p.z > mn.y && p.z < mx.y; }
} // namespace

int Game::interiorAt(vec3 p) const {
    const auto& L = world.data.landmarks;
    for (size_t i = 0; i < L.size(); i++)
        if (L[i].enterable && inRect(p, L[i].inMn, L[i].inMx) && p.y > L[i].floorY - 1.f && p.y < L[i].ceilY + 0.5f) return (int)i;
    return -1;
}

int Game::counterNear(vec3 p) const {
    const auto& L = world.data.landmarks;
    for (size_t i = 0; i < L.size(); i++) {
        if (!L[i].enterable) continue;
        vec3 d = p - L[i].counter;
        if (std::fabs(d.y) < 1.5f && d.x * d.x + d.z * d.z < 2.2f * 2.2f) return (int)i;
    }
    return -1;
}

void Game::openShop(int lm) {
    shopOpen = lm;
    shopSel = 0;
    buildShopItems();
    // face the counter
    player.yaw = PI;
    if (audioOk) { audio.playUI(Sfx::Cash); }
}

void Game::buildShopItems() {
    shopItems.clear();
    if (shopOpen < 0) return;
    const Landmark& l = world.data.landmarks[shopOpen];
    char buf[96];
    switch (l.type) {
    case LandmarkType::GunShop:
        for (int w = W_PISTOL; w < W_COUNT; w++) {
            const WeaponDef& d = WEAPONS[w];
            if (!arsenal.owned[w]) shopItems.push_back({d.name, "comes with a starting supply", d.price, K_WEAPON, w});
            else {
                snprintf(buf, sizeof(buf), "%s ammo  (+%d)", d.name, d.ammoPack);
                std::string note = std::to_string(arsenal.total(w)) + " carried";
                if (w == W_GRENADE) { snprintf(buf, sizeof(buf), "Grenades  (+%d)", d.ammoPack); }
                shopItems.push_back({buf, note, d.ammoPrice, K_AMMO, w});
            }
        }
        shopItems.push_back({"Body armor", playerArmor >= 99.f ? "fully armored" : "absorbs most damage", 250, K_ARMOR, 0});
        break;
    case LandmarkType::Hospital:
        shopItems.push_back({"Treatment", playerHealth >= 99.f ? "you're healthy" : "restores full health", 100, K_HEAL, 100});
        break;
    case LandmarkType::Bar:
        shopItems.push_back({"Cafecito", "+10 health", 5, K_DRINK, 10});
        shopItems.push_back({"Rum punch", "+25 health", 14, K_DRINK, 25});
        shopItems.push_back({"Pelican platter", "+60 health", 40, K_DRINK, 60});
        break;
    case LandmarkType::Clothes:
        for (int i = 0; i < (int)(sizeof(OUTFITS) / sizeof(OUTFITS[0])); i++) {
            bool wearing = glm::length(player.outfit.shirt - rgb(OUTFITS[i].shirt)) < 0.01f && glm::length(player.outfit.pants - rgb(OUTFITS[i].pants)) < 0.01f && player.outfit.top == OUTFITS[i].top;
            shopItems.push_back({OUTFITS[i].name, wearing ? "wearing" : "", OUTFITS[i].price, K_OUTFIT, i});
        }
        break;
    case LandmarkType::CarDealer:
        for (int i = 0; i < (int)(sizeof(CARS) / sizeof(CARS[0])); i++)
            if (const VehicleDef* d = vehicleLib.get(CARS[i].id)) shopItems.push_back({d->name, "delivered to the curb", CARS[i].price, K_CAR, i});
        break;
    default: break;
    }
    shopItems.push_back({"Leave", "", 0, K_LEAVE, 0});
    shopSel = std::min(shopSel, (int)shopItems.size() - 1);
}

void Game::shopBuy(int i) {
    if (i < 0 || i >= (int)shopItems.size()) return;
    const ShopItem it = shopItems[i];
    if (it.kind == K_LEAVE) { shopOpen = -1; return; }
    // things that would be wasted
    if (it.kind == K_ARMOR && playerArmor >= 99.f) { showToast("You're already wearing armor", 1.5f); return; }
    if ((it.kind == K_HEAL || it.kind == K_DRINK) && playerHealth >= 99.f && it.kind == K_HEAL) { showToast("You don't need treatment", 1.5f); return; }
    if (it.kind == K_OUTFIT && it.note == "wearing") return;
    if (money < it.price) { showToast("Not enough cash", 1.5f); input->rumble(0.2f, 0.1f, 120); return; }
    money -= it.price;
    const Landmark& l = world.data.landmarks[shopOpen];
    switch (it.kind) {
    case K_WEAPON: {
        const WeaponDef& d = WEAPONS[it.arg];
        arsenal.give(it.arg, it.arg == W_GRENADE ? d.ammoPack : d.mag * 3);
        arsenal.select(it.arg);
        showToast(std::string("Bought ") + d.name, 2.f);
        break;
    }
    case K_AMMO: arsenal.give(it.arg, WEAPONS[it.arg].ammoPack); showToast("Ammo bought", 1.5f); break;
    case K_ARMOR: playerArmor = 100; showToast("Armor on", 1.5f); break;
    case K_HEAL: playerHealth = 100; showToast("Patched up", 1.5f); break;
    case K_DRINK: playerHealth = std::min(100.f, playerHealth + it.arg); showToast("Refreshing", 1.2f); break;
    case K_OUTFIT: {
        const OutfitDef& o = OUTFITS[it.arg];
        player.outfit.shirt = rgb(o.shirt); player.outfit.pants = rgb(o.pants); player.outfit.shoes = rgb(o.shoes);
        player.outfit.shirt2 = rgb(o.shirt2); player.outfit.top = o.top; player.outfit.bottom = o.bottom; player.outfit.shoe = o.shoe;
        showToast(std::string("Changed into: ") + o.name, 1.5f);
        break;
    }
    case K_CAR: {
        const VehicleDef* d = vehicleLib.get(CARS[it.arg].id);
        vec3 out = world.nearestRoadPoint(l.pos + vec3(0, 0, 6.f));
        RayHit g = physics.castRay(out + vec3(0, 10, 0), vec3(0, -1, 0), 30, true);
        if (g.hit) out.y = g.point.y;
        Rng r((uint64_t)(gameTime * 1000));
        vec3 col = d->colors.empty() ? vec3(0.8f) : d->colors[r.irange(0, (int)d->colors.size() - 1)];
        spawnVehicle(*d, out + vec3(0, 0.15f, 0), PI * 0.5f, col, -1);
        showToast(std::string("Your ") + d->name + " is waiting outside", 3.f);
        break;
    }
    default: break;
    }
    if (audioOk) audio.playUI(Sfx::Cash);
    saveProgress();
    buildShopItems();
}

// Shop menu input. Returns true while the menu is open (the caller then strips movement / combat input).
bool Game::updateShop() {
    Actions& a = input->a;
    if (shopOpen < 0) return false;
    if (current || wastedTimer >= 0 || counterNear(player.position()) != shopOpen) { shopOpen = -1; return false; }
    const int N = (int)shopItems.size();
    if (a.menuUp) shopSel = (shopSel + N - 1) % N;
    if (a.menuDown) shopSel = (shopSel + 1) % N;
    bool close = a.back || a.pausePressed || (a.enterExitPressed && !a.confirm);
    if (a.confirm) shopBuy(shopSel);
    if (a.pointerPressed) {
        vec2 sc = ui::screen();
        float s = sc.y / 1080.f;
        float x0 = 60 * s, w = 620 * s, y0 = sc.y * 0.22f + 110 * s;
        for (int i = 0; i < N; i++) {
            float y = y0 + i * 64 * s;
            if (a.pointerPos.x > x0 && a.pointerPos.x < x0 + w && a.pointerPos.y > y - 10 * s && a.pointerPos.y < y + 50 * s) { shopSel = i; shopBuy(i); }
        }
    }
    if (close) shopOpen = -1;
    // the menu owns these this frame
    a.move = vec2(0); a.sprint = false; a.jumpPressed = false; a.fire = false; a.aim = false; a.firePressed = false;
    a.weaponNext = a.weaponPrev = a.reloadPressed = false; a.weaponSlot = -1;
    a.enterExitPressed = false; a.pausePressed = false; a.mapPressed = false; a.cameraPressed = false;
    return true;
}

// Drive slowly into the Fresh Coat forecourt: repaired, resprayed, $150.
void Game::updateGarage(float dt) {
    garageCooldown -= dt;
    if (!current) return;
    for (auto& l : world.data.landmarks) {
        if (l.type != LandmarkType::Garage) continue;
        vec3 d = current->position() - l.pos;
        float d2 = d.x * d.x + d.z * d.z;
        if (d2 > 20.f * 20.f) garageCooldown = std::min(garageCooldown, 0.f); // drove away: ready for the next visit
        if (d2 > 9.f * 9.f || current->speed() > 3.f || garageCooldown > 0) continue;
        garageCooldown = 1e9f; // once per visit
        if (wantedStars > 0 && copsSeePlayer) { showToast("Fresh Coat: the cops are watching. Lose them first.", 2.5f); return; }
        if (money < 150) { showToast("Fresh Coat: $150. Come back with cash.", 2.5f); return; }
        bool hot = wantedStars > 0;
        money -= 150;
        current->health = 1400.f;
        current->flatTyres = false;
        current->burnTimer = -1.f;
        Rng r((uint64_t)(gameTime * 977) + 3);
        const auto& cols = current->def.colors;
        vec3 np = current->paint;
        for (int k = 0; k < 6 && glm::length(np - current->paint) < 0.05f; k++)
            np = cols.size() > 1 ? cols[r.irange(0, (int)cols.size() - 1)] : vec3(r.f(), r.f(), r.f());
        current->paint = np;
        if (audioOk) audio.playUI(Sfx::Cash);
        if (hot) clearWanted(nullptr);
        showToast(hot ? "Fresh Coat: new paint, and the cops lost track of you. $150" : "Fresh Coat: repaired and resprayed, $150", 3.f);
        return;
    }
}

void Game::renderClerks() {
    vec3 c(cam.pos);
    for (auto& l : world.data.landmarks) {
        if (!l.enterable || glm::length(l.clerk - c) > 90.f) continue;
        HumanPose pose;
        pose.time = (float)gameTime + l.clerk.x * 0.37f; // idle sway, out of step between shops
        // turn toward the player when they come close
        float yaw = 0;
        vec3 pp = player.position();
        if (!current && glm::length(pp - l.clerk) < 8.f) yaw = std::atan2(pp.x - l.clerk.x, pp.z - l.clerk.z) * 0.6f;
        mat4 root = glm::translate(mat4(1.f), l.clerk) * glm::rotate(mat4(1.f), yaw, vec3(0, 1, 0));
        drawHuman(*renderer, root, pose, clerkOutfit(l), cam.pos);
    }
}

void Game::drawShopPrompt(float W, float H, float s) {
    if (current || shopOpen >= 0 || wastedTimer >= 0) return;
    int i = counterNear(player.position());
    if (i < 0) return;
    const Landmark& l = world.data.landmarks[i];
    const char* verb = l.type == LandmarkType::Hospital ? "get treated" : (l.type == LandmarkType::Bar ? "order" : "shop");
    std::string msg = std::string("Press ") + buttonName("enter") + " to " + verb;
    if (input->lastDevice == InputDevice::Touch) msg = std::string("Tap ENTER to ") + verb;
    float tw = ui::textWidth(msg.c_str(), 22 * s);
    ui::rect(W * 0.5f - tw * 0.5f - 18 * s, H * 0.7f - 12 * s, tw + 36 * s, 46 * s, vec4(0, 0, 0, 0.5f));
    ui::text(W * 0.5f, H * 0.7f, msg.c_str(), 22 * s, vec4(1, 1, 1, 1), 1);
}

void Game::drawShop(float W, float H, float s) {
    (void)W;
    if (shopOpen < 0) return;
    const Landmark& l = world.data.landmarks[shopOpen];
    const int N = (int)shopItems.size();
    float x0 = 60 * s, w = 620 * s, top = H * 0.22f;
    ui::rect(x0 - 20 * s, top - 20 * s, w + 40 * s, 130 * s + N * 64 * s + 70 * s, vec4(0.02f, 0.02f, 0.05f, 0.78f));
    ui::rect(x0 - 20 * s, top - 20 * s, w + 40 * s, 6 * s, vec4(l.color, 1));
    ui::text(x0, top, l.name.c_str(), 36 * s, vec4(1, 1, 1, 1));
    char buf[64];
    snprintf(buf, sizeof(buf), "$%d", money);
    ui::text(x0 + w, top + 4 * s, buf, 30 * s, vec4(0.45f, 1, 0.5f, 1), 2);
    float y0 = top + 110 * s;
    for (int i = 0; i < N; i++) {
        const ShopItem& it = shopItems[i];
        float y = y0 + i * 64 * s;
        bool sel = i == shopSel;
        bool afford = it.price <= money;
        if (sel) ui::rect(x0 - 10 * s, y - 10 * s, w + 20 * s, 60 * s, vec4(l.color * 0.6f, 0.45f));
        vec4 col = afford ? vec4(1, 1, 1, sel ? 1.f : 0.85f) : vec4(0.6f, 0.6f, 0.62f, 0.8f);
        ui::text(x0 + 6 * s, y, it.label.c_str(), 26 * s, col);
        if (!it.note.empty()) ui::text(x0 + 6 * s, y + 30 * s, it.note.c_str(), 15 * s, vec4(0.7f, 0.72f, 0.8f, 0.85f));
        if (it.kind != K_LEAVE && it.price > 0) {
            snprintf(buf, sizeof(buf), "$%d", it.price);
            ui::text(x0 + w - 6 * s, y + 4 * s, buf, 24 * s, afford ? vec4(0.45f, 1, 0.5f, 1) : vec4(1, 0.4f, 0.4f, 0.9f), 2);
        }
    }
    const char* hint = "Enter buy   Esc leave";
    if (input->lastDevice == InputDevice::Gamepad) {
        bool ps = input->gamepadName.find("DualSense") != std::string::npos || input->gamepadName.find("PS") != std::string::npos;
        hint = ps ? "Cross buy   Circle leave" : "A buy   B leave";
    } else if (input->lastDevice == InputDevice::Touch) hint = "Tap an item to buy";
    ui::text(x0, y0 + N * 64 * s + 14 * s, hint, 18 * s, vec4(0.75f, 0.75f, 0.85f, 0.9f));
}
