#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

bool loadGameFile(const char*, std::string&);

namespace garage_catalog {
struct Shop {
    std::string name, description;
    std::vector<std::string> pages;
    float priceFactor;
    bool stripsTrackers, buysHot;
    int trackerPrice;
    float hotRate;
    bool allows(const char* page) const {
        return page && std::find(pages.begin(), pages.end(), page) != pages.end();
    }
    int price(int base) const {
        return base <= 0 ? 0 : std::max(1, int(std::lround(base * priceFactor)));
    }
    // An undocumented car is worth less than a legitimate resale, even pristine.
    int hotPrice(int stockPrice, float condition01) const {
        if (!buysHot || stockPrice <= 0 || !std::isfinite(condition01)) return 0;
        float condition = std::clamp(condition01, 0.f, 1.f);
        return int(stockPrice * hotRate * (0.25f + 0.75f * condition) / 10.f) * 10;
    }
};
using Catalog = std::array<Shop,4>;
inline Catalog defaults() {
    return {{
        {"Fresh Coat Auto","Repairs, resprays and everyday upgrades",
         {"ROOT","PAINT","FINISH","STRIPES","STRIPE_COLOUR","WHEELS","RIMS","TINT","INTERIOR","SEATS","HIDE","SEAT_COLOUR","INSERTS","STITCHING","TRIMS","ENGINE","TURBO","BRAKES","TYRES","PROFILE","SPRINGS"},1.f,false,false,0,0},
        {"Apex Motorworks","Performance upgrades and untracked sports or exotic cars",
         {"ROOT","ENGINE","TURBO","BRAKES","TYRES","PROFILE","SPRINGS","WHEELS","SPOILERS"},0.85f,false,true,0,0.18f},
        {"Afterglow Customs","Paint, interiors, spoilers and underglow",
         {"ROOT","PAINT","FINISH","STRIPES","STRIPE_COLOUR","WHEELS","RIMS","TINT","SPOILERS","UNDERGLOW","INTERIOR","SEATS","HIDE","SEAT_COLOUR","INSERTS","STITCHING","TRIMS","ENGINE","TURBO","BRAKES","TYRES","PROFILE","SPRINGS"},0.9f,false,false,0,0},
        {"Low Tide Salvage","Tracker removal and cash for untracked everyday cars",
         {"ROOT","PAINT","TINT"},1.15f,true,true,150,0.12f}
    }};
}

inline Catalog parse(const std::string& text) {
    auto shops = defaults();
    const auto rows = nlohmann::json::parse(text,nullptr,false);
    if (!rows.is_array()) return shops;
    for (const auto& row : rows) {
        if (!row.is_object() || !row.contains("kind") || !row["kind"].is_number_integer()) continue;
        double kind = row["kind"].get<double>();
        if (kind < 0 || kind >= shops.size()) continue;
        auto& shop = shops[static_cast<size_t>(kind)];
        auto number = [&](const char* key, float fallback, float lo, float hi) {
            if (!row.contains(key) || !row[key].is_number()) return fallback;
            float v = row[key].get<float>();
            return v >= lo && v <= hi ? v : fallback;
        };
        auto label = [&](const char* key, std::string& dest) {
            if (row.contains(key) && row[key].is_string() && !row[key].get_ref<const std::string&>().empty())
                dest = row[key].get<std::string>();
        };
        label("name",shop.name);
        label("description",shop.description);
        shop.priceFactor = number("priceFactor",shop.priceFactor,0.25f,3.f);
        shop.trackerPrice = int(number("trackerPrice",float(shop.trackerPrice),0,10000));
        shop.hotRate = number("hotRate",shop.hotRate,0,0.4f);
        if (row.contains("stripsTrackers") && row["stripsTrackers"].is_boolean()) shop.stripsTrackers = row["stripsTrackers"].get<bool>();
        if (row.contains("buysHot") && row["buysHot"].is_boolean()) shop.buysHot = row["buysHot"].get<bool>();
        if (row.contains("pages") && row["pages"].is_array()) {
            std::vector<std::string> pages{"ROOT"};
            for (const auto& p : row["pages"]) if (p.is_string() && p != "ROOT") pages.push_back(p.get<std::string>());
            if (pages.size() > 1) shop.pages = std::move(pages);
        }
    }
    return shops;
}
inline const Shop& get(int kind) {
    static const Catalog shops = [] {
        std::string data;
        return loadGameFile("data/garages.json",data) ? parse(data) : defaults();
    }();
    return shops[kind >= 0 && kind < int(shops.size()) ? kind : 0];
}
}
