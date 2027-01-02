// Included inside worldgen.cpp after the ordinary town and airfield builders.
#include "airport/terminal.inl"
namespace international {
void reserve(Gen& g){
    for(int j=0;j<HM_N;j++)for(int i=0;i<HM_N;i++){
        float x=HM_ORIGIN+i*HM_STEP,z=HM_ORIGIN+j*HM_STEP;
        float outside=std::max({1450-x,x-1996,-1670-z,z+210});
        if(outside>=24)continue;
        float& y=g.H(i,j);
        y=lerpf(2.f,y,saturate(outside/24));
        if(outside<=0)g.w.district[j*HM_N+i]=uint8_t(District::Port);
    }
    std::vector<int> ids;
    for(auto p:psia::nodes)ids.push_back(g.node({p.x,p.z},p.x==1275?1.8f:2.f));
    for(auto& e:psia::edges){
        auto type=e.type>=2?RoadType::Highway:e.type==1?RoadType::Avenue:RoadType::Street;
        // Round the terminal it goes one way, as at any airport: south past the car park, then north along the doors with the building
        // on the right, where people are set down; the link in the middle leads back for another round. The list has those the other way about.
        const bool loop=&e-psia::edges>=12&&&e-psia::edges<=19, back=&e-psia::edges==20;
        const size_t was=g.w.edges.size();
        g.edge(ids[loop?e.b:e.a],ids[loop?e.a:e.b],loop?12.f:float(e.width),type,e.type==3);
        if(loop||back)for(size_t i=was;i<g.w.edges.size();i++){auto& m=g.w.edges[i];m.oneWay=true;m.lanes=loop?2:1;m.first=loop;m.tier=loop?2:3;}
    }
}
void build(Gen& g,uint32_t seed){
    auto& w=g.w;
    int layer=0;
    for(auto s:psia::slabs){
        float up=2.025f+.001f*layer++-airfield::Y0;
        for(float a=s.x-s.w/2;a<s.x+s.w/2;a+=32)
            airfield::slab(g,a,std::min(a+32,s.x+s.w/2),s.z-s.d/2,s.z+s.d/2,rgb(0x535761),up);
    }
    for(int z=-1590;z<-280;z+=30)
        w.chunkAt(1920,z).main.addBox(vec3(1920,2.07f,z),vec3(.5f,.01f,7),rgb(0xf0f0ea),MatParams());
    for(auto p:psia::hold)
        w.chunkAt(p.x,p.z).main.addBox(vec3(p.x,2.07f,p.z),vec3(.4f,.01f,11),rgb(0xffc020),MatParams());
    for(auto b:psia::boxes){
        auto& ch=w.chunkAt(b.x,b.z);
        vec3 h(b.w/2,b.h/2,b.d/2), c(b.x,2+h.y,b.z);
        if(strcmp(b.id,"psia_fence"))addCollisionBox(ch,c,h); // those stand bay by bay
        psia_look::stand(g,b);
    }
    for(float x:{1573.f,1607.f})for(float z:{-970.f,-816.f})
        for(int n=-15;n<=15;n++)
            w.parking.push_back({vec3(x,2.08f,z+n*3.4f),x<1590?PI*.5f:-PI*.5f,District::Port});
    for(int k:{0,2,3}){
        auto p=psia::pads[k];
        const bool gate=p.kind==4; // at the gate with its nose to the building, the left door under the bridge
        w.air.stands.push_back({p.kind,{gate?1711.8f:p.x,2.1f,p.z},gate?-PI*.5f:PI*.5f,rgb(0xf6f6ef),rgb(0x245081)});
    }
    w.sidewalks.push_back({{1635,-1015},{1639,-765},2.06f,District::Port});
    w.landmarks.push_back({LandmarkType::Airstrip,"PSIA Arrivals",{1637,2.1f,-920},rgb(0x20baca)});
    w.landmarks.push_back({LandmarkType::Airstrip,"PSIA Charter Desk",{1642,2.1f,-630},rgb(0x20baca)});
    Rng r(seed+717);
    for(float x:{1555.f,1605.f}){
        BuildCtx b{g,w.chunkAt(x,-1085),1.85f,District::Port,r};
        vec2 a,z;
        buildLandmark(b,{x-10,-1096},{x+10,-1073},x==1555?LandmarkType::Burger:LandmarkType::Store,a,z,x==1555?0:1,x==1555?"Redeye Burgers":"Jetstream Fitness");
    }
    venueLot(g,1536,1617,-1074.5f,-1060,1570);
    // Which way round the lane goes is in data/venues.json: west side first, or, with the driver next to the building, east side first.
    bool eastFirst=false; { std::string doc; if(loadGameFile("data/venues.json",doc))if(auto j=nlohmann::json::parse(doc,nullptr,false);!j.is_discarded())try{eastFirst=j.at("drive_thru").at("spline").at(1).at(0).get<float>()>1555;}catch(...){} }
    if(eastFirst)driveThru(g,{1565.4f,2,-1085},1,{1546,2,-1085},-1,1570,1540,-1107,-1064);
    else driveThru(g,{1543.4f,2,-1085},-1,{1564,2,-1085},1,1540,1570,-1107,-1064);
}
}
