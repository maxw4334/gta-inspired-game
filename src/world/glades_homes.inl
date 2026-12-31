// Two residential loops along each cross street south of the Glades highway.
// Keep node and lot creation out of the city RNG and landmark allocation.
namespace glades_homes {
constexpr float west = -1200.f, north = -540.f, dx = 120.f, dz = 84.f, grade = 1.3f;
constexpr int cols = 2, rows = 3;

bool reserved(vec2 p) {
    return p.x >= west-14 && p.x <= west+cols*dx+14 &&
           p.y >= north-12 && p.y <= north+rows*dz+14;
}

void roads(Gen& g) {
    for (int j=0; j<HM_N; ++j) {
        float z = HM_ORIGIN+j*HM_STEP;
        if (z < north-22 || z > north+rows*dz+22) continue;
        for (int i=0; i<HM_N; ++i) {
            float x = HM_ORIGIN+i*HM_STEP;
            float outside = std::max({west-x, x-west-cols*dx, north-z, z-north-rows*dz});
            if (outside <= 22)
                g.H(i,j) = lerpf(grade, g.H(i,j), smoothstepf(8.f,22.f,outside));
        }
    }
    int id[rows+1][cols+1];
    for (int j=0; j<=rows; ++j) for (int i=0; i<=cols; ++i) {
        int n = g.node({west+i*dx,north+j*dz},grade); // row zero reuses highway nodes
        id[j][i] = n;
        if (!j) continue;
        g.edge(id[j-1][i],n,10.f,RoadType::Street,false);
        if (i) g.edge(id[j][i-1],n,10.f,RoadType::Street,false);
    }
}

// A single-wide with raised skirt, a shallow metal roof and a covered stoop.
// Only the main envelope and roof need to survive distance culling.
void trailer(Gen& g, vec2 p, float front, Rng& r) {
    auto& ch = g.chunk(p);
    const float floor = grade+0.17f;
    const vec3 siding = pick(r, PAL_PASTEL);
    const vec3 trim = r.chance(0.5f) ? rgb(0x3a7774) : rgb(0x984c36);
    auto box = [&](MeshBuilder& m, float x,float y,float z, float a,float b,float c,vec3 color) {
        m.addBox({p.x+x,floor+y,p.y+front*z},{a,b,c},color,MatParams());
    };
    for (MeshBuilder* mesh : {&ch.main,&ch.farMesh}) {
        box(*mesh,0,1.62f,0,7,1.62f,2.15f,siding);
        box(*mesh,0,3.32f,0,7.2f,0.09f,2.36f,rgb(0xc3c4bb));
    }
    addCollisionBox(ch,{p.x,floor+1.7f,p.y},{7,1.7f,2.15f});
    g.footprints.push_back({p,{7,2.15f},siding});
    box(ch.detail,0,0.28f,0,7.02f,0.28f,2.18f,rgb(0x828481));
    box(ch.detail,0,2.86f,0,7.02f,0.09f,2.18f,trim);
    box(ch.detail,1,1.58f,2.17f,0.49f,1.05f,0.05f,trim);
    for (float side : {-1.f,1.f}) for (float x : {-5.f,-2.f,4.6f}) {
        box(ch.detail,x,1.96f,side*2.18f,0.91f,0.59f,0.04f,rgb(0xf2ecdc));
        box(ch.detail,x,1.96f,side*2.23f,0.81f,0.49f,0.02f,rgb(0x354957));
        box(ch.trim,x,1.96f,side*2.26f,0.03f,0.49f,0.02f,rgb(0xf2ecdc));
    }
    box(ch.detail,1,2.7f,3.05f,2.1f,0.08f,1.05f,trim);
    for (float x : {-0.9f,2.9f}) box(ch.detail,x,1.4f,3.9f,0.05f,1.29f,0.05f,rgb(0xe7e4dc));
    for (int n=0;n<3;++n) {
        float z = 2.55f+n*0.66f, half = (3-n)*0.085f;
        box(ch.detail,1,half,z,1.35f,half,0.33f,rgb(0x9d896e));
        addCollisionBox(ch,{p.x+1,floor+half,p.y+front*z},{1.35f,half,0.33f});
    }
    if (r.chance(0.65f)) box(ch.detail,-3,3.63f,0,0.7f,0.22f,0.54f,rgb(0x878882));
}

void lots(Gen& g, uint32_t seed) {
    Rng r(seed+7181u);
    for (int j=0; j<rows; ++j) for (int i=0; i<cols; ++i) {
        vec2 origin(west+i*dx,north+j*dz);
        vec2 mn = origin + vec2(5,j ? 5 : 8), mx = origin+vec2(dx-5,dz-5);
        vec2 mid = (mn+mx)*0.5f, h = (mx-mn)*0.5f;
        auto& ch = g.chunk(mid);
        vec3 slab(mid.x,grade+0.075f,mid.y), half(h.x,0.075f,h.y);
        if (drawnRoom(g,mn,mx,true) < 0.f) stripSlab(g,ch,mn,mx,grade); // somebody drew a road through it
        else {
            ch.main.addBox(slab,half,rgb(0xbcb9ae),MatParams(MAT_SIDEWALK));
            ch.farMesh.addBox(slab,half,rgb(0xbcb9ae),MatParams(MAT_SIDEWALK));
            addCollisionBox(ch,slab,half);
        }
        g.w.sidewalks.push_back({mn+vec2(3),mx-vec2(3),grade+0.15f,District::Residential});
        const bool park = i==0 && j>0;
        const int count = park ? 5 : 4;
        float pitch = (mx.x-mn.x-10)/count;
        for (float side : {-1.f,1.f}) for (int k=0;k<count;++k) {
            float x = mn.x+5+(k+0.5f)*pitch;
            float curb = side<0 ? mn.y : mx.y;
            vec2 a(x-pitch/2,side<0 ? curb+5 : mid.y);
            vec2 b(x+pitch/2,side<0 ? mid.y : curb-5);
            auto& lot = g.chunk((a+b)*0.5f);
            unit(g,a,b,grade,park?"Trailer":"House",false,[&]{
            if (!park) {
                BuildCtx ctx{g,lot,grade,District::Residential,r,mn+vec2(5),mx-vec2(5)};
                buildHouse(ctx,a,b);
            } else {
                vec2 c=(a+b)*0.5f;
                lot.main.addBox({c.x,grade+0.16f,c.y},{pitch/2,0.01f,(b.y-a.y)/2},
                                rgb(0x82904e),MatParams(MAT_TERRAIN));
                lot.lawns.push_back({a,b,grade+0.17f});
                trailer(g,{x,curb-side*r.range(18.f,21.f)},side,r);
                vec3 tree(x-7.9f,grade+0.17f,curb-side*26);
                addPalm(lot,tree,r.range(5.f,9.f),r);
                addCollisionBox(lot,tree+vec3(0,2,0),{0.3f,2,0.3f});
            }
            // Keep front paths clear of the stoop and the public walking loop.
            float driveX = park ? x+5.2f : g.footprints.back().c.x+side*3.84f;
            lot.main.addBox({driveX,grade+0.18f,curb-side*8.5f},{1.75f,0.01f,3.5f},
                            rgb(0xb3aea2),MatParams(MAT_SIDEWALK));
            if (r.chance(0.55f)) g.w.parking.push_back({{driveX,grade+0.19f,curb-side*8.5f},
                                                        side>0 ? 0.f : PI,District::Residential});
            },true);
        }
    }
}
} // namespace glades_homes
