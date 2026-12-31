// Run from the repository root against the committed survey.
#include "builder/live.h"
#include "world/worldgen.h"
#include "world/prefabs.h"
#include <cassert>
#include <iostream>
using namespace builder;
int main(){
    auto c=catalog("data/prefabs");
    auto d=load("maps/port_solace",c);
    static WorldData w;
    generateWorld(w,d.seed);
    auto original=snapshot(w,d.seed);
    assert(d.height==original.height && d.rgba==original.rgba);
    size_t n=d.objects.size();
    bool accept=true;
    History h(d,c,[&](const Document&,const Rebuild& r){
        assert(r.dirty&Parking); assert(r.dirty&Collision);
        return accept;
    });
    auto stall=w.parking.at(0);
    Object box{"test1","prop.crate",{stall.pos.x,stall.pos.y,stall.pos.z}};
    assert(h.edit({{},Record(box)}));
    assert(d.objects.size()==n+1);
    assert(!h.edit({{},Record(box)}));
    Object moved=box;moved.position[0]+=2;
    assert(h.edit({Record(box),Record(moved)}));
    assert(!h.edit({Record(box),Record(moved)}));
    accept=false;assert(!h.undo());assert(d.objects.back().position==moved.position);
    accept=true;assert(h.undo());assert(h.undo());assert(h.redo());
    auto& chunk=w.chunkAt(stall.pos.x,stall.pos.z);
    auto nc=chunk.boxes.size(),nv=chunk.main.verts.size(),np=w.parking.size();
    d.pois[0].name="Editor test";
    applyLayout(w,d,c,true);
    assert(chunk.boxes.size()==nc+1 && w.placed.size()==1 && chunk.main.verts.size()==nv);
    assert(w.parking.size()<np && w.landmarks[0].name=="Editor test");
    auto old=d.objects[0];
    assert(h.edit({Record(old),{}}));assert(h.undo());assert(d.objects.front().id==old.id);
    auto mesh=box;mesh.prefab="street.bollard";
    d.pois.push_back({"test-fence","fence","Fence - Watch Repair",{10,1,2}});
    History preview(d,c,live(c,[&](std::unique_ptr<WorldData> stage,const Rebuild& r){
        assert(r.dirty&Navigation);
        assert(stage->landmarks.back().name=="Fence - Watch Repair");
        assert(stage->parking.size()<np);
        assert(stage->placed.size()==1 && stage->placed[0].model=="street.bollard");
        assert(prefabs::model("street.bollard")->near_.verts.size()==30);
        assert(stage->nodeEdges==w.nodeEdges);
        return true;
    }));
    assert(preview.edit({Record(box),Record(mesh)}));
    Path path="builder-test-output";
    if(std::filesystem::exists(path))return 2;
    save(path,d,c);save(path,d,c);
    d.roads.front().a="unknown";
    try{save(path,d,c);return 3;}catch(const std::runtime_error&){}
    assert(load(path,c).roads.front().a!="unknown");
    std::filesystem::remove_all(path);
    std::cout<<"World Builder tests passed\n";
}
