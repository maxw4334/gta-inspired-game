// Missions. Three contacts (at the diner, the nightclub and the motel) hand out jobs on demand; each job is a
// type (hit, turf war, steal-and-deliver, hold-up, courier run, takedown) played at one of the map's places,
// chosen so the same place and type don't come round twice in a row. Enemies are armed crews that use the same
// cover-and-peek combat as the police; hold-ups bring the police down on you afterwards.
#include "game/game.h"
#include "game/map_authoring.h"
#include "world/prefabs.h"
#include "game/injury_ai.h"
#include <map>
#include "render/ui.h"
#include "game/footnav.h"
#include <algorithm>

namespace {
struct Name { const char* first; Sex gender; };
const Name FIRST[] = {{"Tony", Sex::Man}, {"Rafael", Sex::Man}, {"Dmitri", Sex::Man}, {"Lorenzo", Sex::Man}, {"Jax", Sex::Man}, {"Benny", Sex::Man}, {"Marco", Sex::Man}, {"Silas", Sex::Man},
                      {"Carmen", Sex::Woman}, {"Reyna", Sex::Woman}, {"Vic", Sex::Man}, {"Dante", Sex::Man}};
const char* LAST[] = {"Delgado", "Volkov", "Santos", "Kane", "Moreau", "Price", "Okafor", "Brandt", "Riviera", "Lutz"};
// Who turns up has to be the person in the briefing.
Sex sexOf(const std::string& target) {
    for (auto& n : FIRST) if (target.rfind(std::string(n.first) + " ", 0) == 0) return n.gender;
    return Sex::Any;
}
struct Crew { const char* name; uint32_t shirt; };
const Crew CREWS[] = {{"Los Caimanes", 0xc8302a}, {"the Harbor Boys", 0x2a5ad0}, {"the Glades Kings", 0x3a8a2a}, {"the Velvet Mob", 0x7a2ab0}, {"the Sun Dogs", 0xe0a020}};
const char* CAR_FOR_STEAL[] = {"sports", "muscle", "suv"};

std::string mmss(float t) {
    int s = std::max(0, (int)std::ceil(t));
    char b[16]; snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}
}

int carPrice(const std::string& id);
// Derive street contacts from the finished road graph. No geometry or traffic edits.
void Game::initBuyers() {
    auto& w=world.data;
    using D=District;
    using T=LandmarkType;
    struct Site { D district; const char* name; const char* lead; int job; };
    const Site sites[]={
        {D::Downtown,"Watch Repair","Vault crew",4},
        {D::Midtown,"Pawn & Electronics","Night deposit",4},
        {D::Beach,"Neon Lounge","After hours",1},
        {D::Brava,"Brava Lounge","Island relay",1},
        {D::Port,"Import Export","Container run",2},
        {D::Industrial,"Harbor Export","Freight crew",2},
        {D::Residential,"West Storage","Cash in transit",3},
        {D::Glades,"Trailer Storage","Back roads",1},
        {D::Keys,"Coral Lounge","Keys express",1},
        {D::Meridian,"Meridian Pawn","Cross bay",1},
        {D::Islet,"Island Storage","Island post",1},
        {D::Rock,"Rock Storage","Cliff run",1}
    };
    for (auto site:sites) {
        const std::string label=std::string("Fence - ")+site.name;
        int index=-1;
        for(int i=0;i<int(w.landmarks.size());++i) if(w.landmarks[i].name==label) index=i;
        vec3 point(0),along(1,0,0);
        bool found=false;
        const Placed* yard=nullptr; for(auto& p:w.placed) if(p.tag==label) yard=&p; // a yard put there by hand
        if(yard) { point=prefabs::bay(*yard,0); along=yard->rot*vec3(1,0,0); found=true; }
        auto tryAt=[&](vec3 p,vec3 tangent) {
            if(found || w.districtAt(p.x,p.z)!=site.district) return;
            for(const auto& l:w.landmarks) if(glm::length(l.pos-p)<15.f) return;
            for(const auto& b:w.parking) if(glm::length(b.pos-p)<4.f) return;
            for(float step:{0.f,1.f,3.5f,7.f,8.f,11.f}) {
                vec3 q=p+tangent*step;
                if(w.districtAt(q.x,q.z)!=site.district) return;
                if(std::fabs(w.heightAt(q.x,q.z)-q.y)>2.f) return;
                auto g=physics.castRay(q+vec3(0,3,0),vec3(0,-1,0),6.f,true);
                if(g.hit && std::fabs(g.point.y-p.y)>.65f) return;
                if(step==0 && g.hit) p.y=g.point.y;
            }
            if(physics.castRay(p+vec3(0,1,0),tangent,11.f,true).hit) return;
            point=p; along=tangent; found=true;
        };
        if(index<0) {
            for(const auto& walk:w.sidewalks) {
                if(found) break;
                if(walk.district!=site.district || walk.sand || walk.mx.x-walk.mn.x<24.f) continue;
                for(float z:{walk.mn.y,walk.mx.y}) tryAt(vec3((walk.mn.x+walk.mx.x)*.5f,walk.y,z),vec3(1,0,0));
            }
            for(const auto& e:w.edges) {
                if(found) break;
                if(e.bridge || e.tunnel || e.type==RoadType::Highway) continue;
                const auto& a=w.nodes[e.a]; const auto& b=w.nodes[e.b];
                if(glm::length(b.pos-a.pos)<48.f) continue;
                vec2 f=glm::normalize(b.pos-a.pos);
                for(float side:{1.f,-1.f}) {
                    vec2 q=(a.pos+b.pos)*.5f+vec2(-f.y,f.x)*side*(e.width*.5f+1.6f);
                    tryAt(vec3(q.x,(a.y+b.y)*.5f,q.y),vec3(f.x,0,f.y));
                }
            }
            if(!found) { LOGI("No safe fence frontage in %s",districtName(site.district)); continue; }
            Landmark l{}; l.type=T::Bar; l.name=label; l.color=vec3(.95f,.66f,.2f);
            l.enterable=true; l.floorY=point.y; l.pos=l.counter=point; l.clerk=point+along;
            l.inMn=l.inMx=vec2(point.x,point.z);
            index=int(w.landmarks.size()); w.landmarks.push_back(l);
        } else if(!yard) {point=w.landmarks[index].pos; along=w.landmarks[index].clerk-point;}
        // A second street counter at the far end of the frontage. It buys
        // nothing from the player and is separate from the illicit buyer.
        if(site.district==D::Downtown || site.district==D::Midtown) {
            const std::string name=site.district==D::Downtown ? "Calusa Watch & Jewelry" : "Meridian Pawn";
            if(std::none_of(w.landmarks.begin(),w.landmarks.end(),[&](const Landmark& a){return a.name==name;})) {
                Landmark a{}; a.name=name; a.type=T::Store; a.enterable=true; a.floorY=point.y;
                a.color=vec3(.5f,.86f,.97f); a.pos=a.counter=point+along*7.f; a.clerk=a.counter+along;
                a.inMn=a.inMx=vec2(a.pos.x,a.pos.z); w.landmarks.push_back(a);
            }
        }
        Contact c; c.name=site.lead; c.pos=point+along*11.f; c.landmark=index;
        c.bigDone=true; c.regional=site.job; c.offers={MissionType::Courier};
        c.intro=std::string(site.lead)+" / "+districtName(site.district);
        contacts.push_back(c);
        LOGI("Fence %s %.1f %.1f",site.name,point.x,point.z);
    }
    // Separate opt-in tutorial contact. Never replace the original three.
    if(!contacts.empty()) {
        Contact c; c.name="Kit"; c.intro="Kit teaches hold-ups, fences and vehicle sales";
        c.pos=contacts.front().pos+vec3(-6,0,0); c.landmark=contacts.front().landmark;
        c.regional=-1; c.bigDone=true; c.offers={MissionType::Courier}; contacts.push_back(c);
    }
}

// The home and the fences stand where their buildings were put (builder/layer.h).
void Game::placedMarks() {
    auto& w=world.data;
    for(auto& p:w.placed) for(size_t i=0;i<w.landmarks.size();++i) {
        auto& l=w.landmarks[i];
        if(p.tag=="safehouse" && l.type==LandmarkType::Safehouse) {
            l.pos=prefabs::bay(p,0); l.spots={prefabs::bay(p,1),prefabs::bay(p,2)}; const vec3 f=p.rot*vec3(0,0,1);
            w.spawnPos=l.pos; w.spawnYaw=std::atan2(f.x,f.z);
        } else if(!p.tag.empty() && l.name==p.tag) {
            const vec3 along=p.rot*vec3(1,0,0); l.pos=l.counter=prefabs::bay(p,0); l.floorY=l.pos.y; l.clerk=l.pos+along; l.inMn=l.inMx=vec2(l.pos.x,l.pos.z);
            for(auto& c:contacts) if(c.landmark==int(i) && c.regional>0) c.pos=l.pos+along*11.f;
        }
    }
}
void Game::setWorld(World::Next& next) { // the World Builder: the city itself has changed
    if(current) { const vec3 at=current->position(); current->occupied=false; current=nullptr; player.teleport(at+vec3(0,1,0),player.yaw); }
    clearWanted(nullptr); while(!vehicles.empty()) eraseVehicle(vehicles.back().v.get()); starter=nullptr; exitCar=nullptr; camCar=nullptr; dev.made.clear(); peds.peds.clear(); gasPumps.clear(); mission={}; event={}; nav.path.clear(); nav.turns.clear(); nav.picked=false; traffic.exits.clear(); traffic.nearEdges.clear(); traffic.nearFrom=vec2(1e9f);
    world.replace(*renderer,physics,next); streetNames=world.data.streetNames; slots.assign(world.data.parking.size(),{}); placedMarks(); initMissions(); initRaces(); placedMarks();
}
void Game::setLayout(const std::vector<Placed>& all) { // the World Builder: at once, in the running game
    for(size_t i=vehicles.size();i-->0;) if(vehicles[i].slot>=0) { if(vehicles[i].v.get()==current) vehicles[i].slot=-1; else eraseVehicle(vehicles[i].v.get()); }
    world.setPlaced(*renderer,physics,all); slots.assign(world.data.parking.size(),{}); placedMarks();
}

void Game::startLesson(int ci) {
    const auto& list=world.data.landmarks;
    Mission m; m.type=MissionType::Courier; m.contact=ci; m.lesson=lessonsDone+1;
    float best=1e9f;
    for(int i=0;i<int(list.size());++i) {
        const auto& l=list[i];
        if(m.lesson==1 && (!counterTarget(l) || commercial(l) ||
           (i<int(traffic.security.storeRestock.size()) && traffic.security.storeRestock[i]>gameTime))) continue;
        if(m.lesson==2 && shop_loot::buyer(l.name)==shop_loot::Buyer::None) continue;
        if(m.lesson==3 && (l.type!=LandmarkType::Garage || l.garage!=3)) continue;
        float d=glm::length(playerTargetPos()-l.pos);
        if(d<best) { best=d; m.place=i; }
    }
    if(m.place<0) { showToast("Kit: nothing ready yet. Come back later.",3.f); return; }
    m.dest=m.place;
    if(m.lesson==1) {
        m.title="Stick-Up 101"; m.reward=500;
        m.brief="Kit: Get to "+list[m.place].name+". Put on the bandana, aim at the clerk and wait for both cash and goods.";
        if(!arsenal.owned[W_PISTOL] || !arsenal.total(W_PISTOL)) arsenal.give(W_PISTOL,12);
    } else if(m.lesson==2) {
        m.title="Clean Hands"; m.reward=750;
        m.brief="Kit: Trade the merchandise and change the marked bills. Lounges pay 85% on marked cash.";
        // Supply a sample only once. Replays after a bust require fresh loot.
        if(!lessonSample) { if(marked<2147483147) marked+=500; lessonSample=true; }
    } else {
        m.title="Hot Wheels"; m.reward=1200;
        m.brief="Kit: Inspect a locked everyday car on foot. Open it quietly or break the glass. Get it running and head to Low Tide.";
    }
    beginMission(m);
}
void Game::finishHotWheels(uint32_t id) {
    if(mission.active && mission.lesson==3 && mission.stage==3 && mission.scanId==id)
        mission.stage=4;
}
void Game::updateLesson(float dt) {
    auto& m=mission;
    const auto& l=world.data.landmarks[m.place];
    const float d=glm::length(playerTargetPos()-l.pos);
    if(m.lesson==1) {
        if(m.stage<2) {
            m.objective=d>18.f || current ? "Go on foot to "+l.name :
                !player.outfit.mask ? std::string(input->lastDevice==InputDevice::Gamepad&&nearestEnterable(4.5f)?"Hold ":"Press ")+buttonName("enter")+" beside the shop to put on the bandana" :
                "Aim at the clerk at the counter until the goods are bagged";
            if(traffic.security.shop.counterJob && traffic.security.shop.store==m.place && traffic.security.shop.till)
                m.objective="Stay at the counter for the goods bag";
            if(m.elapsed>5.f && m.place<int(traffic.security.storeRestock.size()) &&
               traffic.security.storeRestock[m.place]>gameTime &&
               (!traffic.security.shop.active() || traffic.security.shop.outside)) { endMission(false,"Left without the bag"); return; }
        } else if(m.stage==2) {
            m.objective="Leave the store with the bag";
            if(d>12.f || interiorAt(player.position())!=m.place) {
                m.stage=3; m.markerOn=false;
                if(!wantedStars) forceWanted(1,l.pos);
                if(traffic.security.shop.store==m.place) traffic.security.shop.dispatched=true;
            }
        } else {
            m.objective="Leave the block and lose the search";
            if(!wantedStars && d>20.f) endMission(true,"");
        }
    } else if(m.lesson==2) {
        m.objective=!m.soldGoods && !goodsHeld() ? "Collect fresh goods at a store first" :
            !m.washed && !marked ? "Collect marked bills from a payday safe" :
            l.name+(!m.soldGoods ? " - sell the goods" : " - change the marked bills");
        if(m.soldGoods && m.washed && shopOpen<0) endMission(true,"");
    } else {
        if(m.stage==4) { endMission(true,""); return; }
        if(m.stage==3) {
            auto* v=carById(m.scanId);
            if(garage.open && current==v && v && garage.lm==m.place) m.saleBalance=money;
            if(!garage.open && !v && m.saleBalance>=0 && money>m.saleBalance && d<40.f) { endMission(true,""); return; }
            if(v && v->kept && d<45.f) { endMission(true,""); return; }
            if(!v || v->wrecked) { m.saleBalance=-1; m.stage=0; m.scanId=0; }
        }
        m.markerOn=m.stage==3;
        if(m.stage==1 && !carById(m.scanId)) m.stage=0;
        if(m.stage<2 && !current && carCard.open && carCard.look) {
            for(auto& e:vehicles) if(e.v.get()==carCard.look && e.slot>=0 && !e.ai && !e.stolen && !e.police && !e.mission && !e.v->kept &&
                theft::level(e.slot,carPrice(e.v->def.id)>=14000)!=theft::Level::Open) {
                m.scanId=e.v->bodyId().GetIndexAndSequenceNumber(); m.stage=1;
            }
        }
        if(m.stage!=2) m.hold=0;
        if(m.stage==2 && !current && transfer.remaining<=0 && !traffic.security.attempt.active && (m.hold+=dt)>2.f) m.stage=0;
        if(m.stage==3 && current && current->bodyId().GetIndexAndSequenceNumber()!=m.scanId) { m.stage=0; m.saleBalance=-1; }
        m.objective=m.stage==0 ? "On foot, hold Radio or tap the car card beside a locked car" :
            m.stage==1 ? "Enter the scanned car - Slim Jim is quiet, smash is loud" :
            m.stage==2 ? "Finish the ignition bypass" : "Low Tide - sell in the bay or register on foot at the counter";
    }
}

void Game::updateScore(float dt) {
    auto& m=mission;
    const auto& place=world.data.landmarks[m.place];
    const bool bank=m.score==4, van=m.score==3;
    const vec3 pp=playerTargetPos();
    if(m.stage==0) {
        m.objective=bank ? "Approach the vault guards at "+place.name : van ? "Find the cash van" : "Reach the bonded freight yard";
        if(glm::length(pp-m.marker)>105.f) return;
        if(van) {
            const VehicleDef* def=vehicleLib.get("van");
            const ParkingSpot* bay=nullptr;
            float nearest=145.f;
            for(auto& b:world.data.parking) {
                float dist=glm::length(b.pos-place.pos);
                if(dist>=nearest) continue;
                bool clear=true;
                for(auto& e:vehicles) if(glm::length(e.v->position()-b.pos)<6.f) clear=false;
                if(clear) { nearest=dist; bay=&b; }
            }
            if(!bay || !def) { endMission(false,"No cash van on this route"); return; }
            m.car=spawnVehicle(*def,bay->pos+vec3(0,.15f,0),bay->yaw,vec3(.16f,.22f,.25f),-1);
            if(!m.car) { endMission(false,"Cash van unavailable"); return; }
            vehicles.back().mission=true; m.car->health=2500.f;
            m.marker=m.car->position();
        }
        spawnCrew(bank?4:2,false);
        m.stage=1; m.holdNeed=bank?4.f:2.f;
    }
    if(m.stage<=3) {
        if(van) {
            if(!missionCarAlive() || m.car->wrecked) { endMission(false,"Cash van lost"); return; }
            m.marker=m.car->position()-m.car->forward()*2.8f;
        }
        updateCrew(dt,pp);
        if(glm::length(m.marker-pp)>220.f) { endMission(false,"Abandoned the score"); return; }
        const bool close=!current && glm::length(m.marker-pp)<3.5f;
        if(m.stage==1) {
            m.objective=bank ? "Stay at the panel to disable the alarm or clear the guards" : "Clear the guards or approach unseen";
            if(close && (!m.alerted || (bank && !aimingNow()))) m.hold+=dt;
            if(m.crewAlive && m.hold<m.holdNeed) return;
            m.hold=0; m.stage=2;
        }
        if(!close || glm::length(player.velocity)>1.f) {
            m.objective=bank ? "Stand at the vault marker" : "Stand beside the cargo"; return;
        }
        m.hold+=dt;
        const float need=m.stage==2 ? (bank?10.f:5.f) : (bank?7.f:3.f);
        m.objective=std::string(m.stage==2 ? (bank?"Breaching vault":"Opening cargo") : "Bagging haul")+" - "+std::to_string(int(need-m.hold)+1)+"s";
        if(m.hold<need) return;
        m.hold=0;
        if(++m.stage==3) return;
        m.markerOn=false;
        forceWanted(bank?5:m.alerted?4:3,pp);
        showToast("Haul $"+std::to_string(m.haul)+" - lose the police",4.f);
        return;
    }
    if(m.stage==4) {
        if(!m.enemies.empty() && glm::length(pp-place.pos)<100.f) updateCrew(dt,pp);
        m.objective=bank ? "Escape SWAT with the marked bills" : "Lose the pursuit with the cargo";
        if(wantedStars || glm::length(pp-place.pos)<60.f) return;
        if(bank) {
            if(marked>2147483647-m.haul) { endMission(false,"Marked cash limit"); return; }
            marked+=m.haul;
        } else if(!fenceBag.take(m.haul,shop_loot::Kind::Cargo)) { endMission(false,"Bag full"); return; }
        if(!m.steps.empty() && !m.lastStep()) { endMission(true,""); return; }
        m.stage=5; m.markerOn=true;
        float best=1e9f;
        for(const auto& l:world.data.landmarks) if(shop_loot::buyer(l.name)==(bank?shop_loot::Buyer::Club:shop_loot::Buyer::Port)) {
            float d=glm::length(l.pos-pp); if(d<best) { best=d; m.marker=l.pos; }
        }
        if(best==1e9f) m.markerOn=false;
    }
    m.objective=bank ? "Launder the bills at a fence - lounges pay 85%" : "Fence the crates - Export pays a premium";
    if((bank?m.washed:m.soldGoods) && shopOpen<0) endMission(true,"");
}

void Game::initMissions() {
    struct C { const char* name; const char* intro; LandmarkType at; std::vector<MissionType> offers; };
    C defs[] = {
        {"Marlon", "Marlon at the Starlite Diner moves cars and parcels. No questions.", LandmarkType::Diner, {MissionType::Steal, MissionType::Courier, MissionType::Takedown}},
        {"Vee", "Vee runs Club Neon and has enemies all over town.", LandmarkType::Nightclub, {MissionType::Hit, MissionType::Turf, MissionType::Takedown}},
        {"Dutch", "Dutch plans scores out of room 12 at the Palm Court Motel.", LandmarkType::Motel, {MissionType::Robbery, MissionType::Hit, MissionType::Steal, MissionType::Turf}},
    };
    contacts.clear();
    for (auto& d : defs)
        for (size_t i = 0; i < world.data.landmarks.size(); i++)
            if (world.data.landmarks[i].type == d.at) {
                Contact c;
                c.name = d.name; c.intro = d.intro; c.landmark = (int)i; c.offers = d.offers;
                c.pos = world.data.landmarks[i].pos + vec3(3.f, 0, 1.5f);
                RayHit h = physics.castRay(c.pos + vec3(0, 10, 0), vec3(0, -1, 0), 20, true);
                if (h.hit) c.pos.y = h.point.y;
                contacts.push_back(c);
                break;
            }
    initBuyers();
    initWestern();
    map_authoring::Plan plan;
    if (!map_authoring::read(plan)) LOGI("Invalid authoring.v1, keeping stock missions");
    const auto& sites=world.data.landmarks;
    for(const auto& j:plan.jobs) {
        const int a=map_authoring::resolve(sites,j.source);
        const int b=j.delivery() ? map_authoring::resolve(sites,j.dest) : -1;
        if(a<0 || !map_authoring::eligible(j.type,sites[a].type) ||
           (j.delivery() && (b<0 || b==a || !map_authoring::eligible(j.type,sites[b].type,true)))) {
            LOGI("Unresolved World Builder job: %s",j.title.c_str());
            continue;
        }
        Contact c;
        c.pos=vec3(j.start.x,j.start.y,j.start.z);
        c.name=j.contact; c.intro=j.title; c.landmark=a; c.bigDone=true; c.regional=-2;
        c.authoredPlace=a; c.authoredDest=b; c.authoredPay=j.pay;
        c.authoredTitle=j.title; c.authoredBrief=j.brief;
        c.offers={static_cast<MissionType>(j.type)};
        contacts.push_back(c);
    }
    // Append after authored contacts to preserve older contact indices.
    auto named=[&](const char* name){
        for(int i=0;i<int(world.data.landmarks.size());++i)
            if(world.data.landmarks[i].name.rfind(name,0)==0)return i;
        return -1;
    };
    int terminal=named("PSIA Arrivals"), fbo=named("PSIA Charter Desk");
    int hospital=-1, docks=-1;
    for(int i=0;i<int(world.data.landmarks.size());++i){
        auto type=world.data.landmarks[i].type;
        if(type==LandmarkType::Hospital && hospital<0)hospital=i;
        if(type==LandmarkType::Docks && docks<0)docks=i;
    }
    auto dispatch=[&](int from,int to,const char* who,const char* title,const char* brief,int pay){
        if(from<0 || to<0)return;
        Contact c; c.name=who;c.intro=title;c.landmark=from;c.pos=world.data.landmarks[from].pos;
        c.bigDone=true;c.regional=-2;c.authoredPlace=from;c.authoredDest=to;
        c.authoredPay=pay;c.authoredTitle=title;c.authoredBrief=brief;
        c.offers={MissionType::Courier};contacts.push_back(c);
    };
    dispatch(terminal,hospital,"Inez","Cold Chain",
        "A donor flight landed early. Collect the cooler at Arrivals and reach the hospital before its ice packs expire.",1800);
    dispatch(fbo,docks,"Nico","Last Sailing",
        "The customs release came in by charter. Take the signed original from the charter desk to the docks before the cargo ship sails.",1450);
    if (getenv("BK_LOT_TRACE")) { // can a car parked at each place actually be driven out to a road?
        for (size_t i = 0; i < world.data.landmarks.size(); i++) {
            const Landmark& l = world.data.landmarks[i];
            vec3 pc = placeCenter((int)i);
            int ok = 0, bad = 0; std::string where;
            for (auto& s : world.data.parking) {
                if (glm::length(vec2(s.pos.x - pc.x, s.pos.z - pc.z)) > 30.f) continue;
                std::vector<vec2> r; bool reached = false;
                vec3 rp = world.nearestRoadPoint(s.pos);
                footnav::path(world.data, {}, s.pos + vec3(0, 0.1f, 0), rp, r, 1.05f, &reached);
                if (reached) ok++; else { bad++; char b[64]; snprintf(b, sizeof b, " (%.0f,%.0f)", s.pos.x, s.pos.z); where += b; }
            }
            LOGI("lot %-24s center %.0f,%.0f: %d ok, %d boxed in%s", l.name.c_str(), pc.x, pc.z, ok, bad, where.c_str());
        }
    }
}

// A place of one of the given kinds, not one used recently, not the contact's own. -1 if none exists.
int Game::pickPlace(std::initializer_list<LandmarkType> types, int avoid) {
    std::vector<int> pool, fallback;
    for (size_t i = 0; i < world.data.landmarks.size(); i++) {
        const Landmark& l = world.data.landmarks[i];
        if ((int)i == avoid || std::find(types.begin(), types.end(), l.type) == types.end()) continue;
        fallback.push_back((int)i);
        if (std::find(recentPlaces.begin(), recentPlaces.end(), (int)i) == recentPlaces.end()) pool.push_back((int)i);
    }
    if (pool.empty()) pool = fallback;
    if (pool.empty()) return -1;
    if (!opts.testPlace.empty())
        for (int i : fallback) if (world.data.landmarks[i].name.find(opts.testPlace) != std::string::npos) { opts.testPlace.clear(); return i; }
    return pool[aiRng.next() % pool.size()];
}

vec3 Game::placeCenter(int li) const {
    const Landmark& l = world.data.landmarks[li];
    if (l.areaMx.x > l.areaMn.x) return vec3((l.areaMn.x + l.areaMx.x) * 0.5f, l.pos.y, (l.areaMn.y + l.areaMx.y) * 0.5f);
    return l.pos;
}

// Fill in where, who and how much for a job of m.type (fixPlace / fixDest pin the places for big jobs).
bool Game::rollMission(Mission& m, int fixPlace, int fixDest) {
    Contact& ct = contacts[m.contact];
    const Crew& crew = CREWS[aiRng.next() % std::size(CREWS)];
    m.crewName = crew.name; m.crew = crew.shirt;
    m.targetName = std::string(FIRST[aiRng.next() % std::size(FIRST)].first) + " " + LAST[aiRng.next() % std::size(LAST)];
    using LT = LandmarkType;
    switch (m.type) {
    case MissionType::Hit:
        m.place = fixPlace >= 0 ? fixPlace : pickPlace({LT::Construction, LT::Docks, LT::Motel, LT::Mansion, LT::Airstrip, LT::GasStation, LT::Diner, LT::Nightclub}, ct.landmark);
        m.title = "Hit: " + m.targetName;
        m.brief = ct.name + ": " + m.targetName + " has been talking to the wrong people. They're at " + world.data.landmarks[m.place].name + " with some of " + m.crewName + ". Make it permanent.";
        m.reward = 2500;
        break;
    case MissionType::Turf:
        m.place = fixPlace >= 0 ? fixPlace : pickPlace({LT::Construction, LT::Docks, LT::Motel, LT::Airstrip, LT::Mansion, LT::GasStation}, ct.landmark);
        m.title = "Turf war";
        m.brief = ct.name + ": " + m.crewName + " moved in at " + world.data.landmarks[m.place].name + ". Clear every one of them out.";
        m.reward = 3500;
        break;
    case MissionType::Steal: {
        m.place = fixPlace >= 0 ? fixPlace : pickPlace({LT::Mansion, LT::Docks, LT::Airstrip, LT::Construction, LT::Motel, LT::Nightclub, LT::GasStation}, ct.landmark);
        m.dest = fixDest >= 0 ? fixDest : pickPlace({LT::Docks, LT::Garage, LT::Airstrip}, m.place);
        m.carId = CAR_FOR_STEAL[aiRng.next() % std::size(CAR_FOR_STEAL)];
        const VehicleDef* d = vehicleLib.get(m.carId);
        m.title = "Steal the " + (d ? d->name : std::string("car"));
        m.brief = ct.name + ": a buyer wants the " + (d ? d->name : std::string("car")) + " parked at " + world.data.landmarks[m.place].name +
                  ". Bring it to " + world.data.landmarks[m.dest].name + " in one piece - every dent comes off your cut.";
        m.reward = 3000;
        break;
    }
    case MissionType::Robbery:
        m.place = fixPlace >= 0 ? fixPlace : pickPlace({LT::Bank, LT::GasStation, LT::Diner, LT::Nightclub}, ct.landmark);
        m.title = "Hold-up: " + world.data.landmarks[m.place].name;
        m.holdNeed = world.data.landmarks[m.place].type == LT::Bank ? 20.f : 11.f;
        m.reward = 1800;
        if(world.data.landmarks[m.place].type==LT::Bank && fixPlace<0 && !opts.bot) {
            m.score=4; m.haul=aiRng.irange(300,2200)*1000; m.reward=0;
            m.brief="Disable the alarm, open the vault, escape and launder the marked cash.";
            break;
        }
        m.brief = ct.name + ": " + world.data.landmarks[m.place].name + " keeps the cash on site. Walk in with a gun out, hold the place until the bag is full, then lose the cops.";
        break;
    case MissionType::Courier: {
        m.place = fixPlace >= 0 ? fixPlace : pickPlace({LT::GasStation, LT::Diner, LT::Docks, LT::Airstrip, LT::Motel, LT::Construction, LT::Mansion, LT::Bank, LT::Nightclub}, ct.landmark);
        // a destination well across the map
        int best = -1; float bd = 0;
        for (int tries = 0; tries < 8; tries++) {
            int d = pickPlace({LT::GasStation, LT::Diner, LT::Docks, LT::Airstrip, LT::Motel, LT::Construction, LT::Mansion, LT::Bank, LT::Nightclub, LT::Garage}, m.place);
            if (d < 0) continue;
            float dist = glm::length(placeCenter(d) - placeCenter(m.place));
            if (dist > bd) { bd = dist; best = d; }
        }
        m.dest = fixDest >= 0 ? fixDest : best;
        m.title = "Courier run";
        m.brief = ct.name + ": pick up a package at " + world.data.landmarks[m.place].name + " and get it to " + world.data.landmarks[m.dest].name + " before the clock runs out.";
        m.reward = 1500;
        break;
    }
    case MissionType::Takedown:
        m.place = fixPlace >= 0 ? fixPlace : pickPlace({LT::GasStation, LT::Diner, LT::Docks, LT::Motel, LT::Construction, LT::Bank, LT::Nightclub, LT::Mansion}, ct.landmark);
        m.carId = aiRng.chance(0.5f) ? "suv" : "muscle";
        m.title = "Takedown: " + m.targetName;
        m.brief = ct.name + ": " + m.targetName + " is about to leave " + world.data.landmarks[m.place].name + ". Wreck the car before they get away.";
        m.reward = 2200;
        break;
        case MissionType::Getaway: // only as the last part of a big job
        m.place = m.dest = fixPlace;
        m.title = "Getaway";
        m.reward = 0;
        break;
    }
    return m.place >= 0 && !((m.type == MissionType::Steal || m.type == MissionType::Courier) && m.dest < 0);
}

void Game::beginMission(Mission& m) {
    m.active = true;
    recentPlaces.push_back(m.place);
    if (recentPlaces.size() > 4) recentPlaces.erase(recentPlaces.begin());
    m.marker = world.data.landmarks[m.place].pos;
    m.markerOn = true;
    m.objective = "Go to " + world.data.landmarks[m.place].name;
    mission = m; jobStart = m; cargoSave=Mission{}; retry.ready = false;
    briefTimer = 8.f;
    LOGI("mission: %s at %s", mission.title.c_str(), world.data.landmarks[mission.place].name.c_str());
}

void Game::startMission(int ci, int forceType) {
    Contact& ct = contacts[ci];
    if(forceType<0 && ct.authoredPlace>=0) {
        Mission job; job.contact=ci; job.type=ct.offers.front();
        if(!rollMission(job,ct.authoredPlace,ct.authoredDest)) return;
        job.title=ct.authoredTitle; job.reward=ct.authoredPay;
        if(!ct.authoredBrief.empty()) job.brief=ct.authoredBrief;
        lastMissionType=job.type;
        beginMission(job);
        return;
    }
    if(forceType<0 && ct.regional==-1 && lessonsDone<3) { startLesson(ci); return; }
    if(forceType<0 && ct.regional>=10) {
        Mission job; job.contact=ci;
        const auto& sites=world.data.landmarks;
        int air=-1;
        for(int i=0;i<int(sites.size());++i) if(sites[i].type==LandmarkType::Airstrip && sites[i].pos.x<0) air=i;
        if(air<0) return;
        if(ct.regional>=20) {
            job.type=ct.regional==20?MissionType::Steal:MissionType::Takedown;
            if(!rollMission(job,ct.landmark,air)) return;
            job.title=ct.regional==20?"County Repo":"Dust Trail";
            job.reward=ct.regional==20?19000:28000;
        } else {
            job.type=MissionType::Courier; job.western=ct.regional;
            const bool raid=ct.regional==13, inbound=!raid && ct.done%2;
            job.place=inbound?ct.landmark:air; job.dest=inbound?air:ct.landmark;
            job.title=raid?"Manifest Error":"Off the Books";
            job.brief=raid?"Cut the gate lock, breach Bayou Air Cargo and haul the shipment out by truck.":
                "Bring a pickup or SUV to "+sites[job.place].name+". Move the load to "+sites[job.dest].name+".";
            job.reward=raid?375000:45000+15000*(ct.regional-10);
        }
        beginMission(job); return;
    }
    if(forceType<0 && ct.regional>0) {
        Mission job; job.contact=ci; job.type=MissionType::Courier;
        const auto& places=world.data.landmarks;
        if(ct.regional==1) {
            int dest=-1; float best=1e9f;
            for(int i=0;i<int(places.size());++i) if(i!=ct.landmark && shop_loot::buyer(places[i].name)!=shop_loot::Buyer::None) {
                float d=glm::length(places[i].pos-ct.pos);
                if(d>250 && d<best) { best=d; dest=i; }
            }
            if(dest<0 || !rollMission(job,ct.landmark,dest)) return;
            job.title=ct.name; job.reward=4500;
        } else {
            job.score=ct.regional; job.type=MissionType::Robbery;
            job.reward=0; job.haul=job.score==4 ? aiRng.irange(300,2200)*1000 : aiRng.irange(40,150)*1000;
            job.title=ct.name; job.brief=job.score==4 ? "Silence the alarm, breach the vault, bag the bills and escape. A lounge can clean the take." :
                "Open the shipment, escape with the crates and find an export buyer.";
            const auto district=world.data.districtAt(ct.pos.x,ct.pos.z);
            float best=1e9f;
            for(int i=0;i<int(places.size());++i) {
                const auto& l=places[i];
                if(shop_loot::buyer(l.name)!=shop_loot::Buyer::None || world.data.districtAt(l.pos.x,l.pos.z)!=district) continue;
                if(l.type==LandmarkType::Police || l.type==LandmarkType::Garage || l.type==LandmarkType::Hospital || watchCounter(l)) continue;
                if(job.score==4 && l.type!=LandmarkType::Bank && l.type!=LandmarkType::Payday) continue;
                if(job.score==2 && l.type!=LandmarkType::Docks && l.type!=LandmarkType::Construction) continue;
                float rank=glm::length(l.pos-ct.pos);
                if(job.score==3) {
                    bool nearby=false;
                    for(const auto& bay:world.data.parking) if(glm::length(bay.pos-l.pos)<70.f) { nearby=true; break; }
                    if(!nearby) continue;
                }
                if((job.score==4 && l.type==LandmarkType::Bank) || (job.score==2 && l.type==LandmarkType::Docks)) rank-=10000;
                if(rank<best) { best=rank; job.place=i; }
            }
            if(job.place<0 && job.score==4) job.place=pickPlace({LandmarkType::Bank},ct.landmark);
            if(job.place<0) job.place=ct.landmark;
        }
        beginMission(job); return;
    }
    if (forceType < 0 && ct.bigReady()) { startBigJob(ci); return; }
    Mission m;
    m.contact = ci;
    // a type this contact offers, not the one just played
    std::vector<MissionType> opts;
    for (auto t : ct.offers) if (t != lastMissionType) opts.push_back(t);
    if (opts.empty()) opts = ct.offers;
    m.type = forceType >= 0 ? (MissionType)forceType : opts[aiRng.next() % opts.size()];
    if (!rollMission(m)) { showToast("Nothing on right now. Try later.", 3.f); return; }
    lastMissionType = m.type;
    beginMission(m);
}

// Each contact's big job, offered after a few ordinary ones: several parts back to back, one payout at the end.
void Game::startBigJob(int ci) {
    using LT = LandmarkType;
    Contact& ct = contacts[ci];
    auto one = [&](LT t) { for (size_t i = 0; i < world.data.landmarks.size(); i++) if (world.data.landmarks[i].type == t) return (int)i; return -1; };
    auto name = [&](int i) { return i >= 0 ? world.data.landmarks[i].name : std::string("?"); };
    int bank = one(LT::Bank), strip = one(LT::Airstrip), docks = one(LT::Docks), garage = one(LT::Garage), club = one(LT::Nightclub), site = one(LT::Construction), mansion = one(LT::Mansion), gas = one(LT::GasStation);
    Mission m;
    m.contact = ci;
    std::vector<JobStep> st;
    const std::string who = ct.name + ": ";
    if (ct.name == "Dutch") {
        m.bigTitle = "The Vault Job";
        st.push_back({MissionType::Steal, docks, bank, "Wheels", who + "this is the one. First, wheels: there's a fast car sitting at " + name(docks) + ". Take it and park it outside " + name(bank) + ".", 0, "muscle"});
        st.push_back({MissionType::Robbery, bank, -1, "The vault", who + "handle the guards and alarm, breach the vault and escape. Launder the marked bills at a lounge.", 0});
        st.push_back({MissionType::Getaway, strip, strip, "The plane", who + "go, go! There's a plane waiting at " + name(strip) + ". Shake the cops first - it won't take off with sirens around.", 20000});
    } else if (ct.name == "Vee") {
        std::string boss = std::string(FIRST[aiRng.next() % std::size(FIRST)].first) + " " + LAST[aiRng.next() % std::size(LAST)];
        m.targetName = boss;
        m.bigTitle = "Closing Time";
        st.push_back({MissionType::Turf, site, -1, "The crew", who + "one crew has been leaning on my club. Tonight it ends. Start with their people at " + name(site) + ".", 0});
        st.push_back({MissionType::Hit, mansion, -1, "The lieutenant", who + "good. Their number two is hiding out at " + name(mansion) + ". Get there before word does.", 0});
        st.push_back({MissionType::Takedown, gas, -1, "The boss", who + "the boss is running. Last seen at " + name(gas) + ". Don't let that car leave town.", 14000, "suv"});
    } else {
        m.bigTitle = "Night Shift";
        st.push_back({MissionType::Steal, mansion, garage, "First car", who + "two cars, one parcel, one night. The first is parked at " + name(mansion) + ". Run it to " + name(garage) + ".", 0, "sports"});
        st.push_back({MissionType::Steal, club >= 0 ? club : site, docks, "Second car", who + "nice driving. Number two is behind " + name(club >= 0 ? club : site) + ". It goes on the boat at " + name(docks) + ".", 0, "suv"});
        st.push_back({MissionType::Courier, docks, strip, "The parcel", who + "last one: the money for those cars. Pick it up at " + name(docks) + " and get it to " + name(strip) + " before the buyer backs out.", 12000});
    }
    if(!opts.bot && !st.empty() && (ct.name=="Marlon" || ct.name=="Vee")) {
        // A final timed delivery takes each story out to an island contact.
        const District end=ct.name=="Vee"?District::Beach:District::Keys;
        for(int i=0;i<int(world.data.landmarks.size());++i) {
            const auto& l=world.data.landmarks[i];
            if(shop_loot::buyer(l.name)==shop_loot::Buyer::None || world.data.districtAt(l.pos.x,l.pos.z)!=end) continue;
            st.push_back({MissionType::Courier,ct.name=="Vee"?gas:strip,i,"Last mile",
                who+"bring the papers to "+l.name+" before the buyer leaves.",6000});
            break;
        }
    }
    m.steps = st;
    m.step = -1;
    mission = m;
    mission.active = true;
    if (!nextStep()) { mission = Mission{}; showToast("Nothing on right now. Try later.", 3.f); }
}

bool Game::nextStep() {
    if (mission.step + 1 >= (int)mission.steps.size()) return false;
    releaseCrew();
    Mission m;
    m.contact = mission.contact;
    m.steps = mission.steps; m.step = mission.step + 1; m.pot = mission.pot; m.bigTitle = mission.bigTitle;
    const JobStep& s = m.steps[m.step];
    m.type = s.type;
    if (!rollMission(m, s.place, s.dest)) return false;
    m.reward = s.reward;
    if(!opts.bot && m.type==MissionType::Robbery && world.data.landmarks[m.place].type==LandmarkType::Bank) {
        m.score=4; m.haul=aiRng.irange(300,2200)*1000; m.reward=0;
    }
    if (s.carId) m.carId = s.carId;
    m.brief = s.brief;
    m.title = m.bigTitle + "  " + std::to_string(m.step + 1) + "/" + std::to_string(m.steps.size()) + ": " + s.title;
    beginMission(m);
    return true;
}

// The job (or this part of it) is over: survivors stop fighting and run, its cars become ordinary cars.
void Game::releaseCrew() {
    vec3 pp = playerTargetPos();
    for (uint32_t id : mission.enemies) {
        Ped* c = peds.find(id);
        if (!c) continue;
        if (c->alive() && glm::length(c->pos - pp) > 70.f) { peds.remove(id); continue; }
        c->gang = false; c->aiming = false; c->tactic = TacNone; c->crouch = 0;
        if (c->alive() && c->state == Ped::Police) { c->state = Ped::Walk; peds.alarm(c->pos, 0.5f); }
    }
    mission.enemies.clear();
    for (auto& e : vehicles) if (e.mission) { e.mission = false; if (e.ai) { e.ai->panic = false; } }
}

void Game::endMission(bool passed, const std::string& why) {
    if (!mission.active) return;
    int pay = mission.payout > 0 ? mission.payout : mission.reward;
    if (passed && !mission.steps.empty() && !mission.lastStep()) {
        // one part down, straight on to the next
        mission.pot += pay;
        LOGI("mission part passed: %s", mission.title.c_str());
        if (audioOk) audio.playUI(Sfx::Cash);
        if (nextStep()) return;
    }
    releaseCrew();
    bannerPassed = passed; bannerTitle.clear();
    bannerTimer = 5.f;
    Contact& ct = contacts[mission.contact];
    if (passed) {
        pay += mission.pot;
        bool dispatch=mission.western || world.data.landmarks[mission.place].name.rfind("PSIA ",0)==0;
        int base=pay,clean=0,quiet=0;
        if(dispatch){
            clean=mission.visit.clean(mission.reward);quiet=mission.visit.quiet(mission.reward);
            pay+=clean+quiet;
        }
        money += std::min(pay,2147483647-std::max(0,money));
        bannerSub = mission.score ? "Haul settled at the fence" : "+$" + std::to_string(pay);
        if (mission.type == MissionType::Steal && traffic.security.cleanJob) bannerSub += "  (includes $250 quiet entry)";
        if(dispatch)bannerSub="Base $"+std::to_string(mission.reward)+"  Time $"+std::to_string(base-mission.reward)+
            "  Clean $"+std::to_string(clean)+"  Quiet $"+std::to_string(quiet)+"  Total $"+std::to_string(pay);
        bool wasReady = ct.bigReady();
        if (!mission.steps.empty()) ct.bigDone = true;
        if(mission.lesson) lessonsDone=std::max(lessonsDone,mission.lesson);
        if(mission.score) bannerTitle=mission.title+" - PAID";
        ct.done++;
        missionsPassed++;
        if (!wasReady && ct.bigReady()) showToast(ct.name + " has something big lined up for you", 6.f);
        if (audioOk) audio.playUI(Sfx::Cash);
    } else {
        bannerSub = why; missionsFailed++;
        if (mission.lesson) {
            // A failed hold-up can leave an empty store. Choose a stocked
            // counter on the next visit instead of retrying that snapshot.
            retry.ready=false;
            bannerSub+=" / Return to Kit at the diner";
        } else if (!opts.bot || getenv("BK_RETRY")) { retry.ready = true; retry.stage = mission.stage; if (mission.type == MissionType::Steal && mission.stage == 2) retry.car = mission.carId; }
    }
    LOGI("mission %s: %s", passed ? "passed" : "failed", bannerSub.c_str());
    const bool chain=passed && mission.lesson>0 && mission.lesson<3;
    const int teacher=mission.contact;
    mission = Mission{};
    contactCooldown = 6.f;
    saveProgress();
    if(chain) startLesson(teacher);
}

// Spawn the crew guarding a place (and the target for a hit). Posts come from the place's spots.
void Game::spawnCrew(int count, bool withTarget) {
    const Landmark& l = world.data.landmarks[mission.place];
    std::vector<vec3> posts = l.spots;
    vec3 c = placeCenter(mission.place);
    if(mission.score==3) { c=mission.marker; posts={c+vec3(3,0,0),c-vec3(3,0,0)}; }
    if (posts.empty()) posts.push_back(c);
    std::shuffle(posts.begin(), posts.end(), std::mt19937(aiRng.next()));
    auto ground = [&](vec3 p) {
        RayHit h = physics.castRay(p + vec3(0, 2.5f, 0), vec3(0, -1, 0), 6.f, true);
        if (h.hit) p.y = h.point.y;
        return p;
    };
    for (int i = 0; i < count + (withTarget ? 1 : 0); i++) {
        vec3 p = posts[i % posts.size()];
        if (i >= (int)posts.size()) p += vec3(aiRng.range(-2.5f, 2.5f), 0, aiRng.range(-2.5f, 2.5f));
        p = ground(p);
        vec3 toC = c - p;
        float yaw = aiRng.range(0.f, 2 * PI);
        if (glm::length(vec2(toC.x, toC.z)) > 1.f) yaw = std::atan2(-toC.x, -toC.z) + aiRng.range(-0.6f, 0.6f); // facing out
        bool target = withTarget && i == 0;
        int weapon = target ? W_PISTOL : (aiRng.chance(mission.type == MissionType::Turf ? 0.45f : 0.3f) ? W_SMG : W_PISTOL);
        uint32_t id = peds.spawnGang(p, yaw, weapon, target ? 0xf0f0f0 : mission.crew, target ? 160.f : 100.f, target ? sexOf(mission.targetName) : Sex::Any);
        if (Ped* g = peds.find(id)) { g->cover = p; g->blind = 99.f; g->rounds = weapon == W_SMG ? 24 : 10; g->flank = i % 3 == 1 ? -1.f : i % 3 == 2 ? 1.f : 0.f; }
        mission.enemies.push_back(id); mission.crewStart++;
        if (target) mission.target = id;
    }
}

// Spawn a car on a lane near the place (for a takedown), driven flat out by its AI.
Vehicle* Game::spawnRunner(vec3 around, const char* id) {
    std::vector<std::pair<int, int>> cands;
    for (size_t ei = 0; ei < world.data.edges.size(); ei++) {
        const RoadEdge& e = world.data.edges[ei];
        if (e.type == RoadType::Dirt) continue;
        for (int from : {e.a, e.b}) {
            TrafficLane ln = traffic.lane((int)ei, from);
            if (glm::length(ln.b - ln.a) < 25.f) continue;
            vec2 q = (ln.a + ln.b) * 0.5f;
            float d = glm::length(q - vec2(around.x, around.z));
            if (d > 12.f && d < 90.f) cands.push_back({(int)ei, from});
        }
    }
    if (cands.empty()) return nullptr;
    auto [ei, from] = cands[aiRng.next() % cands.size()];
    const RoadEdge& e = world.data.edges[ei];
    TrafficLane ln = traffic.lane(ei, from);
    vec2 q = (ln.a + ln.b) * 0.5f, dir = glm::normalize(ln.b - ln.a);
    vec3 pos(q.x, (ln.y0 + ln.y1) * 0.5f, q.y);
    for (auto& v : vehicles) if (glm::length(v.v->position() - pos) < 7.f) { if (v.v.get() == current) return nullptr; }
    RayHit g = physics.castRay(pos + vec3(0, 3.5f, 0), vec3(0, -1, 0), 10, true);
    if (g.hit) pos.y = g.point.y;
    const VehicleDef* d = vehicleLib.get(id);
    if (!d) return nullptr;
    Vehicle* v = spawnVehicle(*d, pos + vec3(0, 0.15f, 0), std::atan2(dir.x, dir.y), vec3(0.05f, 0.05f, 0.06f), -1);
    v->occupied = true;
    DriverAI ai;
    ai.edge = ei; ai.from = from; ai.to = e.a == from ? e.b : e.a;
    ai.cruise = 0.f; // engine running; updateMissions sends him off
    vehicles.back().ai = std::make_unique<DriverAI>(ai);
    vehicles.back().mission = true;
    v->health = 1100.f;
    return v;
}

bool Game::missionCarAlive() {
    if (!mission.car) return false;
    for (auto& e : vehicles) if (e.v.get() == mission.car) return true;
    mission.car = nullptr;
    return false;
}

// Crew AI: idle at their posts until something gives the player away, then fight from cover like the police.
void Game::updateCrew(float dt, vec3 pp) {
    mission.losTimer -= dt;
    bool los = mission.losTimer <= 0;
    if (los) mission.losTimer = 0.25f;
    vec3 chest = pp + vec3(0, current ? 0.8f : 1.2f, 0);
    float hp = 0;
    int alive = 0;
    for (uint32_t id : mission.enemies) {
        Ped* c = peds.find(id);
        if (!c || !c->alive()) continue;
        alive++;
        hp += c->health;
        if (c->state != Ped::Police) continue;
        if (c->transfer.remaining > 0) { // still climbing out
            bool there = false; for (auto& e : vehicles) there |= e.v.get() == mission.left;
            if (there) { mission.left->openDoor(0, true); c->transfer.handle = mission.left->doorHandle(0, alpha); c->transfer.hasHandle = true; } else c->transfer = {};
            continue;
        }
        auto wounds = injury_ai::read(*c);
        injury_ai::Movement<Ped> movement{*c, wounds};
        if (injury_ai::disengage(*c, wounds, pp, id == mission.target)) continue;
        if (wounds.gunArm) c->pose.reload = -1;
        if (c->pose.reload >= 0) { c->pose.reload += dt / 2.2f; if (c->pose.reload >= 1.f) { c->pose.reload = -1; c->rounds = c->weapon == W_SMG ? 24 : 10; } }
        float d = glm::length(c->pos - pp);
        if (los) {
            bool sees = d < 70.f && lineOfSight(c->pos + vec3(0, 1.6f - 0.6f * c->pose.crouch, 0), chest);
            c->seenTimer = sees ? c->seenTimer + 0.25f : 0.f;
            c->blind = sees ? 0.f : c->blind + 0.25f;
        }
        bool sees = c->seenTimer > 0;
        if (!mission.alerted) {
            c->goal = c->cover; c->copMove = glm::length(c->pos - c->cover) > 0.8f ? 2 : 0;
            c->aiming = false;
            if (sees && (d < 16.f || (d < 40.f && aimingNow()))) mission.alerted = true;
            continue;
        }
        if (id == mission.target) {
            // the mark runs for it; corners him and he fights
            // ... or once he's out of breath
            mission.fled += dt;
            if (sees && (d < 9.f || (mission.fled > 25.f && d < 40.f))) { copCombat(*c, d, pp, dt); continue; }
            vec3 away = c->pos - pp; away.y = 0;
            away = glm::length(away) > 0.5f ? glm::normalize(away) : vec3(1, 0, 0);
            c->goal = c->pos + away * 20.f;
            c->copMove = d < 25.f && mission.fled < 25.f ? 3 : 1; // runs flat out only while someone is right behind him
            c->aiming = false; c->crouch = 0; c->tactic = TacNone;
            continue;
        }
        bool engaged = sees || (c->tactic != TacNone && c->blind < 5.f);
        if (engaged && d < 48.f) copCombat(*c, d, pp, dt);
        else {
            c->tactic = TacNone; c->crouch = 0; c->aiming = false;
            c->goal = pp; c->copMove = d > 3.f ? 1 : 0;
        }
    }
    // shots, blasts or a hurt crew member set the whole place off
    if (!mission.alerted && mission.crewHp > 0 && hp < mission.crewHp - 0.5f) mission.alerted = true;
    if (!mission.alerted && fireHold > 0 && glm::length(placeCenter(mission.place) - pp) < 70.f) mission.alerted = true;
    mission.crewHp = hp;
    if (alive < mission.crewAlive && mission.alerted) crewShaken(pp, alive);
    mission.crewAlive = 0;
    for (uint32_t id : mission.enemies) if (Ped* c = peds.find(id); c && c->alive()) mission.crewAlive++;
}

// One of theirs just went down. Those who saw it get their heads down, and when few are left some have had enough:
// close by they throw their hands up, further off they run. Either way they are out of the fight.
void Game::crewShaken(vec3 pp, int alive) {
    for (size_t i = 0; i < mission.enemies.size();) {
        Ped* c = peds.find(mission.enemies[i]);
        if (!c || !c->alive() || c->state != Ped::Police || c->id == mission.target || !c->gang) { i++; continue; }
        const float d = glm::length(c->pos - pp);
        const bool few = mission.crewStart >= 3 && alive * 3 <= mission.crewStart;
        if (few && aiRng.chance(alive == 1 ? 0.6f : 0.3f)) {
            c->gang = false; c->aiming = false; c->tactic = TacNone; c->crouch = 0; c->pose.reload = -1; c->weapon = 0;
            if (d < 14.f && !current) { peds.cower(*c, pp, 25.f); showToast("One of them gives up", 2.5f); }
            else { c->state = Ped::Walk; peds.alarmOne(*c, pp); showToast("One of them is running for it", 2.5f); }
            LOGI("crew: %s at %.0f m, %d left", d < 14.f ? "surrendered" : "fled", d, alive - 1);
            mission.enemies.erase(mission.enemies.begin() + i); alive--;
            continue;
        }
        if (c->tactic == TacPeek && aiRng.chance(0.7f)) { c->tactic = TacHide; c->tacticTimer = aiRng.range(1.2f, 2.4f); }
        else if (c->tactic == TacNone) c->coverSearch = 0;
        i++;
    }
}

// Where a car is handed over: clear ground on the lot itself, off the road and in a straight line from it.
vec3 Game::dropBay(int landmark) {
    static std::map<int, vec3> known;
    if (auto it = known.find(landmark); it != known.end()) return it->second;
    const Landmark& l = world.data.landmarks[landmark];
    vec3 best = l.pos;
    auto fromRoad = [&](vec2 p) {
        float d = 1e9f;
        for (auto& e : world.data.edges) {
            vec2 a = world.data.nodes[e.a].pos, b = world.data.nodes[e.b].pos, ab = b - a;
            d = std::min(d, glm::length(p - a - ab * saturate(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-3f))));
        }
        return d;
    };
    if (!l.enterable || l.type == LandmarkType::GasStation || !l.pay.empty()) {
        bool found = false;
        for (float r = 0; r < 40.f && !found; r += 3.f) for (int k = 0; k < 20 && !found; k++) {
            const float a = k * PI / 10.f; vec3 p = l.pos + vec3(std::sin(a), 0, std::cos(a)) * r;
            RayHit g = physics.castRay(p + vec3(0, 6.f, 0), vec3(0, -1, 0), 12.f, true);
            if (!g.hit || std::fabs(g.point.y - l.pos.y) > 0.6f) continue;
            p.y = g.point.y;
            if (fromRoad(vec2(p.x, p.z)) < 17.f) continue;
            bool clear = true;
            for (int i = 0; i < 12 && clear; i++) { const float b = i * PI / 6.f; clear = !physics.castRay(p + vec3(0, 0.7f, 0), vec3(std::sin(b), 0, std::cos(b)), 5.5f, true).hit; }
            if (!clear) continue;
            if (r > 0) { // a car has to fit through on the way in
                const vec3 to = l.pos - p; const float d = glm::length(vec2(to.x, to.z)); const vec3 f(to.x / d, 0, to.z / d), s(f.z, 0, -f.x);
                for (float o : {-1.3f, 0.f, 1.3f}) clear &= !physics.castRay(p + s * o + vec3(0, 0.7f, 0), f, d, true).hit;
                if (!clear) continue;
            }
            best = p; found = true;
        }
    }
    LOGI("Drop-off at %s: %.0f %.0f, %.0f m from the marker, %.0f m from the road", l.name.c_str(), best.x, best.z, glm::length(best - l.pos), fromRoad(vec2(best.x, best.z)));
    return known[landmark] = best;
}

void Game::updateMissions(float dt) {
    contactCooldown -= dt;
    briefTimer -= dt;
    if (bustedTimer < 0 && wastedTimer < 0) bannerTimer -= dt; // the arrest has the screen first
    if (retry.ready && bustedTimer < 0 && wastedTimer < 0 && bannerTimer < 1.f && !paused && !mission.active) { retry.ready = false; bannerTimer = -1; paused = true; menuPage = 5; menuIndex = 0; }
    vec3 pp = playerTargetPos();
    if (opts.testMission >= 0 && gameTime > 1.0 && !contacts.empty()) {
        // debug: start the job and put the player at the edge of its place
        int type = opts.testMission;
        opts.testMission = -1;
        int ci = 0;
        for (size_t i = 0; i < contacts.size(); i++)
            if (contacts[i].authoredPlace<0 && !contacts[i].regional && std::find(contacts[i].offers.begin(), contacts[i].offers.end(), (MissionType)type) != contacts[i].offers.end()) ci = (int)i;
        if (type >= 10) { ci = std::min(type - 10, (int)contacts.size() - 1); startBigJob(ci); } // 10-12: the contacts' big jobs
        else startMission(ci, type);
        if (mission.active) {
            vec3 at = world.data.landmarks[mission.place].pos + vec3(0, 0, 14.f);
            RayHit h = physics.castRay(at + vec3(0, 30, 0), vec3(0, -1, 0), 60, true);
            if (h.hit) at.y = h.point.y + 0.1f;
            if (current) exitVehicle();
            player.teleport(at, PI);
            camYaw = PI;
            if (opts.bot) { // whoever plays this for real arrives in a car
                vec3 rp = world.nearestRoadPoint(at);
                RayHit rh = physics.castRay(rp + vec3(0, 10, 0), vec3(0, -1, 0), 30, true);
                if (rh.hit) rp.y = rh.point.y;
                spawnVehicle(*vehicleLib.get("sports"), rp + vec3(0, 0.15f, 0), PI * 0.5f, vec3(0.8f, 0.1f, 0.1f), -1);
            }
        }
        return;
    }
    if (!mission.active) {
        if (contacts.empty() || racing() || current || wantedStars > 0 || contactCooldown > 0 || wastedTimer >= 0 || bustedTimer >= 0) return;
        for (size_t i = 0; i < contacts.size(); i++)
            if (glm::length(vec2(contacts[i].pos.x - pp.x, contacts[i].pos.z - pp.z)) < 1.8f && std::fabs(contacts[i].pos.y - pp.y) < 2.f) {
                startMission((int)i);
                return;
            }
        return;
    }
    // failing for everyone
    if (wastedTimer >= 0) { endMission(false, "You died"); return; }
    if (bustedTimer >= 0) { endMission(false, "You got arrested"); return; }
    mission.visit.seen|=wantedStars>0;
    mission.elapsed += dt;
    if (mission.timer >= 0) {
        mission.timer -= dt;
        if (mission.timer < 0) { endMission(false, "Out of time"); return; }
    }
    if(mission.western) { updateWestern(dt); return; }
    if(mission.lesson) { updateLesson(dt); return; }
    if(mission.score) { updateScore(dt); return; }
    static const bool trace = getenv("BK_MISSION_TRACE") != nullptr;
    if (trace && (int)gameTime != (int)(gameTime - dt)) {
        LOGI("  [%.0f] mission stage=%d alerted=%d crew=%d timer=%.0f hp=%.0f stars=%d: %s", gameTime, mission.stage, (int)mission.alerted, mission.crewAlive, mission.timer, playerHealth, wantedStars, mission.objective.c_str());
        LOGI("      player %.0f,%.1f,%.0f %s spd=%.1f carhp=%.0f marker=%.0f,%.0f d=%.0f mcar=%.0f,%.0f mhp=%.0f", pp.x, pp.y, pp.z, current ? current->def.id.c_str() : "foot", current ? current->speed() : glm::length(player.velocity), current ? current->health : 0.f,
             mission.marker.x, mission.marker.z, glm::length(mission.marker - pp), missionCarAlive() ? mission.car->position().x : 0.f, mission.car ? mission.car->position().z : 0.f, mission.car ? mission.car->health : 0.f);
        for (uint32_t id : mission.enemies)
            if (Ped* c = peds.find(id); c && c->alive())
                LOGI("      %s %u at %.1f,%.1f d=%.1f tac=%d crouch=%.1f hp=%.0f st=%d", id == mission.target ? "TARGET" : "crew", id, c->pos.x, c->pos.z, glm::length(c->pos - pp), (int)c->tactic, c->pose.crouch, c->health, (int)c->state);
    }
    const Landmark& place = world.data.landmarks[mission.place];
    vec3 pc = placeCenter(mission.place);
    float dPlace = glm::length(vec2(pc.x - pp.x, pc.z - pp.z));
    Mission& m = mission;
    auto trackRunner = [&](const Ped& target) {
        const float distance = glm::length(target.pos - pp);
        const vec3 eye = vec3(cam.pos);
        const vec3 chest = target.pos + vec3(0, 1.1f, 0);
        const vec3 delta = chest - eye;
        const bool visible = distance < 120.f && glm::dot(delta,cam.forward) > .62f*glm::length(delta)
                             && lineOfSight(eye,chest);
        if (visible) {
            m.marker = target.pos;
            m.markerR = .85f;
            m.markerOn = true;
            m.lastSeenAge = 0;
        } else if (m.markerOn) {
            m.lastSeenAge += dt;
            if (m.lastSeenAge >= 20.f || glm::length(pp-m.marker) < 3.f) m.markerOn = false;
        }
        m.runnerGap = distance > 200.f ? m.runnerGap + dt : 0.f;
        if (m.runnerGap >= 8.f) { endMission(false, m.targetName + " got away"); return; }
        m.objective = m.targetName + " (white shirt)";
        if (m.runnerGap > 0) m.objective += " - losing target! " + std::to_string(8-int(m.runnerGap)) + " s";
        else if (m.markerOn) {
            m.objective += visible ? " - " : " - last seen ";
            m.objective += std::to_string(int(glm::length(m.marker-pp)+.5f)) + " m";
        } else m.objective = (m.alerted ? "Find " : "Kill ") + m.objective;
    };

    switch (m.type) {
    case MissionType::Hit:
    case MissionType::Turf: {
        if (m.stage == 0) {
            if (dPlace < 150.f) {
                spawnCrew(m.type == MissionType::Hit ? aiRng.irange(3, 5) : aiRng.irange(6, 9), m.type == MissionType::Hit);
                m.stage = 1;
                m.markerOn = false;
            }
            break;
        }
        updateCrew(dt, pp);
        if (m.type == MissionType::Hit) {
            Ped* t = peds.find(m.target);
            if (!t || !t->alive()) {
                if (t) { endMission(true, ""); return; }
                endMission(false, m.targetName + " got away"); return;
            }
            trackRunner(*t);
        } else {
            m.objective = "Clear out " + m.crewName + ": " + std::to_string(m.crewAlive) + " left";
            if (m.crewAlive == 0) { endMission(true, ""); return; }
            if (dPlace > 260.f) { endMission(false, "You left the turf"); return; }
        }
        break;
    }
    case MissionType::Steal: {
        if (m.stage == 0) {
            if (dPlace < 160.f) {
                // the car, parked at the place, and a few people watching it
                vec3 at = place.pos;
                for (auto& s : world.data.parking)
                    if (glm::length(vec2(s.pos.x - pc.x, s.pos.z - pc.z)) < 30.f) { at = s.pos; break; }
                for (size_t i = 0; i < vehicles.size();)
                    if (vehicles[i].v.get() != current && glm::length(vehicles[i].v->position() - at) < 5.f && !vehicles[i].police) eraseVehicle(vehicles[i].v.get());
                    else i++;
                RayHit g = physics.castRay(at + vec3(0, 3, 0), vec3(0, -1, 0), 6, true);
                if (g.hit) at.y = g.point.y;
                const VehicleDef* d = vehicleLib.get(m.carId);
                m.car = spawnVehicle(*d, at + vec3(0, 0.15f, 0), aiRng.range(0.f, 2 * PI), d->colors[aiRng.next() % d->colors.size()], -1);
                vehicles.back().mission = true;
                traffic.security.cleanJob = false;
                int guards = (place.type == LandmarkType::Mansion || place.type == LandmarkType::Docks) ? 3 : aiRng.irange(0, 2);
                if (guards > 0) spawnCrew(guards, false);
                m.stage = 1;
            }
            break;
        }
        if (!missionCarAlive() || m.car->wrecked) { endMission(false, "The car was destroyed"); return; }
        if (!m.enemies.empty()) updateCrew(dt, pp);
        if (m.stage == 1) {
            m.marker = m.car->position(); m.markerOn = true;
            m.objective = "Steal the " + m.car->def.name;
            if (current == m.car) {
                m.stage = 2;
                if (opts.bot && (place.type == LandmarkType::Mansion || place.type == LandmarkType::Docks)) { forceWanted(2, pp); showToast("The alarm went off!", 3.f); }
                m.alerted = true;
            }
        } else {
            const Landmark& dst = world.data.landmarks[m.dest];
            const vec3 bay = dropBay(m.dest);
            m.marker = bay; m.markerOn = true;
            const float cond = m.car->condition();
            m.objective = "Deliver the " + m.car->def.name + " to " + dst.name + "  (condition " + std::to_string((int)(cond * 100)) + "%)";
            if (current != m.car) m.objective = "Get back in the " + m.car->def.name;
            if (wantedStars > 0 && current == m.car) m.objective = "Lose the cops, then deliver the " + m.car->def.name;
            if (current == m.car && !wantedStars && glm::length(m.car->position() - bay) < 16.f) m.objective = "Stop in the delivery circle";
            if (current == m.car && wantedStars == 0 && glm::length(m.car->position() - bay) < 7.f && m.car->speed() < 1.f) {
                m.payout = (int)(m.reward * (0.4f + 0.6f * cond));
                if (!m.steps.empty()) m.payout = (int)(1500 * cond); // on top of the final pay: a bonus for a clean car
                if (traffic.security.cleanJob) m.payout += 250;
                exitVehicle();
                endMission(true, "");
                return;
            }
        }
        break;
    }
    case MissionType::Robbery: {
        float dDoor = glm::length(vec2(place.pos.x - pp.x, place.pos.z - pp.z));
        if (m.stage == 0) {
            m.objective = "Go to " + place.name + " on foot";
            if (!current && dDoor < 4.f) { m.stage = 1; m.markerOn = true; m.markerR = 7.f; }
        } else if (m.stage == 1) {
            bool armed = !current && arsenal.current != W_FIST && arsenal.current != W_GRENADE;
            m.objective = armed ? "Hold the place up - stay close and keep your gun out" : "Pull out a gun!";
            if (dDoor > 9.f) { endMission(false, "You walked out on the job"); return; }
            if (armed) {
                m.hold += dt;
                if (m.hold > m.holdNeed * 0.35f && wantedStars == 0) { forceWanted(1, pp); showToast("Someone hit the silent alarm", 3.f); }
                peds.alarm(place.pos, 25.f);
            }
            if (m.hold >= m.holdNeed) {
                m.stage = 2; m.markerOn = false;
                forceWanted(!m.steps.empty() ? 4 : place.type == LandmarkType::Bank ? 3 : 2, pp);
                if (!m.steps.empty() && !m.lastStep()) { endMission(true, ""); return; }
                showToast("Got the cash - now lose the cops!", 3.f);
            }
        } else {
            m.objective = "Lose the cops";
            if (wantedStars == 0) { endMission(true, ""); return; }
        }
        break;
    }
    case MissionType::Courier: {
        const Landmark& dst = world.data.landmarks[m.dest];
        const bool cold=place.name.rfind("PSIA Arrivals",0)==0;
        const bool release=place.name.rfind("PSIA Charter Desk",0)==0;
        if (m.stage == 0) {
            m.objective = "Pick up the package at " + place.name;
            if (glm::length(vec2(place.pos.x - pp.x, place.pos.z - pp.z)) < 6.f) {
                // checkpoints every ~260 m along the road route to the drop
                std::vector<vec2> r = findRoute(vec2(place.pos.x, place.pos.z), vec2(dst.pos.x, dst.pos.z));
                m.route.clear();
                float acc = 0, total = 0;
                for (size_t i = 1; i < r.size(); i++) {
                    float seg = glm::length(r[i] - r[i - 1]);
                    acc += seg; total += seg;
                    if (acc > 260.f && i + 1 < r.size()) {
                        vec2 q = r[i];
                        m.route.push_back(vec3(q.x, world.data.heightAt(q.x, q.y), q.y));
                        acc = 0;
                    }
                }
                if(cold || release)m.route.clear(); // dispatch chooses the destination, driver chooses the route
                m.route.push_back(dst.pos);
                total += glm::length(vec2(dst.pos.x, dst.pos.z) - (r.empty() ? vec2(place.pos.x, place.pos.z) : r.back()));
                m.timer = total / 10.5f + 60.f; // the streets are fuller than they were
                m.cp = 0;
                m.stage = 1;
                showToast("Package collected - go!", 2.f);
            }
        } else {
            vec3 cp = m.route[m.cp];
            m.marker = cp; m.markerOn = true; m.markerR = m.cp + 1 == (int)m.route.size() ? 12.f : 9.f; // the drop is a yard with parked trucks on it: anywhere close will do
            m.objective = m.cp + 1 == (int)m.route.size() ? "Deliver the package to " + dst.name : "Checkpoint " + std::to_string(m.cp + 1) + " of " + std::to_string(m.route.size() - 1);
            if(cold)m.objective="Take the cooler to "+dst.name+" and hand it over on foot";
            if(release)m.objective="Deliver customs papers to "+dst.name+" without a police tail";
            if (glm::length(vec2(cp.x - pp.x, cp.z - pp.z)) < m.markerR) {
                if(cold && current){m.objective="Park and get out to hand over the cooler";break;}
                if(release && wantedStars){m.objective="Lose the police before meeting the captain";break;}
                if (audioOk) audio.playUI(Sfx::Cash);
                if (++m.cp >= (int)m.route.size()) { m.payout = m.reward + (int)(m.timer * 25.f); endMission(true, ""); return; }
            }
        }
        break;
    }
    case MissionType::Getaway: {
        m.marker = place.pos; m.markerOn = true; m.markerR = 9.f;
        bool there = glm::length(vec2(place.pos.x - pp.x, place.pos.z - pp.z)) < 12.f;
        m.objective = wantedStars > 0 ? (there ? "Lose the cops before you board" : "Lose the cops and get to " + place.name) : "Get to " + place.name;
        if (there && wantedStars == 0) { if (current) exitVehicle(); endMission(true, ""); return; }
        break;
    }
    case MissionType::Takedown: {
        if (m.stage == 0) {
            m.objective = "Go to " + place.name;
            if (dPlace < 130.f) {
                m.car = spawnRunner(pc, m.carId);
                if (m.car) { m.stage = 1; m.markerOn = false; m.elapsed = 0; }
            }
            break;
        }
        if (m.stage == 2) {
            // on foot: finish it
            updateCrew(dt, pp);
            Ped* t = peds.find(m.target);
            if (t && !t->alive()) { endMission(true, ""); return; }
            if (!t) { endMission(false, m.targetName + " got away"); return; }
            trackRunner(*t);
            break;
        }
        if (!missionCarAlive()) { endMission(false, m.targetName + " got away"); return; }
        if (m.car->wrecked || m.car->burnTimer >= 0) { endMission(true, ""); return; }
        float d = glm::length(m.car->position() - pp);
        m.objective = "Wreck " + m.targetName + "'s " + m.car->def.name + "  (" + std::to_string((int)d) + " m, condition " +
                      std::to_string((int)(saturate((m.car->health - 250.f) / 850.f) * 100)) + "%)";
        if (!m.alerted) {
            // about to leave: goes when the player gets close, does something, or takes too long
            m.objective = "Get to " + m.targetName + "'s " + m.car->def.name + " before they leave  (" + std::to_string((int)d) + " m)";
            if (d < (current ? 60.f : 28.f) || m.car->health < 1090.f || m.elapsed > 45.f) {
                m.alerted = true; m.elapsed = 0;
                for (auto& e : vehicles) if (e.v.get() == m.car && e.ai) { e.ai->cruise = 1.2f; e.ai->panic = true; e.ai->panicTimer = 1e9f; }
                showToast(m.targetName + " is on the move!", 3.f);
            }
            break;
        }
        m.escape = d > 260.f ? m.escape + dt : 0.f;
        if (m.escape > 8.f) { endMission(false, m.targetName + " got away"); return; }
        // on foot only when the car is no way out any more: wrecked or on its side, boxed in by the player, or stuck for good.
        // Standing in traffic is not enough.
        if (glm::length(m.car->position() - m.anchor) > 4.f || m.elapsed < 4.f) { m.anchor = m.car->position(); m.hold = 0; } else m.hold += dt;
        const bool done = m.car->health < 480.f || (m.car->rotation() * vec3(0, 1, 0)).y < 0.45f;
        if (m.hold > (done ? 1.5f : d < 9.f ? 5.f : 18.f) && d < 120.f && m.car->speed() < 3.f) {
            vec3 at = m.car->doorPosition();
            RayHit g = physics.castRay(at + vec3(0, 2, 0), vec3(0, -1, 0), 8.f, true);
            if (g.hit) at.y = g.point.y;
            m.target = peds.spawnGang(at, 0, W_PISTOL, 0xf0f0f0, 130.f, sexOf(m.targetName));
            m.enemies.push_back(m.target);
            if (Ped* t = peds.find(m.target)) { // out through the door like anybody else
                t->yaw = std::atan2(m.car->forward().x, m.car->forward().z);
                t->transfer = SeatTransfer::make(*m.car, 0, t->pos, t->yaw, false, 0.75f);
                t->pos = vec3(t->transfer.threshold.x, t->pos.y, t->transfer.threshold.z);
                m.left = m.car;
            }
            for (auto& e : vehicles) if (e.v.get() == m.car) { e.ai.reset(); e.v->occupied = false; e.mission = false; }
            m.car = nullptr;
            m.stage = 2; m.alerted = true;
            showToast(m.targetName + " is making a run for it!", 3.f);
        }
        break;
    }
    }
    }

// Glowing rings and light beams: contacts (yellow) when free, the current objective marker while on a job.
void Game::renderMissionMarkers() {
    float t = (float)gameTime;
    auto beam = [&](vec3 p, vec3 col, float radius) {
        float pulse = 0.75f + 0.25f * std::sin(t * 3.f);
        float d = glm::length(p - vec3(cam.pos));
        if (d > 700.f) return;
        mat4 m = glm::translate(mat4(1.f), p + vec3(0, 20.f, 0)) * glm::scale(mat4(1.f), vec3(0.18f + d * 0.0015f, 20.f, 0.18f + d * 0.0015f));
        InstanceData inst = makeInstance(m, cam.pos);
        inst.color = vec4(col, 1);
        inst.params.x = 3.f * pulse;
        if (radius >= 1.2f) renderer->draw(cube, inst, false); // keep the compact on-foot ring clear
        for (int i = 0; i < 16; i++) {
            float a = i * PI / 8.f + t * 0.6f;
            vec3 q = p + vec3(std::sin(a) * radius, 0.08f, std::cos(a) * radius);
            mat4 mm = glm::translate(mat4(1.f), q) * glm::rotate(mat4(1.f), a, vec3(0, 1, 0)) * glm::scale(mat4(1.f), vec3(radius * 0.38f, 0.05f, 0.12f));
            InstanceData ri = makeInstance(mm, cam.pos);
            ri.color = vec4(col, 1);
            ri.params.x = 5.f * pulse;
            renderer->draw(cube, ri, false);
        }
    };
    if (!mission.active) {
        if (wantedStars == 0)
            for (auto& c : contacts) beam(c.pos, c.bigReady() ? vec3(1.f, 0.35f, 0.65f) : vec3(1.f, 0.8f, 0.1f), 1.2f); // pink: the big job
        return;
    }
    if (mission.markerOn) beam(mission.marker, mission.type == MissionType::Robbery ? vec3(1.f, 0.25f, 0.2f) : vec3(1.f, 0.8f, 0.1f), mission.markerR * 0.5f + 0.6f);
}

void Game::drawMissionHud(float W, float H, float s) {
    if (bustedTimer >= 0 || wastedTimer >= 0) return; // one thing at a time
    if (bannerTimer > 0) {
        float k = saturate(bannerTimer / 0.6f) * saturate((5.f - bannerTimer) / 0.4f);
        vec4 col = bannerPassed ? vec4(1.f, 0.82f, 0.2f, k) : vec4(0.9f, 0.2f, 0.15f, k);
        const float by = H * 0.105f; ui::rect(W * 0.5f - 420 * s, by - 16 * s, 840 * s, (bannerSub.empty() ? 84 : 122) * s, vec4(0, 0, 0, 0.42f * k)); // up out of the way of the sights
        ui::text(W * 0.5f, by, bannerTitle.empty() ? (bannerPassed ? "MISSION PASSED" : "MISSION FAILED") : bannerTitle.c_str(), 52 * s, col, 1);
        ui::text(W * 0.5f, by + 64 * s, bannerSub.c_str(), 30 * s, vec4(1, 1, 1, k), 1);
    }
    if (!mission.active) return;
    if (briefTimer > 0 && !inFight()) {
        float k = saturate(briefTimer / 0.5f);
        float bw = std::min(W * 0.7f, 1100 * s);
        ui::rect(W * 0.5f - bw * 0.5f, H * 0.1f, bw, 120 * s, vec4(0, 0, 0, 0.6f * k));
        ui::text(W * 0.5f, H * 0.1f + 14 * s, mission.title.c_str(), 30 * s, vec4(1.f, 0.82f, 0.2f, k), 1);
        // the brief, wrapped
        std::string b = mission.brief, line;
        float y = H * 0.1f + 58 * s;
        float sz = 19 * s;
        std::vector<std::string> words;
        size_t st = 0;
        while (st < b.size()) { size_t e = b.find(' ', st); if (e == std::string::npos) e = b.size(); words.push_back(b.substr(st, e - st)); st = e + 1; }
        for (auto& w : words) {
            std::string tryL = line.empty() ? w : line + " " + w;
            if (ui::textWidth(tryL.c_str(), sz) > bw - 40 * s) { ui::text(W * 0.5f, y, line.c_str(), sz, vec4(1, 1, 1, k), 1); y += sz * 1.4f; line = w; }
            else line = tryL;
        }
        if (!line.empty()) ui::text(W * 0.5f, y, line.c_str(), sz, vec4(1, 1, 1, k), 1);
    }
    // objective line at the bottom, timer at the top
    float sz = 22 * s;
    float tw = ui::textWidth(mission.objective.c_str(), sz);
    ui::rect(W * 0.5f - tw * 0.5f - 14 * s, H - 118 * s, tw + 28 * s, sz + 18 * s, vec4(0, 0, 0, 0.5f));
    ui::text(W * 0.5f, H - 110 * s, mission.objective.c_str(), sz, vec4(1, 1, 1, 1), 1);
    if (mission.timer >= 0) ui::text(W * 0.5f, 18 * s, mmss(mission.timer).c_str(), 34 * s, mission.timer < 15.f ? vec4(1, 0.3f, 0.2f, 1) : vec4(1, 1, 1, 1), 1);
    if (mission.type == MissionType::Robbery && mission.stage == 1) {
        float bw = 360 * s, k = saturate(mission.hold / mission.holdNeed);
        ui::rect(W * 0.5f - bw * 0.5f, H - 150 * s, bw, 16 * s, vec4(0, 0, 0, 0.6f));
        ui::rect(W * 0.5f - bw * 0.5f + 2 * s, H - 148 * s, (bw - 4 * s) * k, 12 * s, vec4(0.3f, 0.85f, 0.35f, 1));
    }
}

// ------------------------------------------------------------------ after a job goes wrong

bool Game::inFight() const {
    return grapple.on || melee.square || violence > 2.f || (!current && aimBlend > 0.4f) || (mission.active && mission.alerted && mission.crewAlive > 0);
}

// Again, from the person who gave the job, or from where it got going: near the place, in a car, patched up.
void Game::retryJob(bool fromCheckpoint) {
    Mission original=jobStart;
    Mission m = fromCheckpoint && cargoSave.visit.loaded ? cargoSave : jobStart;
    if (m.place < 0) return;
    const Retry was = retry;
    clearWanted(nullptr); contactCooldown = 0; bannerTimer = -1;
    playerHealth = 100; if (current) exitVehicle();
    beginMission(m);
    const bool gotCar = fromCheckpoint && m.type == MissionType::Steal && was.stage >= 2;
    const bool freight=fromCheckpoint && m.western && m.visit.loaded;
    const vec3 goal = freight ? world.nearestRoadPoint(m.anchor) : placeCenter(m.place);
    vec3 at = contacts[m.contact].pos; float yaw = 0;
    if (fromCheckpoint && !gotCar) { // on a road, 90 to 150 m short of it
        float best = 1e9f;
        for (auto& e : world.data.edges) {
            const vec2 a = world.data.nodes[e.a].pos, b = world.data.nodes[e.b].pos; const float l = glm::length(b - a);
            if (l < 40.f || e.type == RoadType::Dirt) continue;
            for (float t = 15.f; t < l - 15.f; t += 10.f) {
                const vec2 q = a + (b - a) * (t / l); const float d = glm::length(q - vec2(goal.x, goal.z)), off = std::fabs(d - 115.f);
                if (off < best) { best = off; vec2 dir = (b - a) / l; if (glm::dot(vec2(goal.x, goal.z) - q, dir) < 0) dir = -dir; const vec2 r(-dir.y, dir.x); const vec3 rp = world.nearestRoadPoint(vec3(q.x, goal.y, q.y)); at = vec3(q.x + r.x * 2.6f, rp.y, q.y + r.y * 2.6f); yaw = std::atan2(dir.x, dir.y); }
            }
        }
    } else if (gotCar) { at = world.nearestRoadPoint(goal); at.y += 0.2f; }
    RayHit g = physics.castRay(at + vec3(0, 6, 0), vec3(0, -1, 0), 14.f, true);
    if (g.hit) at.y = g.point.y + 0.05f;
    if (!fromCheckpoint) { player.teleport(at + vec3(0, 0, 3.f), PI); camYaw = PI; return; }
    if (gotCar) { const vec3 to = dropBay(m.dest) - at; yaw = std::atan2(to.x, to.z); }
    for (size_t i = 0; i < vehicles.size();) if (glm::length(vehicles[i].v->position() - at) < 7.f && !vehicles[i].police && !vehicles[i].v->kept) eraseVehicle(vehicles[i].v.get()); else i++;
    const VehicleDef* d = vehicleLib.get(freight ? m.visit.shipment.c_str() : gotCar ? m.carId : was.car.c_str());
    if (!d) d = vehicleLib.get("sedan");
    Vehicle* v = spawnVehicle(*d, at + vec3(0, 0.15f, 0), yaw, gotCar ? d->colors[0] : was.color, -1);
    v->driven = true;
    player.teleport(at + vec3(0, 0.5f, 0), yaw); camYaw = yaw;
    enterVehicle(v); transfer.remaining = 0;
    if(freight){jobStart=original;cargoSave=m;vehicles.back().mission=true;mission.car=v;if(m.western==13 || m.visit.seen || m.visit.noisy)forceWanted(m.western==13?5:2,at);}
    if (gotCar) { vehicles.back().mission = true; mission.car = v; mission.stage = 2; mission.alerted = true; }
    LOGI("retry: %s at %.0f %.0f in %s, stage %d", mission.title.c_str(), at.x, at.z, d->id.c_str(), mission.stage);
}

void Game::initWestern() {
    auto& sites=world.data.landmarks;
    int air=-1,port=-1,isle=-1,landing=-1,belt=-1,oval=-1;
    for(int i=0;i<int(sites.size());i++) {
        const auto& l=sites[i];
        auto d=world.data.districtAt(l.pos.x,l.pos.z);
        if(l.type==LandmarkType::Airstrip) {if(l.pos.x<0)air=i;continue;}
        if(l.type==LandmarkType::Docks && (port<0 || d==District::Port)) port=i;
        if(d==District::Keys && (isle<0 || l.type==LandmarkType::GasStation)) isle=i;
        if(l.name.find("Sawgrass")!=std::string::npos) landing=i;
        if(d==District::Residential && (belt<0 || l.pos.x<sites[belt].pos.x)) belt=i;
        if(d==District::Glades && (oval<0 || l.name.find("Oval")!=std::string::npos || l.name.find("Cove")!=std::string::npos)) oval=i;
    }
    if(air<0) return;
    auto add=[&](int site,int code,const char* name,const char* pitch) {
        if(site<0 || site==air) return;
        Contact c; c.regional=code; c.name=name; c.intro=pitch; c.landmark=site;
        c.pos=sites[site].pos+vec3(code==13 || code==21?-4.f:4.f,0,0);
        c.bigDone=true; c.offers={code==20?MissionType::Steal:code==21?MissionType::Takedown:MissionType::Courier};
        contacts.push_back(c);
    };
    add(landing,10,"Reed","Sawgrass freight. A truck and a clean plate.");
    add(port,11,"Oren","Night freight between the docks and Pelican.");
    add(isle,12,"Maris","Island deliveries. No paperwork.");
    add(port,13,"Vale","One hangar. One truck. A very big cut.");
    add(belt,20,"Dez","Recover a car on the western fringe.");
    add(oval,21,"Pike","Stop a runner in the Glades.");
}

void Game::updateWestern(float dt) {
    auto& m=mission;
    const bool raid=m.western==13;
    if(m.beats.beat==city::Beat::Brief){
        m.marker=contacts[m.contact].pos;m.markerOn=true;m.markerR=5;
        m.objective="Meet "+contacts[m.contact].name+" for the briefing";
        if(!m.beats.advance(dt,glm::length(playerTargetPos()-m.marker)<5,1.2f,city::Beat::Load))return;
    }
    auto stop=[&](vec3 at,const char* task,float radius,float seconds,bool ready) {
        m.marker=at; m.markerOn=true; m.markerR=radius; m.objective=task;
        m.hold=ready && glm::length(playerTargetPos()-at)<radius ? m.hold+dt : 0.f;
        if(m.hold<seconds) return false;
        ++m.stage; m.hold=0; return true;
    };
    if(raid && m.stage<2) {
        bool gate=m.stage==0;
        if(stop(gate?vec3(-1342,1.32f,-670):vec3(-1401,1.32f,-846),
                gate?"Stay at the gate on foot to cut the lock":"Breach Bayou Air Cargo on foot",4,gate?3:5,!current))
            forceWanted(gate?2:4,player.position());
        return;
    }
    auto loading=[&](int index) {
        const auto& l=world.data.landmarks[index];
        return l.type==LandmarkType::Airstrip ? vec3(-1410,1.32f,-846) : world.nearestRoadPoint(l.pos);
    };
    auto bay=[&](int site,bool suitable,bool pickup){
        vec3 at=loading(site),delta=playerTargetPos()-at;
        m.marker=at;m.markerOn=true;m.markerR=11;
        const char* why=city::condition(suitable,current && !current->wrecked && current->health>0,
            current?current->speed():0,glm::length(vec2(delta.x,delta.z)),delta.y,m.markerR);
        m.objective=std::string(pickup?"Load - ":"Unload - ")+(why?std::string(why):
            "hold "+std::to_string(int(m.beats.elapsed*50))+"%");
        if(!m.beats.advance(dt,!why,2.f,pickup?city::Beat::Travel:city::Beat::Done))return false;
        ++m.stage;return true;
    };
    if(m.stage==(raid?2:0)) {
        bool truck=current && (current->def.style=="pickup" || current->def.style=="truck" ||
            current->def.style=="suv" || current->def.body=="pickup" || current->def.id=="suv");
        if(bay(m.place,truck,true)) {
            m.car=current; m.timer=raid?420.f:540.f;
            m.visit.loaded=true;m.visit.shipment=current->def.id;m.anchor=playerTargetPos();
            for(auto& e:vehicles)if(e.v.get()==current)e.mission=true;
            if(raid || m.visit.noisy || m.visit.seen)forceWanted(raid?5:2,playerTargetPos());
            cargoSave=m;cargoSave.car=nullptr;showToast("Checkpoint - cargo secured",2.f);
        }
        return;
    }
    if(!missionCarAlive() || m.car->wrecked) {endMission(false,"Shipment lost");return;}
    if(current!=m.car || wantedStars)m.beats.elapsed=0;
    if(current!=m.car) {m.markerOn=true; m.objective="Return to the shipment"; m.marker=m.car->position(); m.hold=0;return;}
    if(wantedStars) {m.objective="Lose the police"; m.markerOn=false; m.hold=0;return;}
    m.beats.beat=city::Beat::Deliver;
    if(bay(m.dest,true,false))endMission(true,"");
}

