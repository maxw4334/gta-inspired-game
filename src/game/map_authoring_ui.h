#pragma once
// Include after imgui_stdlib.h. Only applied changes are persisted.
#include "game/map_authoring.h"
namespace map_authoring {
struct Panel {
    Plan plan;
    Job draft;
    int editing=-1, picking=0;
    bool open=false, loaded=false, error=false, placed=false;
    Point junction;
    bool selected=false;
    std::vector<Plan> undo,redo;
    void load(){
        if(loaded)return;
        loaded=true; error=!read(plan);
    }
    template<class W> bool pick(const W& w,Point pos){
        if(!open || !picking)return false;
        if(picking==1){
            selected=false;
            float best=24*24;
            for(auto& n:w.nodes){
                if(n.ring || n.degree<3 || std::abs(n.y-pos.y)>4)continue;
                float x=n.pos.x-pos.x,z=n.pos.y-pos.z,d=x*x+z*z;
                if(d<best){junction={n.pos.x,n.y,n.pos.y};best=d;selected=true;}
            }
        }else{draft.start=pos;placed=true;}
        picking=0;
        return true;
    }
    void reset(){draft={};editing=-1;placed=false;picking=0;}
    template<class W,class Apply,class Say,class Mark>
    void draw(const W& w,bool busy,Apply apply,Say say,Mark mark){
        if(!open){picking=0;return;}
        load();
        ImGui::SetNextWindowSize({390,530},ImGuiCond_FirstUseEver);
        if(!ImGui::Begin("Signals and missions",&open)){ImGui::End();return;}
        if(error){ImGui::TextWrapped("Cannot read authoring.v1. No changes written.");ImGui::End();return;}
        auto commit=[&](Plan next,int direction=0){
            if(!save(next)){say("Check names, payment, locations and file permissions");return;}
            if(direction<0){redo.push_back(plan);undo.pop_back();}
            else{
                undo.push_back(plan);
                if(undo.size()>50)undo.erase(undo.begin());
                if(direction>0)redo.pop_back();else redo.clear();
            }
            plan=std::move(next);reset();apply();
        };
        ImGui::TextWrapped("Apply saves these edits separately and rebuilds the city. Save road changes with the main Save button.");
        ImGui::BeginDisabled(busy);
        ImGui::BeginDisabled(undo.empty());
        if(ImGui::Button("Undo applied edit"))commit(undo.back(),-1);
        ImGui::EndDisabled();ImGui::SameLine();ImGui::BeginDisabled(redo.empty());
        if(ImGui::Button("Redo"))commit(redo.back(),1);
        ImGui::EndDisabled();
        if(ImGui::CollapsingHeader("Intersection controls",ImGuiTreeNodeFlags_DefaultOpen)){
            if(ImGui::Button("Pick junction"))picking=1;
            ImGui::TextWrapped("Click a three-way or larger intersection. Circles always yield on entry.");
            if(selected){
                mark(junction,"Junction");
                const char* names[]={"Automatic","Traffic lights","All-way stop"};
                ImGui::Text("%.0f, %.0f   %s",junction.x,junction.z,names[plan.modeAt(junction)]);
                for(int i=0;i<3;i++){
                    if(i)ImGui::SameLine();
                    if(ImGui::Button(names[i])){Plan p=plan;p.set(junction,i);commit(std::move(p));}
                }
            }
        }
        if(ImGui::CollapsingHeader("Missions",ImGuiTreeNodeFlags_DefaultOpen)){
            if(ImGui::Button("New mission"))reset();
            for(int i=0;i<int(plan.jobs.size());++i){
                const auto& j=plan.jobs[i];mark(j.start,j.title.c_str());
                ImGui::PushID(i);
                if(ImGui::Selectable(j.title.c_str(),editing==i)){
                    editing=i;draft=j;placed=true;picking=0;
                }
                ImGui::PopID();
            }
            if(ImGui::Button(placed?"Move start":"Place start"))picking=2;
            if(placed){ImGui::SameLine();ImGui::Text("%.0f, %.0f",draft.start.x,draft.start.z);mark(draft.start,"Start");}
            ImGui::InputText("Contact",&draft.contact);
            ImGui::InputText("Title",&draft.title);
            const char* types[]={"Hit","Steal and deliver","Hold-up","Courier","Takedown","Turf war"};
            if(ImGui::Combo("Type",&draft.type,types,6)){draft.source={};draft.dest={};}
            auto choose=[&](const char* label,Site& s,bool dest){
                if(ImGui::BeginCombo(label,s.name.empty()?"Choose a place":s.name.c_str())){
                    int id=0;
                    for(auto& l:w.landmarks){
                        if(!eligible(draft.type,l.type,dest))continue;
                        ImGui::PushID(id++);
                        std::string row=l.name+" ("+std::to_string(int(l.pos.x))+", "+std::to_string(int(l.pos.z))+")";
                        if(ImGui::Selectable(row.c_str()))s=site(l);
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
                if(!s.name.empty())mark(s.pos,label);
                return resolve(w.landmarks,s)>=0;
            };
            bool ready=choose("Objective",draft.source,false);
            if(draft.delivery())ready=choose("Delivery",draft.dest,true)&&ready;
            ImGui::InputInt("Payout",&draft.pay,100,1000);
            ImGui::TextWrapped("Briefing (leave blank for the generated briefing)");
            ImGui::InputTextMultiline("##brief",&draft.brief,{-1,90});
            ImGui::BeginDisabled(!placed || !ready || !draft.valid());
            if(ImGui::Button("Apply mission")){
                Plan p=plan;
                if(editing<0)p.jobs.push_back(draft);else p.jobs[editing]=draft;
                commit(std::move(p));
            }
            ImGui::EndDisabled();
            if(editing>=0){
                ImGui::SameLine();
                if(ImGui::Button("Remove mission")){
                    Plan p=plan;p.jobs.erase(p.jobs.begin()+editing);commit(std::move(p));
                }
            }
        }
        if(picking){
            ImGui::TextWrapped(picking==1?"Click an intersection":"Click walkable ground for the contact");
            if(ImGui::Button("Cancel placement"))picking=0;
        }
        ImGui::EndDisabled();
        ImGui::End();
    }
};
}
