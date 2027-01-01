// The police radio as one hears it. What is said, when, and by whose dispatcher is GPT's queue (dispatch_radio.h); here the lines are
// put together and played one after the other. An agency's recordings lie in a folder of their own, data/sounds/dispatch/<agency>, and
// a line is made from that one only. As long as there are none the set clicks and the line can be read.
#include "game/game.h"
#include "builder/streets.h"

static const char* agencyName(const std::string& a) { return a == "port_authority" ? "Port Authority" : a == "county_sheriff" ? "County Sheriff" : a == "keys_sheriff" ? "Keys Sheriff" : "Solace PD"; }

void Game::updateDispatch(float dt) {
    Line& L = radioLine; if (!streetNames) return;
    if (!policeRadio.playing()) L.on = false; // arrested, dead, or a new game: cut off
    auto begin = [&](const std::string& text, std::vector<std::string> words) {
        const std::string bank = "dispatch/" + L.call.agency + "/"; for (auto& w : words) w = bank + w;
        const float secs = audio.dispatch(words, 1.f); L.left = secs > 0 ? secs : 1.1f + 0.052f * text.size(); L.on = true; speech = std::string(agencyName(L.call.agency)) + " radio: " + text; speechTimer = L.left + 0.2f; L.count++; LOGI("radio [%s] %s", L.call.agency.c_str(), text.c_str()); };
    auto street = [&]() -> const builder::Street* { auto it = streetNames->names.find(L.call.street_id); return L.call.street_id.empty() || it == streetNames->names.end() ? nullptr : &it->second; };
    auto clip = [&](const builder::Street* s) { return "streets/" + (s->tts_clip_id.empty() ? s->id + "_custom" : s->tts_clip_id); };
    if (L.on) { if ((L.left -= dt) <= 0) { L.on = false; policeRadio.lineEnded(); } return; }
    if (policeRadio.state() == dispatch::Radio::Phase::Pause) {
        if (!policeRadio.replyDue(dt)) return; const int k = L.count % 3; static const char* OK[3] = {"Copy. Units responding.", "Ten-four, units on the way.", "Received. All units advised."};
        if (L.call.cue == dispatch::Cue::BreakOff) begin("Copy. Return to patrol.", {"reply_break"}); else if (L.call.cue == dispatch::Cue::Lost) begin("Copy. Holding the perimeter.", {"reply_lost"}); else begin(OK[k], {"reply_" + std::to_string(k + 1)}); return; }
    const dispatch::Call* c = beginDispatch(); if (!c) return; L.call = *c; const auto* s = street(); const std::string on = s ? " on " + s->display_name : "";
    const Vehicle* car = current; const vec3 v = car ? car->velocity() : vec3(0); const char* way = !car || glm::length(v) < 4.f ? nullptr : std::fabs(v.x) > std::fabs(v.z) ? v.x > 0 ? "eastbound" : "westbound" : v.z > 0 ? "southbound" : "northbound"; std::vector<std::string> w; auto place = [&] {
        if(!s)return;
#ifdef __ANDROID__
        // Location clips are deliberately bounded on mobile. Subtitles keep the street.
        auto token=s->id.starts_with("psia")?std::string("airport"):s->district_id;
        if(token.empty()){
            auto p=playerTargetPos();
            token="d"+std::to_string(int(world.data.districtAt(p.x,p.z)));
        }
        w.push_back("near");w.push_back("locations/"+token);
#else
        w.push_back("on");w.push_back(clip(s));
#endif
    };
    switch (c->cue) {
    case dispatch::Cue::Sight: w = {"sight"}; if (way) w.push_back(way); place(); begin(std::string("Dispatch, suspect in sight") + (way ? std::string(", heading ") + way : "") + on + ".", w); break;
    case dispatch::Cue::Speed: w = {"speed_" + std::to_string(c->mph)}; if (way) w.push_back(way); place(); begin("Suspect exceeding " + std::to_string(c->mph) + (way ? std::string(", ") + way : "") + on + ".", w); break;
    case dispatch::Cue::Lost: w = {"lost"}; place(); begin("Lost visual" + (s ? ", last seen" + on : "") + ".", w); break;
    case dispatch::Cue::Block: w = {"block"}; place(); begin("Roadblock going up" + on + ".", w); break;
    case dispatch::Cue::BreakOff: w = {"breakoff"}; begin("Suspect is gone. Breaking off.", w); break;
    }
}
