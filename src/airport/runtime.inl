// Game binding. Only the scheduler owns scripted motion. Taking a seat releases
// that ownership permanently, leaving the normal flight/vehicle controls in charge.
void Game::updateAirport(float dt) {
    auto& a=airport;
    if(!air.stocked || !renderer || dt<=0)return;
    if(!a.ready){
        bool present=false;
        for(auto& s:world.data.air.stands)present|=s.at.x>1686;
        if(!present)return;
        a.ready=true;
        for(int i=0;i<6;i++){
            auto& m=a.ground[i];m.at=psia::routes[i].path[0];
            if(i<3)m.wait=16.f*i;
        }
        for(int i=0;i<8;i++)a.travelers[i].at={1635.f,-985.f+18*i};
    }
    vec3 pp=playerTargetPos();
    bool service=false;
    for(auto& e:vehicles)if(e.v.get()==current){
        e.airportDriver=false;
        service=e.airportRole>=psia::Tug && e.airportRole<=psia::Patrol;
    }
    auto alarm=a.security.tick(dt,pp.x,pp.y,pp.z,a.cleared,service);
    if(alarm==psia::Alarm::Warn)showToast("Restricted airside - leave within 8 seconds",4.f);
    if(alarm==psia::Alarm::Wanted)forceWanted(2,pp);

    auto& d=a.dispatch;
    if(a.scheduled && (a.scheduled==current || a.scheduled->wrecked || a.scheduled->driven)){
        // A captured flight is now a spare, never respawn it in midair.
        for(auto& p:air.fleet)if(p.v.get()==a.scheduled)p.extra=true;
        a.scheduled=nullptr; d.transfer();
    }
    auto& f=d.active;
    auto blocks=[&](vec3 at){
        if(at.y>14)return false;
        if(std::abs(at.x-1920)<24 && at.z>=-1610 && at.z<=-270)return true;
        if(f.phase==psia::Off || f.phase==psia::Final){
            auto p=psia::pads[f.phase==psia::Off?(d.sequence%2?4:1):f.pad];
            return std::hypot(at.x-p.x,at.z-p.z)<32;
        }
        return f.phase!=psia::Dwell && std::hypot(at.x-f.x,at.z-f.z)<21;
    };
    bool blocked=blocks(pp);
    for(auto& p:air.fleet)if(p.v.get()!=a.scheduled)blocked|=blocks(p.v->position());
    for(auto& e:vehicles)blocked|=blocks(e.v->position());
    d.tick(dt,blocked);
    if(f.phase==psia::Off && a.scheduled){
        for(size_t i=0;i<air.fleet.size();i++)if(air.fleet[i].v.get()==a.scheduled){dropPlane(i);break;}
        a.scheduled=nullptr;
    } else if(f.phase!=psia::Off){
        int k=psia::pads[f.pad].kind;
        vec3 at(f.x,f.y,f.z);
        if(!a.scheduled)a.scheduled=makePlane(k,at,f.yaw,rgb(0xf5f5f0),rgb(0x1774ac),false);
        auto q=glm::angleAxis(f.yaw,vec3(0,1,0));
        a.scheduled->place(at+q*vec3(0,0,planeOrigin(k).z),f.yaw);
    }

    // Stream service traffic in the same radius as ordinary parked vehicles.
    constexpr const char* types[]={"taxi","van","sedan","micro","boxtruck","suv"};
    for(int i=0;i<6;i++){
        auto& m=a.ground[i];
        auto& r=psia::routes[i];
        Vehicle* v=nullptr;
        for(auto& e:vehicles)if(e.airportRole==i){
            if(e.airportDriver && !e.v->driven && !e.v->wrecked)v=e.v.get();
            else if(e.v->driven || e.v->wrecked)e.airportDriver=false;
        }
        vec3 here(m.at.x,2.08f,m.at.z);
        auto next=m;next.tick(r,dt);
        vec3 target(next.at.x,2.08f,next.at.z);
        auto close=[&](vec3 p,float radius){
            vec3 delta=target-here;
            return glm::length(p-target)<radius && glm::dot(p-here,delta)>=0;
        };
        bool stop=close(pp,4);
        for(auto& e:vehicles)if(e.v.get()!=v && close(e.v->position(),7))stop=true;
        if(!stop || m.wait>0)m=next;
        if(!v && !stop && m.wait<=0 && glm::length(pp-here)<205){
            if(auto* def=vehicleLib.get(types[i])){
                v=spawnVehicle(*def,here,m.yaw,def->colors.front(),-1);
                vehicles.back().airportRole=i;vehicles.back().airportDriver=true;
            }
        }
        if(v)v->place({m.at.x,2.08f,m.at.z},m.yaw);
    }
    for(int i=0;i<8;i++){
        auto& m=a.travelers[i];
        vec3 at(m.at.x,2.08f,m.at.z);
        auto* p=peds.find(a.ids[i]);
        if(p && glm::length(pp-p->pos)>240){peds.remove(a.ids[i]);a.ids[i]=0;continue;}
        if(!p && glm::length(pp-at)<125){
            a.ids[i]=peds.spawnActor(at,m.yaw);p=peds.find(a.ids[i]);
        }
        if(!p || !p->alive() || p->state!=Ped::Police)continue;
        if(glm::length(pp-p->pos)>2)m.tick(psia::routes[psia::Traveler],dt);
        vec3 delta=vec3(m.at.x,p->pos.y,m.at.z)-p->pos;
        p->drive=delta/std::max(dt,glm::length(delta)/1.5f);
        p->yaw=m.yaw;
    }
    // A customer turns off the terminal loop and waits at both drive-thru stops.
    const auto& site=cityData.venue;
    if(site.enabled && glm::length(pp-vec3(1555,2,-1085))<170){
        for(int i=0;i<4;i++){
            vec3 mark=i==0?vec3(1605,2.05f,-1085):vec3(1555,2.05f,-1090+1.65f*i);
            auto* actor=peds.find(a.patrons[i]);
            if(!actor && glm::length(pp-mark)>8){
                a.patrons[i]=peds.spawnActor(mark,PI);actor=peds.find(a.patrons[i]);
            }
            if(!actor || !actor->alive() || actor->state!=Ped::Police)continue;
            if(i==0)actor->pose.crouch=.42f*(1.f+std::sin(float(gameTime)*2.6f));
            else {
                mark.z+=std::fmod(float(gameTime),12.f)*.115f;
                auto diff=mark-actor->pos;diff.y=0;
                actor->drive=diff/std::max(.8f,glm::length(diff));
            }
        }
        VehicleEntry* guest=nullptr;
        for(auto& e:vehicles)if(e.airportRole==6)guest=&e;
        if(guest && (guest->v->driven || guest->v->wrecked)){
            guest->airportRole=-1;guest=nullptr;foodDelay=50;
        }
        auto clear=[&](vec3 p){
            if(glm::length(p-pp)<5)return false;
            for(auto& e:vehicles)if(&e!=guest && glm::length(p-e.v->position())<6)return false;
            return true;
        };
        if(!guest && (foodDelay-=dt)<=0){
            auto start=site.sample(0);vec3 p(start.x,2.08f,start.z);
            if(auto car=vehicleLib.get("dew");car && clear(p) && glm::length(pp-p)>12){
                spawnVehicle(*car,p,PI,car->colors.front(),-1);
                guest=&vehicles.back();guest->airportRole=6;foodTrip=0;foodWait=0;
            }
        }
        if(guest && foodTrip<6){
            float next=std::min(6.f,foodTrip+dt*.18f);
            if(foodTrip<1 && next>1)next=1;
            if(foodTrip<5 && next>5)next=5;
            auto p=site.sample(next),before=site.sample(foodTrip);
            vec3 at(p.x,2.08f,p.z);
            if(foodWait>0)foodWait-=dt;
            else if(clear(at)){
                guest->v->place(at,std::atan2(p.x-before.x,p.z-before.z));
                foodTrip=next;
                if(next==1 || next==5)foodWait=5;
            }
        }
        if(guest && foodTrip>=6 && glm::length(pp-guest->v->position())>45 &&
           glm::dot(guest->v->position()-vec3(cam.pos),cam.forward)<0){
            eraseVehicle(guest->v.get());foodDelay=60;
        }
    }else {
        for(auto& id:a.patrons)if(id){peds.remove(id);id=0;}
    }
}

bool Game::visitVenue(float dt,bool use){
    player.conditioning=.1f*gym.cardio;
    auto& site=cityData.venue;
    if(!airport.ready || !site.enabled)return false;
    vec3 at=playerTargetPos();
    city::Point here{at.x,at.z};
    bool active=wastedTimer<0 && bustedTimer<0 && !flight.active && shopOpen<0 && at.y<6 && at.y>0;
    meal.tick(dt,current && active && transfer.remaining<=0);
    int zone=!active || current?0:city::distance(here,site.cardio)<1.55f?1:city::distance(here,site.bag)<1.55f?2:0;
    if(gym.tick(dt,zone,use)){
        showToast(zone==1?"Cardio complete - endurance improved":"Bag work complete - striking improved",2.f);
    }
    if(zone && use){
        showToast(gym.cooldown>0?"Rest between sets":"Stay at the station for 6 seconds",2.f);
        return true;
    }
    if(use && current && active){
        if(auto msg=meal.use(site,here,current->speed(),money,playerHealth)){
            showToast(msg,2.f);return true;
        }
    }
    return false;
}
