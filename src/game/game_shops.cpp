// Walk-in shops (guns, clothing, hospital, bar, car dealer, stores, barbers, burgers, pharmacies, shoes, hats, tattoos) and the drive-in Fresh Coat.
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>

namespace {
enum ShopKind { K_TAKE = 90, K_WEAPON = 0, K_AMMO, K_ARMOR, K_HEAL, K_DRINK, K_OUTFIT, K_CAR, K_HAIR, K_BEARD, K_DYE, K_SHOES, K_HAT, K_GLASSES, K_INK, K_FETCH, K_CLONER, K_CIRCUIT, K_SCANNER, K_LASER, K_RADIO, K_TAG, K_JAMMER, K_MARKED, K_FENCE, K_PAPERS, K_HOME, K_REFILL, K_MOD, K_LEAVE };

struct OutfitDef { const char* name; int price; uint32_t shirt, pants, shoes, shirt2; uint8_t top, bottom, shoe; uint8_t pattern = PAT_NONE; float loose = 0; };
const OutfitDef OUTFITS[] = {
    {"Original look",     0,   0xe8e2d0, 0x2c3a55, 0xf0f0f0, 0xf2f2f0, TOP_TEE, BOT_JEANS, SHOE_SNEAKER},
    {"Beach casual",      120, 0x2fa59a, 0xc8b48a, 0xf4f4f4, 0xf2efe6, TOP_FLORAL, BOT_SHORTS, SHOE_SNEAKER},
    {"Street hoodie",     200, 0x222226, 0x3a4a6a, 0xc02020, 0xf0f0f0, TOP_HOODIE, BOT_JEANS, SHOE_SNEAKER},
    {"Neon nights",       350, 0xff3fa0, 0x1a1a22, 0xf0f0f0, 0x18181c, TOP_JACKET, BOT_JEANS, SHOE_SNEAKER},
    {"Linen suit",        550, 0xe6dcc4, 0xe6dcc4, 0x6a4a30, 0xf4f4f0, TOP_SUIT, BOT_SLACKS, SHOE_DRESS},
    {"Midnight business", 800, 0x1c2438, 0x1c2438, 0x101010, 0xe8ecf2, TOP_SUIT, BOT_SLACKS, SHOE_DRESS},
    {"Lumber check",      180, 0xa83428, 0x2a3448, 0x5a3a22, 0x1a1a1c, TOP_SHIRT, BOT_JEANS, SHOE_BOOT, PAT_CHECKS, 0.4f},
    {"Tie-dye summer",    90,  0xe86a9a, 0xd8c8a0, 0xf0f0f0, 0x40b0d8, TOP_TEE, BOT_SHORTS, SHOE_SNEAKER, PAT_DYE, 0.6f},
    {"Raglan and denim",  110, 0xf0ece2, 0x3f5f8c, 0xf0f0f0, 0x23406e, TOP_TEE, BOT_JEANS, SHOE_SNEAKER, PAT_SLEEVES, 0.5f},
    {"Pinstripe Friday",  260, 0xe8eef6, 0x35383f, 0x2a1c14, 0x34507a, TOP_SHIRT, BOT_SLACKS, SHOE_DRESS, PAT_PIN, 0.2f},
    {"Harbor camo",       210, 0x6a7048, 0x3a3a34, 0x2a2018, 0x2c3020, TOP_HOODIE, BOT_SLACKS, SHOE_BOOT, PAT_CAMO, 0.7f},
    {"Track day",         230, 0x1a1a1e, 0x1a1a1e, 0xf2f2f2, 0xe04a10, TOP_JACKET, BOT_SLACKS, SHOE_SNEAKER, PAT_SLEEVES, 0.1f},
};
struct Pick { const char* name; int price; int value; };
const Pick CUTS[] = {{"Shaved", 15, HAIR_NONE}, {"Buzz cut", 20, HAIR_BUZZ}, {"Short back and sides", 30, HAIR_SHORT}, {"Quiff", 45, HAIR_QUIFF}, {"Undercut", 45, HAIR_UNDER}, {"Curls", 60, HAIR_CURLY}, {"Afro", 60, HAIR_AFRO}, {"Locs", 120, HAIR_LOCS}, {"Long", 90, HAIR_LONG}, {"Top knot", 70, HAIR_BUN}};
const Pick BEARDS[] = {{"Clean shave", 10, -1}, {"Full beard", 25, 0}, {"Goatee", 20, 1}, {"Moustache", 20, 2}};
const Pick DYES[] = {{"Dye: black", 40, 0x14100e}, {"Dye: brown", 40, 0x4a3020}, {"Dye: blond", 60, 0xc8a464}, {"Dye: red", 60, 0x8a3018}, {"Dye: electric blue", 90, 0x2060d0}};
const Pick KICKS[] = {{"White lows", 80, 0xf2f2ee}, {"Blackout", 90, 0x141416}, {"Cherry", 110, 0xc02028}, {"Royal", 110, 0x2048b0}, {"Volt", 140, 0xb8e020}, {"Sunset orange", 140, 0xe86a18}, {"Mint", 120, 0x7ad0b0}};
const Pick HATS[] = {{"No hat", 0, HAT_NONE}, {"Cap", 35, HAT_CAP | 0x101820 << 8}, {"Red cap", 35, HAT_CAP | 0xa82a24 << 8}, {"Beanie", 40, HAT_BEANIE | 0x3a4a5a << 8}, {"Bucket hat", 45, HAT_BUCKET | 0xe0d0a8 << 8}, {"Straw hat", 60, HAT_STRAW | 0xd8bc80 << 8}, {"Headphones", 180, HAT_PHONES | 0x1c1e22 << 8}};
const Pick GLASSES[] = {{"Bare face", 0, 0}, {"Sunglasses", 60, 1}, {"Clear frames", 90, 2}};

struct CarPrice { const char* id; int price; };
const CarPrice CARS[] = {{"meridian_ev",26000},{"facet",42000},{"concord",9200},{"sora",10200},{"dew",3200},{"dew2",12700},{"sedan", 3500}, {"van", 5000}, {"pickup", 6500}, {"suv", 9000}, {"muscle", 14000}, {"sports", 24000},
                         {"hatch", 2800}, {"coupe", 11000}, {"exec", 16000}, {"dune", 12000}, {"classic", 19000}, {"super", 65000},
                         {"rally", 13500}, {"estate", 31500}, {"trail", 12000}, {"ridge", 17500},
                         {"regal", 5500}, {"barge", 3200}, {"boxer", 6500}, {"boxst", 14500}, {"quat", 17500}, {"quatw", 19000}, {"rover", 11000}, {"ix", 26000}, {"tower", 3400}, {"towerx", 5200},
                         {"long", 17000}, {"three", 12500}, {"pixel", 14500}, {"sweep", 13500}, {"hybrid", 9500}, {"nordic", 19500},
                         {"lift", 46000}, {"boxy", 13000}, {"slope", 42000}, {"grand", 26000}, {"micro", 2400}, {"pony", 21000}, {"mid", 38000}};

} // namespace
int carPrice(const std::string& id) { for (auto& c : CARS) if (id == c.id) return c.price; return id == "box" || id == "boxtruck" ? 7000 : id == "minivan" || id == "wagon" ? 4200 : 6000; }
namespace {
} // namespace
// The same person behind the same counter every time, dressed for the job.
Outfit clerkOutfit(const Landmark& l) {
    Rng r((uint64_t)((int)l.type * 7919 + (int)(l.pos.x * 3.f) + 5));
    Outfit o = randomPerson(r);
    wearPlain(o);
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
    case LandmarkType::GasStation: wear(TOP_POLO, 0xd8d4c8, 0xc8281e, 0x34383e, 0x202020); break;
    case LandmarkType::Store:     wear(TOP_POLO, 0xc83a2a, 0xf4f0e0, 0x2a2c30, 0x202020); o.hat = HAT_CAP; o.hatColor = rgb(0xc83a2a); break;
    case LandmarkType::Burger:    wear(TOP_POLO, 0xf0c030, 0xc83028, 0x2a2c30, 0x202020); o.hat = HAT_CAP; o.hatColor = rgb(0xc83028); break;
    case LandmarkType::Pharmacy:  wear(TOP_SHIRT, 0xf4f6f4, 0x40a070, 0x3a4048, 0x2a2a2c); break;
    case LandmarkType::Garage:    wear(TOP_POLO, 0x2f5d62, 0xf0e8d8, 0x24303a, 0x2a2018); o.shoe = SHOE_BOOT; o.hat = HAT_CAP; o.hatColor = rgb(0x2f5d62); break;
    case LandmarkType::Barber:    wear(TOP_SHIRT, 0x1c1c20, 0xf0f0f0, 0x1c1c20, 0x141414); break;
    case LandmarkType::Sneakers:  wear(TOP_HOODIE, 0x2a5ab0, 0xf0f0f0, 0x1a1a1e, 0xf2f2f2); o.shoe = SHOE_SNEAKER; o.bottom = BOT_JEANS; break;
    case LandmarkType::Hats:      wear(TOP_FLORAL, 0xe07a40, 0xf6ead0, 0xd8c8a0, 0x5a3a22); o.hat = HAT_STRAW; o.hatColor = rgb(0xdcc088); break;
    case LandmarkType::Electronics: wear(TOP_POLO, 0x1f8f88, 0x20242a, 0x24282e, 0x1a1a1c); o.shoe = SHOE_SNEAKER; break;
    case LandmarkType::Tattoo:    wear(TOP_TANK, 0x18181a, 0x404048, 0x202024, 0x141414); o.looks.ink = true; o.shoe = SHOE_BOOT; o.bottom = BOT_JEANS; break;
    default: break;
    }
    if (o.hat != HAT_NONE && (o.hairStyle == HAIR_AFRO || o.hairStyle == HAIR_CURLS || o.hairStyle == HAIR_BUN)) o.hairStyle = HAIR_BUZZ;
    return o;
}

namespace {
// Long lists show a stretch around what is picked.
constexpr int SHOP_ROWS = 9;
int shopFirst(int n, int sel) { return std::clamp(sel - SHOP_ROWS / 2, 0, std::max(0, n - SHOP_ROWS)); }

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
        if(L[i].type==LandmarkType::Safehouse && glm::length(p-L[i].pos)<2.8f) return int(i);
        if (!L[i].enterable || !L[i].pay.empty()) continue;
        if (!L[i].shop.empty() && (p.z < L[i].counter.z - 0.6f || ((int)i == heist.lm && (heist.mode != Heist::Calm || heist.act.what)))) continue; // a gas station: from the front, while somebody is serving
        vec3 d = p - L[i].counter;
        if (std::fabs(d.y) < 1.5f && d.x * d.x + d.z * d.z < 2.2f * 2.2f) return (int)i;
    }
    return -1;
}

void Game::openShop(int lm) {
    const auto& job = traffic.security.shop;
    if (job.counterJob && job.store == lm && !job.outside && job.active()) return;
    if (world.data.landmarks[lm].type!=LandmarkType::Safehouse && !clerkServes(lm)) return;
    shopOpen = lm;
    shopSel = 0;
    buildShopItems();
    // face the counter
    player.yaw = PI;
    if (audioOk) { audio.playUI(Sfx::Cash); }
}

void Game::buildShopItems() {
    shopItems.clear();
    auto takeaway = [&](const char* menu) { const auto m = cityData.places.menus.find(menu); if (m == cityData.places.menus.end()) return; for (auto& id : m->second) { int i = 0; for (auto& [k, q] : cityData.places.items) { if (k == id) shopItems.push_back({itemName(id) + " to go", "+" + std::to_string(q.buff.amount) + " " + q.buff.stat, q.price, K_TAKE, i}); i++; } } }; // into the pocket, for the wheel
    if (shopOpen < 0) return;
    const Landmark& l = world.data.landmarks[shopOpen];
    if(l.type==LandmarkType::Clothes && !city::retail.clothing)return;
    if(l.type==LandmarkType::Safehouse) {
        shopItems.push_back({"Save game","Autosave slot",0,K_HOME,0});
        shopItems.push_back({"Sleep","Advance six hours",0,K_HOME,1});
        shopItems.push_back({"Bandana",player.outfit.mask?"Remove":"Wear",0,K_HOME,2});
        shopItems.push_back({"Stash $1000","Stored $"+std::to_string(home.stash),0,K_HOME,3});
        shopItems.push_back({"Withdraw","Up to $1000",0,K_HOME,4});
        for(int b=1;b<=2;++b) {
            std::string info="Store nearest personal car";
            for(auto& a:home.bay) if(a.second==b && myCar(a.first)) info="Retrieve "+myCar(a.first)->model;
            shopItems.push_back({"Garage bay "+std::to_string(b),info,0,K_HOME,4+b});
        }
        for(auto& a:home.bought) if(a.second && a.first>=0 && a.first<int(sizeof(OUTFITS)/sizeof(OUTFITS[0])))
            shopItems.push_back({OUTFITS[a.first].name,"Wardrobe",0,K_OUTFIT,a.first});
        shopItems.push_back({"Leave","",0,K_LEAVE,0}); return;
    }
    if (l.type == electronicsCounter()) {
        if (!storeScanner)
            shopItems.push_back({"Store Scanner", "Shows empty tills on the map", 175, K_SCANNER, 0});
        if (!circuitKit)
            shopItems.push_back({"Circuit Kit", "25% faster ignition work", 325, K_CIRCUIT, 0});
        if (!traffic.security.keyCloner)
            shopItems.push_back({"Key Cloner", "Hardware / Electronics - skips keyless ignition", 850, K_CLONER, 0});
    }
    if (l.type == electronicsCounter()) {
        if (!gadgets.scanner) shopItems.push_back({"Police Scanner", "Tells you when units are sent to a robbery", 600, K_RADIO, 0});
        if (!gadgets.laser) shopItems.push_back({"Laser Sight", "Steadier shots with every gun", 450, K_LASER, 0});
        shopItems.push_back({"Alarm Jammer", gadgets.jammers >= 3 ? "you carry three, that is plenty" : "Single use: holds up a shop's alarm for 20 s (" + std::to_string(gadgets.jammers) + " carried)", 240, K_JAMMER, 0});
        if (!gadgets.tag) shopItems.push_back({"Car Tag", "Shows the last car you drove on the map", 120, K_TAG, 0});
        const int phones = HAT_PHONES | 0x1c1e22 << 8; shopItems.push_back({"Headphones", player.outfit.hat == HAT_PHONES ? "wearing" : "worn over the ears", 180, K_HAT, phones});
    }
    char buf[96];
    switch (l.type) {
    case LandmarkType::GunShop:
        if(int cost=arsenal.refillPrice(-1);cost>0)
            shopItems.push_back({"Refill All Ammo","All owned weapons",cost,K_REFILL,-1});
        for(auto stock:gunShopStock()){
            int w=stock.id;
            const auto& d=WEAPONS[w];
            std::string desc=std::string(stock.category)+" / Tier "+std::to_string(stock.tier)+" / "+d.caliber;
            if(stock.exclusive)desc+=" / Shop exclusive";
            if(!arsenal.owned[w]){shopItems.push_back({d.name,desc,d.price,K_WEAPON,w});continue;}
            shopItems.push_back({std::string("Equip ")+d.name,desc,0,K_WEAPON,w});
            if(auto cost=arsenal.refillPrice(w);cost>0){
                shopItems.push_back({"Refill Ammo",d.name,cost,K_REFILL,w});
                if(WEAPONS[w].maxReserve-arsenal.reserve[w]>=d.ammoPack)
                    shopItems.push_back({"Ammo pack",std::string(d.name)+" +"+std::to_string(d.ammoPack),d.ammoPrice,K_AMMO,w});
            }
            for(auto bit:{armory::Suppressor,armory::Extended,armory::Optic}){
                int price=arsenal.modPrice(w,bit); if(price<0)continue;
                const char* part=bit==armory::Suppressor?"Suppressor":bit==armory::Extended?"Extended Mag":d.zoom>2?"Scope":"Red Dot";
                std::string action=(arsenal.mods[w]&bit)?"Remove ":price?"Buy ":"Fit ";
                shopItems.push_back({action+part,d.name,price,K_MOD,w*8+int(bit)});
            }
        }
        shopItems.push_back({"Body armor", playerArmor >= 99.f ? "fully armored" : "absorbs most damage", 250, K_ARMOR, 0});
        break;
    case LandmarkType::Hospital:
        shopItems.push_back({"Treatment", playerHealth >= 99.f ? "you're healthy" : "restores full health", 100, K_HEAL, 100});
        break;
    case LandmarkType::Bar:
        if (shop_loot::buyer(l.name)!=shop_loot::Buyer::None) break;
        shopItems.push_back({"Cafecito", "+10 health", 5, K_DRINK, 10});
        shopItems.push_back({"Rum punch", "+25 health", 14, K_DRINK, 25});
        shopItems.push_back({"Pelican platter", "+60 health", 40, K_DRINK, 60});
        break;
    case LandmarkType::Clothes:
        for (int i = 0; i < (int)(sizeof(OUTFITS) / sizeof(OUTFITS[0])); i++) {
            bool wearing = glm::length(player.outfit.shirt - rgb(OUTFITS[i].shirt)) < 0.01f && glm::length(player.outfit.pants - rgb(OUTFITS[i].pants)) < 0.01f && player.outfit.top == OUTFITS[i].top && player.outfit.looks.pattern == OUTFITS[i].pattern;
            shopItems.push_back({OUTFITS[i].name, wearing ? "wearing" : "", OUTFITS[i].price, K_OUTFIT, i});
        }
        break;
    case LandmarkType::CarDealer:
        for (int i = 0; i < (int)(sizeof(CARS) / sizeof(CARS[0])); i++)
            if (const VehicleDef* d = vehicleLib.get(CARS[i].id)) shopItems.push_back({d->name, "delivered to the curb", CARS[i].price, K_CAR, i});
        break;
    case LandmarkType::Store:
        if(l.name.rfind("Jetstream Fitness",0)==0){
            shopItems.push_back({"Recovery session", "restores full health", 45, K_HEAL, 0});
            shopItems.push_back({"Protein shake", "+30 health", 8, K_DRINK, 30});
            break;
        }
        if(city::retail.tools && !circuitKit)shopItems.push_back({"Circuit Kit","Ignition tools",325,K_CIRCUIT,0});
        if(!city::retail.consumables)break;
        takeaway("singles"); takeaway("drinks");
        shopItems.push_back({"Sola Cola", "+10 health", 3, K_DRINK, 10});
        shopItems.push_back({"Plantain chips", "+15 health", 4, K_DRINK, 15});
        shopItems.push_back({"Hot sandwich", "+35 health", 9, K_DRINK, 35});
        break;
    case LandmarkType::Burger:
        if(!city::retail.food)break;
        takeaway("meals"); takeaway("drinks");
        shopItems.push_back({"Fries", "+15 health", 4, K_DRINK, 15});
        shopItems.push_back({"Big Wave", "+45 health", 12, K_DRINK, 45});
        shopItems.push_back({"Tsunami triple", "+80 health", 22, K_DRINK, 80});
        break;
    case LandmarkType::GasStation:
        takeaway("singles"); takeaway("drinks");
        shopItems.push_back({"Cold brew", "+10 health", 4, K_DRINK, 10});
        shopItems.push_back({"Hot sub", "+30 health", 11, K_DRINK, 30});
        shopItems.push_back({"Family bag of plantain chips", "+20 health", 7, K_DRINK, 20});
        break;
    case LandmarkType::Pharmacy:
        shopItems.push_back({"Bandages", "+40 health", 20, K_DRINK, 40});
        shopItems.push_back({"First aid kit", playerHealth >= 99.f ? "you're healthy" : "restores full health", 60, K_HEAL, 100});
        break;
    case LandmarkType::Barber:
        for (auto& p : CUTS) shopItems.push_back({p.name, player.outfit.hairStyle == p.value ? "wearing" : "", p.price, K_HAIR, p.value});
        for (auto& p : BEARDS) shopItems.push_back({p.name, "", p.price, K_BEARD, p.value});
        for (auto& p : DYES) shopItems.push_back({p.name, glm::length(player.outfit.hair - rgb((uint32_t)p.value)) < 0.01f ? "wearing" : "", p.price, K_DYE, p.value});
        break;
    case LandmarkType::Sneakers:
        for (auto& p : KICKS) shopItems.push_back({p.name, player.outfit.shoe == SHOE_SNEAKER && glm::length(player.outfit.shoes - rgb((uint32_t)p.value)) < 0.01f ? "wearing" : "", p.price, K_SHOES, p.value});
        break;
    case LandmarkType::Hats:
        for (auto& p : HATS) shopItems.push_back({p.name, player.outfit.hat == (p.value & 255) && (!(p.value & 255) || glm::length(player.outfit.hatColor - rgb((uint32_t)p.value >> 8)) < 0.01f) ? "wearing" : "", p.price, K_HAT, p.value});
        for (auto& p : GLASSES) shopItems.push_back({p.name, (player.outfit.shades ? 1 : player.outfit.looks.glasses ? 2 : 0) == p.value ? "wearing" : "", p.price, K_GLASSES, p.value});
        break;
    case LandmarkType::Tattoo:
        shopItems.push_back({"Full sleeves", player.outfit.looks.ink ? "wearing" : "both arms", 450, K_INK, 1});
        shopItems.push_back({"Laser removal", player.outfit.looks.ink ? "" : "nothing to remove", 600, K_INK, 0});
        break;
    case LandmarkType::Garage:
        if(l.garage==3 && mission.active && mission.lesson==3 && mission.stage==3 && mission.place==shopOpen) {
            Vehicle* v=carById(mission.scanId);
            if(v && !v->kept && !v->wrecked && glm::length(v->position()-l.counter)<35.f)
                shopItems.push_back({"Register "+v->stock().name,"Clear tracker and keep the car",std::max(250,carPrice(v->stock().id)/10),K_PAPERS,0});
        }
        for (int i = 0; i < (int)myCars.size(); i++) shopItems.push_back({vehicleLib.get(myCars[i].model)->name, myCars[i].wrecked ? "a write-off: rebuilt from the ground up" : "bring it to the bay", myCars[i].wrecked ? 100 + carPrice(myCars[i].model) / 10 : 0, K_FETCH, i});
        if (myCars.empty()) shopItems.push_back({"No cars of yours yet", "drive one in and spend something on it", 0, K_FETCH, -1});
        break;
    default: break;
    }
    if (auto buyer=shop_loot::buyer(l.name); buyer!=shop_loot::Buyer::None) {
        const int offer = fenceBag.quote(buyer);
        shopItems.push_back(ShopItem{offer > 0 ? "Sell stolen goods for $" + std::to_string(offer) : "Fence - no goods",
            offer > 0 ? buyer==shop_loot::Buyer::Watch ? "Jewelry and watches +25% of face" : buyer==shop_loot::Buyer::Pawn ? "Electronics +25% of face" : buyer==shop_loot::Buyer::Port ? "Cargo +25% of face" : "Sell all bagged valuables" : "Bring stolen merchandise here", 0, K_FENCE, offer});
        if (marked > 0) { const int pays = shop_loot::wash(marked,buyer,markedRate()); shopItems.push_back(ShopItem{"Change $" + std::to_string(marked) + " in marked bills for $" + std::to_string(pays), "Clean money, less the fence's share", 0, K_MARKED, pays}); }
    }
    shopItems.push_back({"Leave", "", 0, K_LEAVE, 0});
    shopSel = std::min(shopSel, (int)shopItems.size() - 1);
}

void Game::shopBuy(int i) {
    if (shopOpen<0 || shopOpen>=int(world.data.landmarks.size()) || i < 0 || i >= (int)shopItems.size()) return;
    const ShopItem it = shopItems[i];
    if(it.kind==K_REFILL || it.kind==K_MOD){
        int cost=it.kind==K_REFILL?arsenal.refillPrice(it.arg):arsenal.modPrice(it.arg/8,it.arg%8);
        if(cost<0 || cost!=it.price){buildShopItems();return;}
        if(money<cost){showToast("Not enough cash",1.5f);return;}
        bool ok=it.kind==K_REFILL?arsenal.refill(it.arg,money):arsenal.toggle(it.arg/8,it.arg%8,money);
        if(!ok){showToast("Finish reloading or make room in reserve",2.f);return;}
        showToast(it.kind==K_REFILL?"Ammo refilled":"Attachment updated",1.5f);
        saveProgress();buildShopItems();return;
    }
    if(it.kind==K_WEAPON && arsenal.owned[it.arg]){
        arsenal.equip(it.arg,false);showToast(WEAPONS[it.arg].name,1.5f);saveProgress();return;
    }
    if(it.kind==K_HOME) {
        auto why=whySaveNot(); if(!why.empty()){showToast(why,2.f);return;}
        if(it.arg==1) hour=std::fmod(hour+6.f,24.f);
        if(it.arg==2) player.outfit.mask=!player.outfit.mask;
        if(it.arg==3) {
            if(money<1000 || home.stash>1999999000){showToast("Cannot deposit",2.f);return;}
            money-=1000; home.stash+=1000;
        }
        if(it.arg==4) {
            int amount=std::min(1000,std::min(home.stash,std::max(0,2000000000-money)));
            money+=amount; home.stash-=amount;
        }
        if(it.arg>=5) {
            int b=it.arg-4;
            const auto& l=world.data.landmarks[shopOpen];
            MyCar* saved=nullptr;
            for(auto& a:home.bay) if(a.second==b && myCar(a.first)) saved=myCar(a.first);
            if(saved) {
                vec3 at=l.pos; float yaw=0;
                if(l.spots.size()>=2) at=l.spots[b-1];
                else {
                    float best=100;
                    for(auto& p:world.data.parking) {
                        float d=glm::length(l.pos-p.pos);
                        if(d<best && d>3){at=p.pos; yaw=p.yaw;best=d;}
                    }
                    if(best==100){showToast("No nearby parking",2.f);return;}
                }
                for(auto& v:vehicles) if(v.v->kept!=saved->id && glm::length(v.v->position()-at)<3.f) {
                    showToast("Bay blocked",2.f);return;
                }
                if(!liveCar(saved->id) && !saved->wrecked && !bringCar(*saved,at,yaw)) return;
                home.bay.erase(saved->id);
            } else {
                Vehicle* close=nullptr; float best=35;
                for(auto& v:vehicles) if(v.v->kept && !v.v->wrecked && !v.mission && v.v->speed()<.5f) {
                    float d=glm::length(v.v->position()-l.pos);
                    if(d<best){best=d;close=v.v.get();}
                }
                if(!close){showToast("Park your personal car nearby",2.f);return;}
                noteCar(*close); home.bay[close->kept]=b; eraseVehicle(close);
            }
        }
        bool ok=saveProgress(); buildShopItems(); showToast(ok?"Saved":"Save failed",2.f);return;
    }
    if (it.kind == K_LEAVE) { shopOpen = -1; return; }
    const auto buyer=shop_loot::buyer(world.data.landmarks[shopOpen].name);
    if ((it.kind==K_FENCE || it.kind==K_MARKED) && wantedStars > (buyer==shop_loot::Buyer::Storage ? 1 : 0)) {
        showToast("Lose the police before trading here",2.f); return;
    }
    if(it.kind==K_PAPERS) {
        Vehicle* v=carById(mission.scanId);
        if(!mission.active || mission.lesson!=3 || mission.stage!=3 || mission.place!=shopOpen || !v ||
           v->wrecked || v->kept || myCars.size()>=12 || wantedStars || money<it.price ||
           glm::length(v->position()-world.data.landmarks[shopOpen].counter)>=35.f) {
            showToast("Check the car, cash, police heat and garage space",3.f); return;
        }
        money-=it.price; traffic.security.strip(mission.scanId); noteCar(*v); finishHotWheels(mission.scanId);
        showToast("Registered and saved",2.f); shopOpen=-1; saveProgress(); return;
    }
    if (it.kind == K_FENCE) {
        auto& goods = fenceBag;
        if (it.arg > 0 && goods.quote(buyer) == it.arg && goods.sell(money,it.arg,buyer)) {
            if(mission.active && (mission.lesson==2 || (mission.score && mission.stage==5))) mission.soldGoods=true;
            if (audioOk) audio.playUI(Sfx::Cash);
            showToast("Merchandise sold for $" + std::to_string(it.arg), 2.5f);
            saveProgress();
        } else showToast("No goods at that price", 1.5f);
        buildShopItems();
        return;
    }
    if (it.kind == K_MARKED) {
        if (marked>0 && it.arg>0 && money<=2147483647-it.arg && it.arg==shop_loot::wash(marked,buyer,markedRate())) {
            if(mission.active && (mission.lesson==2 || (mission.score && mission.stage==5))) mission.washed=true;
            money += it.arg; marked = 0; if (audioOk) audio.playUI(Sfx::Cash); showToast("Clean: $" + std::to_string(it.arg), 2.5f); saveProgress(); }
        buildShopItems(); return;
    }
    // things that would be wasted
    if (it.kind == K_ARMOR && playerArmor >= 99.f) { showToast("You're already wearing armor", 1.5f); return; }
    if ((it.kind == K_HEAL || it.kind == K_DRINK) && playerHealth >= 99.f && it.kind == K_HEAL) { showToast("You don't need treatment", 1.5f); return; }
    if (it.kind == K_FETCH && it.arg < 0) return;
    if (it.note == "wearing" || it.note == "nothing to remove") return;
    if (it.kind == K_JAMMER && gadgets.jammers >= 3) return;
    if (money < it.price) { showToast("Not enough cash", 1.5f); input->rumble(0.2f, 0.1f, 120); return; }
    money -= it.price;
    const Landmark& l = world.data.landmarks[shopOpen];
    switch (it.kind) {
    case K_CIRCUIT: circuitKit = true; break;
    case K_SCANNER: storeScanner = true; break;
    case K_CLONER: traffic.security.keyCloner = true; break;
    case K_LASER: gadgets.laser = true; showToast("Laser sight fitted", 1.5f); break;
    case K_RADIO: gadgets.scanner = true; showToast("Scanner on: listening", 1.5f); break;
    case K_TAG: gadgets.tag = true; showToast("Your last car now shows on the map", 2.f); break;
    case K_JAMMER: gadgets.jammers++; showToast("Used by itself at your next robbery", 2.f); break;
    case K_WEAPON: {
        const WeaponDef& d = WEAPONS[it.arg];
        arsenal.give(it.arg, d.slot==armory::Slot::Throwable?d.ammoPack:d.mag*3);
        arsenal.select(it.arg);
        showToast(std::string("Bought ") + d.name, 2.f);
        break;
    }
    case K_AMMO: arsenal.give(it.arg, WEAPONS[it.arg].ammoPack); showToast("Ammo bought", 1.5f); break;
    case K_TAKE: { int i = 0; for (auto& [id, q] : cityData.places.items) if (i++ == it.arg) { hood.bag[id]++; if (hood.quick[0].empty()) hood.quick[0] = id; else if (hood.quick[0] != id && hood.quick[1].empty()) hood.quick[1] = id; showToast(itemName(id) + " in your pocket: " + std::to_string(hood.bag[id]), 1.6f); } break; }
    case K_ARMOR: playerArmor = 100; closet.armor = 0; showToast("Armor on", 1.5f); break;
    case K_HEAL: playerHealth = 100; showToast("Patched up", 1.5f); break;
    case K_DRINK: playerHealth = std::min(100.f, playerHealth + it.arg); showToast("Refreshing", 1.2f); break;
    case K_OUTFIT: {
        home.bought[it.arg]=true;
        const OutfitDef& o = OUTFITS[it.arg];
        player.outfit.shirt = rgb(o.shirt); player.outfit.pants = rgb(o.pants); player.outfit.shoes = rgb(o.shoes);
        player.outfit.shirt2 = rgb(o.shirt2); player.outfit.top = o.top; player.outfit.bottom = o.bottom; player.outfit.shoe = o.shoe;
        player.outfit.looks.pattern = o.pattern; player.outfit.looks.loose = o.loose; player.outfit.looks.patSize = 0.045f;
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
        if (myCars.size() < 12) { noteCar(*spawnVehicle(*d, out + vec3(0, 0.15f, 0), PI * 0.5f, col, -1)); myCars.back().bought = true; } else spawnVehicle(*d, out + vec3(0, 0.15f, 0), PI * 0.5f, col, -1);
        showToast(std::string("Your ") + d->name + " is waiting outside", 3.f);
        break;
    }
    case K_HAIR: player.outfit.hairStyle = (uint8_t)it.arg; showToast("Fresh cut", 1.5f); break;
    case K_BEARD: player.outfit.beard = it.arg < 0 ? 0.f : 0.95f; player.outfit.looks.beard = (uint8_t)std::max(it.arg, 0); showToast(it.arg < 0 ? "Clean shaven" : "Looking sharp", 1.5f); break;
    case K_DYE: player.outfit.hair = rgb((uint32_t)it.arg); showToast("New color", 1.5f); break;
    case K_SHOES: player.outfit.shoe = SHOE_SNEAKER; player.outfit.shoes = rgb((uint32_t)it.arg); showToast("Fresh pair", 1.5f); break;
    case K_HAT: player.outfit.hat = (uint8_t)(it.arg & 255); player.outfit.hatColor = it.arg & 255 ? rgb((uint32_t)it.arg >> 8) : rgb(0x121214); showToast(it.arg & 255 ? it.label : "Hat off", 1.5f); break;
    case K_GLASSES: player.outfit.shades = it.arg == 1; player.outfit.looks.glasses = it.arg == 2; showToast(it.label, 1.5f); break;
    case K_INK: player.outfit.looks.ink = it.arg != 0; showToast(it.arg ? "Inked" : "Clean skin again", 1.5f); break;
    case K_FETCH: fetchCar(it.arg); if (audioOk) audio.playUI(Sfx::Cash); saveProgress(); return;
    default: break;
    }
    if (audioOk) audio.playUI(Sfx::Cash);
    saveProgress();
    buildShopItems();
}

// Shop menu input. Returns true while the menu is open (the caller then strips movement / combat input).
bool Game::updateShop() {
    Actions& a = input->a;
    // Context actions run before the normal seat transfer, on every input device.
    auto& sec = traffic.security;
    auto& lock = sec.attempt;
    sec.pending = false;
    using Stage = theft::theftStage;
    const auto id = current ? current->bodyId().GetIndexAndSequenceNumber() : 0u;
    if (current) {
        if (!lock.active && sec.locked(id)) {
            lock.begin(id, theft::Level::Locked, carPrice(current->def.id) >= 14000);
            lock.stage = Stage::Hotwire;
        }
    }
    if (lock.active && lock.stage == Stage::Hotwire) {
        if (!current || lock.id != id || wastedTimer >= 0 || bustedTimer >= 0) lock.cancel();
        else {
            if (!sec.locked(id)) sec.ignitionLocks.push_back(id);
            bool seated = transfer.remaining <= 0;
            if (seated && a.enterExitPressed) {
                lock.cancel(); a.enterExitPressed = true;
            } else if (!showMap && !paused) lock.cabin(seated && !(lock.premium && sec.keyCloner) ? frameDt * workHands(frameDt, true, lock.premium) * (circuitKit ? 1.25f : 1.f) : frameDt, seated, sec.keyCloner);
            if (lock.stage == Stage::Done) {
                if(mission.active && mission.lesson==3 && mission.scanId==id && mission.stage==2) mission.stage=3;
                sec.unlock(id); hands = {}; engineDelay = 0.8f;
                if (audioOk) { if (current->def.motor > 0) audio.play(Sfx::Chime, current->position(), 0.6f, 1.25f); else audio.play(Sfx::CarStart, current->position(), 1.f, ENGINE_VOICES[current->def.engine].starter); }
            }
            else { a.throttle = a.brake = a.steer = 0; a.handbrake = true; a.move = vec2(0); engineDelay = 0.5f; }
        }
    } else if (lock.active || a.enterExitPressed) {
        bool can = !current && !opts.bot && shopOpen < 0 && !showMap && !garage.open &&
                   wastedTimer < 0 && bustedTimer < 0 && transfer.remaining <= 0 && counterNear(player.position()) < 0;
        Vehicle* target = can ? nearestEnterable(4.5f) : nullptr;
        if (lock.active) {
            Vehicle* car = can ? carById(lock.id) : nullptr;
            const bool same = car && glm::length(car->position() - player.position()) < 6.f && car->speed() < 1.f;
            // A and D work the lock; anything else that moves the feet leaves it
            const bool keys = LOCK_GAME && lock.stage == Stage::SlimJim && input->lastDevice == InputDevice::KeyboardMouse;
            const bool still = (keys ? std::abs(a.move.y) : glm::length(a.move)) < 0.15f && !a.jumpPressed && !a.aim;
            float share = 0;
            if (same && still && lock.stage != Stage::Door && stepToDoor(frameDt, *car)) share = lock.loud ? 1.f : workHands(frameDt, false, lock.premium);
            sec.pending = lock.door(frameDt * share, a.enterExitPressed, a.firePressed, same && still);
            sec.quiet = !lock.loud;
            if (sec.pending && mission.active && mission.lesson==3 && mission.scanId==lock.id) mission.stage=2;
            if (sec.pending && lock.loud) smashDoorGlass(*car);
            if (!lock.active) { doorWalk = {}; hands = {}; }
            a.enterExitPressed = sec.pending;
            a.firePressed = a.fire = false;
        } else if (target && !target->kept && !target->occupied && !target->wrecked) {
            for (auto& e : vehicles) if (e.v.get() == target) {
                bool job = mission.active && mission.type == MissionType::Steal && mission.stage == 1 && mission.car == target;
                uint32_t car = target->bodyId().GetIndexAndSequenceNumber();
                if (sec.locked(car) || sec.tracked(car) || (!job && (e.slot < 0 || e.police || e.mission || e.ai || e.stolen))) break;
                bool premium = carPrice(target->def.id) >= 14000;
                auto tier = job ? theft::Level::Tracker : theft::level(e.slot, premium);
                if (tier != theft::Level::Open) {
                    lock.begin(car, tier, premium); doorWalk = {}; hands = {};
                    a.enterExitPressed = false;
                }
                break;
            }
        }
    }
    if (traffic.autoDrive.active) {
        if (!current || !nav.picked || racing() || rollOut.car || garage.open || transfer.remaining > 0 || a.enterExitPressed || lock.active || wastedTimer >= 0 || bustedTimer >= 0)
            traffic.autoDrive.stop("Unavailable");
        else traffic.pilot(*current, trafficBodies, frameDt, aiRng, nav.path, nav.at, wantedStars,
                           a.throttle, a.brake, a.steer, a.handbrake);
        if (!traffic.autoDrive.active) showToast("Auto Drive - " + traffic.autoDrive.reason, 1.5f);
    }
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
        const int first = shopFirst(N, shopSel), rows = std::min(N, SHOP_ROWS);
        if (a.pointerPos.x > x0 && a.pointerPos.x < x0 + w && a.pointerPos.y > y0 + rows * 64 * s && a.pointerPos.y < y0 + rows * 64 * s + 60 * s && N > SHOP_ROWS) shopSel = first + SHOP_ROWS >= N ? 0 : std::min(N - 1, first + SHOP_ROWS + SHOP_ROWS / 2); // the line under the list: further down
        else for (int i = first; i < first + rows; i++) {
            float y = y0 + (i - first) * 64 * s;
            if (a.pointerPos.x > x0 && a.pointerPos.x < x0 + w && a.pointerPos.y > y - 10 * s && a.pointerPos.y < y + 50 * s) { shopSel = i; shopBuy(i); }
        }
    }
    if (close) shopOpen = -1;
    // the menu owns these this frame
    a.move = vec2(0); a.sprint = false; a.jumpPressed = false; a.fire = false; a.aim = false; a.firePressed = false;
    a.weaponNext = a.weaponPrev = a.reloadPressed = a.coverPressed = false; a.weaponSlot = -1;
    a.enterExitPressed = false; a.pausePressed = false; a.mapPressed = false; a.cameraPressed = false;
    return true;
}

void Game::renderClerks() {
    vec3 c(cam.pos);
    for (auto& l : world.data.landmarks) {
        if (!l.enterable || !l.shop.empty() || !l.pay.empty() || glm::length(l.clerk - c) > 90.f) continue; // gas stations have somebody real
        if (counter.lm >= 0 && &l == &world.data.landmarks[counter.lm]) continue;         // and so has the shop he is at (game_counter.cpp)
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

const char* Game::robberyLabel(int index) const {
    const auto& l = world.data.landmarks[index];
    if (!l.pay.empty()) { auto it = shopRest.find(index); return it != shopRest.end() && it->second > 0 ? "Cleaned out" : "Robbable"; }
    if (!l.shop.empty()) {
        auto it = shopRest.find(index);
        bool empty = index == heist.lm ? (!heist.fresh || heist.till <= 0)
                                      : (it != shopRest.end() && it->second > 0);
        return empty ? "Till empty" : "Robbable";
    }
    if (!counterTarget(l)) return nullptr;
    const auto& rest = traffic.security.storeRestock;
    return index < int(rest.size()) && gameTime < rest[index] ? "Restocking" : "Robbable";
}

// A green $ on a place's mark on the map: it can be robbed. With the store scanner, a grey one says there is nothing in the till just now.
void Game::robMark(int index, float x, float y, float r) const {
    const char* label = robberyLabel(index); if (!label) return;
    const bool full = !storeScanner || std::string(label) == "Robbable";
    ui::circle(x, y, r + 1.5f * ui::scale(), vec4(0, 0, 0, 0.9f)); ui::circle(x, y, r, full ? vec4(0.20f, 0.85f, 0.42f, 1) : vec4(0.45f, 0.47f, 0.5f, 1));
    ui::text(x, y - r * 0.62f, "$", r * 1.35f, vec4(0.02f, 0.10f, 0.05f, 1), 1, false);
}

void Game::drawShopPrompt(float W, float H, float s) {
    if (current || shopOpen >= 0 || wastedTimer >= 0) return;
    int i = counterNear(player.position());
    const auto& job = traffic.security.shop;
    if (job.counterJob && job.store == i && !job.outside && job.active()) return;
    if (i < 0 || (world.data.landmarks[i].type!=LandmarkType::Safehouse && !clerkServes(i))) return;
    const Landmark& l = world.data.landmarks[i];
    const char* verb = shop_loot::buyer(l.name)!=shop_loot::Buyer::None ? "meet the fence" : l.type == LandmarkType::Safehouse ? "go inside" : l.type == LandmarkType::Hospital ? "get treated" : l.type == LandmarkType::Garage ? "fetch a car" : (l.type == LandmarkType::Bar || l.type == LandmarkType::Burger ? "order" : l.type == LandmarkType::Barber ? "get a cut" : l.type == LandmarkType::Tattoo ? "get inked" : "shop");
    std::string msg = std::string("Press ") + buttonName("enter") + " to " + verb;
    if (input->lastDevice == InputDevice::Touch) msg = std::string("Tap ENTER to ") + verb;
    if (const char* label = robberyLabel(i)) {
        if (std::string(label) != "Robbable") msg += std::string(" / ") + label;
        else if (counterTarget(l) && ((mission.active && !mission.lesson) || wantedStars || traffic.security.shop.active()))
            msg += " / Robbery unavailable";
        else msg += ", or aim a gun to rob it";
    }
    float font = 22*s;
    font *= std::min(1.f, W*.76f/std::max(1.f,ui::textWidth(msg.c_str(),font)));
    float tw = ui::textWidth(msg.c_str(), font);
    ui::rect(W * 0.5f - tw * 0.5f - 18 * s, H * 0.7f - 12 * s, tw + 36 * s, 46 * s, vec4(0, 0, 0, 0.5f));
    ui::text(W * 0.5f, H * 0.7f, msg.c_str(), font, vec4(1, 1, 1, 1), 1);
}

void Game::drawShop(float W, float H, float s) {
    if (shopOpen < 0) {
        auto& sec = traffic.security;
        auto& lock = sec.attempt;
        if (garage.open || showMap || lock.active || sec.devices.empty()) return;
        std::string label;
        float bar = 0;
        if (current) {
            for (auto& d : sec.devices) if (d.id == current->bodyId().GetIndexAndSequenceNumber()) {
                if (d.pulses) {
                    if (d.tracker() == theft::Tracker::Advanced && carCard.inCar >= 7.f && d.progress <= 0) {}
                    else if (d.tracker() == theft::Tracker::Advanced) {
                        label = "Advanced tracker - keep above 22 mph to avoid police ping";
                        bar = d.progress / 5.f;
                    } else if (carCard.inCar < 7.f) label = "Standard tracker - register or visit Low Tide"; // after that it is on the car's card
                } else if (d.alarm > 0) label = "Car alarm";
            }
        }
        if (label.empty()) return;
        float x = W * 0.5f, y = H * 0.59f, half = ui::textWidth(label.c_str(), 22*s)*0.5f + 16*s;
        ui::rect(x-half,y-10*s,2*half,46*s,vec4(0,0,0,0.8f));
        vec4 color = vec4(1,0.78f,0.3f,1);
        ui::text(x,y,label.c_str(),22*s,color,1);
        if (bar>0) ui::rect(x-half,y+30*s,2*half*bar,5*s,color);
        return;
    }
    const Landmark& l = world.data.landmarks[shopOpen];
    const int total = (int)shopItems.size(), first = shopFirst(total, shopSel), N = std::min(total, SHOP_ROWS);
    float x0 = 60 * s, w = 620 * s, top = H * 0.22f;
    ui::rect(x0 - 20 * s, top - 20 * s, w + 40 * s, 130 * s + N * 64 * s + 70 * s, vec4(0.02f, 0.02f, 0.05f, 0.78f));
    ui::rect(x0 - 20 * s, top - 20 * s, w + 40 * s, 6 * s, vec4(l.color, 1));
    std::string title = l.name.substr(0, l.name.find(',')); // without the district
    if (l.type == electronicsCounter()) title += " / Electronics";
    float ts = 36 * s; ts *= std::min(1.f, (w - 170 * s) / ui::textWidth(title.c_str(), ts));
    ui::text(x0, top, title.c_str(), ts, vec4(1, 1, 1, 1));
    char buf[64];
    snprintf(buf, sizeof(buf), "$%d", money);
    ui::text(x0 + w, top + 4 * s, buf, 30 * s, vec4(0.45f, 1, 0.5f, 1), 2);
    float y0 = top + 110 * s;
    for (int i = first; i < first + N; i++) {
        const ShopItem& it = shopItems[i];
        float y = y0 + (i - first) * 64 * s;
        bool sel = i == shopSel;
        bool afford = it.price <= money;
        if (sel) ui::rect(x0 - 10 * s, y - 10 * s, w + 20 * s, 60 * s, vec4(l.color * 0.6f, 0.45f));
        vec4 col = afford ? vec4(1, 1, 1, sel ? 1.f : 0.85f) : vec4(0.6f, 0.6f, 0.62f, 0.8f);
        ui::text(x0 + 6 * s, it.note.empty() ? y + 6 * s : y - 5 * s, it.label.c_str(), 24 * s, col);
        if (!it.note.empty()) ui::text(x0 + 6 * s, y + 29 * s, it.note.c_str(), 15 * s, vec4(0.7f, 0.72f, 0.8f, 0.85f));
        if (it.kind != K_LEAVE && it.price > 0) {
            snprintf(buf, sizeof(buf), "$%d", it.price);
            ui::text(x0 + w - 6 * s, y + 4 * s, buf, 24 * s, afford ? vec4(0.45f, 1, 0.5f, 1) : vec4(1, 0.4f, 0.4f, 0.9f), 2);
        }
    }
    const char* hint = "Enter buy   Esc leave";
    if (input->lastDevice == InputDevice::Gamepad) {
        bool ps = input->gamepadName.find("DualSense") != std::string::npos || input->gamepadName.find("PS") != std::string::npos;
        hint = ps ? "Cross buy   Circle leave" : "A buy   B leave";
    } else if (input->lastDevice == InputDevice::Touch) hint = total > N ? "Tap an item to buy, or here for more" : "Tap an item to buy";
    if (shopSel >= 0 && shopSel < total) { // the card of the gun that is chosen: what it does, and what the fittings on it change
        const ShopItem& it = shopItems[shopSel]; const int g = it.kind == K_WEAPON || it.kind == K_AMMO ? it.arg : it.kind == K_MOD ? it.arg / 8 : it.kind == K_REFILL ? it.arg : -1;
        if (g > 0 && g < W_COUNT) {
            const WeaponDef& d = WEAPONS[g]; const WeaponDef& h = WEAPONS[arsenal.current]; const float cw = 430 * s, cx = std::min(x0 + w + 44 * s, W - cw - 24 * s), cy = top - 20 * s; const bool beside = cx > x0 + w + 20 * s; const bool same = g == arsenal.current || arsenal.current == W_FIST;
            if (beside) {
                unsigned mods = arsenal.mods[g]; if (it.kind == K_MOD) mods ^= (unsigned)(it.arg % 8); // as it would be
                auto damage = [](const WeaponDef& q) { return std::sqrt(saturate(q.damage * q.pellets / 420.f)); }; auto reach = [](const WeaponDef& q) { return std::sqrt(saturate(q.range / 550.f)); };
                ui::rect(cx, cy, cw, 372 * s, vec4(0.02f, 0.02f, 0.05f, 0.82f)); ui::rect(cx, cy, cw, 6 * s, vec4(l.color, 1)); float ns = 27 * s; ns *= std::min(1.f, (cw - 40 * s) / ui::textWidth(d.name, ns)); ui::text(cx + 20 * s, cy + 24 * s, d.name, ns, vec4(1));
                std::string sub = std::string(d.caliber) + (d.mag > 1 ? "   " + std::to_string(mods & armory::Extended ? d.extended : d.mag) + " rounds" : "") + (d.automatic ? "   automatic" : ""); ui::text(cx + 20 * s, cy + 60 * s, sub.c_str(), 16 * s, vec4(0.7f, 0.72f, 0.8f, 0.9f));
                struct Bar { const char* name; float v, was; }; const Bar B[4] = {{"Damage", damage(d), damage(h)}, {"Accuracy", saturate(d.accuracy / 100.f), saturate(h.accuracy / 100.f)}, {"Handling", saturate(d.handling / 100.f), saturate(h.handling / 100.f)}, {"Range", reach(d), reach(h)}};
                for (int k = 0; k < 4; k++) { const float y = cy + 98 * s + k * 52 * s, bw = cw - 40 * s; ui::text(cx + 20 * s, y, B[k].name, 18 * s, vec4(0.92f, 0.93f, 0.96f, 1)); ui::rect(cx + 20 * s, y + 25 * s, bw, 9 * s, vec4(1, 1, 1, 0.13f)); ui::rect(cx + 20 * s, y + 25 * s, bw * B[k].v, 9 * s, vec4(l.color, 1)); if (!same) { const float a = bw * B[k].was; ui::rect(cx + 19 * s + a, y + 21 * s, 3 * s, 17 * s, vec4(1, 1, 1, 0.9f)); } }
                ui::text(cx + 20 * s, cy + 312 * s, same ? "" : (std::string("White mark: ") + h.name).c_str(), 14 * s, vec4(0.75f, 0.76f, 0.84f, 0.85f)); std::string fit; if (mods & armory::Suppressor) fit += "Suppressor  "; if (mods & armory::Extended) fit += "Extended mag  "; if (mods & armory::Optic) fit += d.zoom > 2 ? "Scope" : "Red dot"; ui::text(cx + 20 * s, cy + 338 * s, fit.c_str(), 16 * s, vec4(1, 0.78f, 0.4f, 1));
            }
        }
    }
    if (total > N) { snprintf(buf, sizeof(buf), "%d-%d of %d", first + 1, first + N, total); ui::text(x0 + w, y0 + N * 64 * s + 14 * s, buf, 18 * s, vec4(0.75f, 0.75f, 0.85f, 0.9f), 2); }
    ui::text(x0, y0 + N * 64 * s + 14 * s, hint, 18 * s, vec4(0.75f, 0.75f, 0.85f, 0.9f));
}
