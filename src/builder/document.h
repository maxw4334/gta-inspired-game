#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#include <variant>
#include <optional>
#include <map>
#include <set>
#include <memory>

namespace builder {
using Id=std::string;
using V3=std::array<float,3>; // metres, +Y up
using Rect=std::array<float,4>; // minX,minZ,maxX,maxZ
struct Node { Id id; V3 position; int control=0; std::string junction; float radius=16; bool operator==(const Node&)const=default; };
struct Road {
    Id id,a,b;
    V3 c1,c2; // absolute cubic Bezier handles
    int tier=4, surface=0;
    float width=7;
    bool bridge=false,tunnel=false;
    Id kind;
    int toll=-1; bool gate=false; float divider=4.6f;
    Id street_id;
    bool operator==(const Road&)const=default;
};
struct Street {
    Id id,root_name,suffix,display_name,route_code,district_id,tts_clip_id;
    bool is_user_locked=false;
    bool operator==(const Street&)const=default;
};
using Streets=std::map<Id,Street>;
struct Network { std::vector<Node> nodes; std::vector<Road> roads; std::optional<Streets> names; };
struct Entrance { Id segment; float t; };
struct PolygonArea {
    Id id,kind;
    Entrance entrance;
    std::vector<std::array<float,2>> boundary;
    Id surface;
};
struct DistrictRow {
    Id id; std::string name; int index;
    std::string style;
    std::map<Id,float> prefab_weights;
    std::set<Id> exclude;
    float sand_day=1, sand_evening=1, sand_night=1;
};
struct ArrivalWindow {
    int start_minute=1080,end_minute=1380,interval_minutes=30;
    bool operator==(const ArrivalWindow&) const = default;
};
struct Mooring {
    Id id;
    V3 offset{}; // local metres, +Y up, relative to owner
    float yaw=0;
    std::optional<ArrivalWindow> arrivals;
    bool operator==(const Mooring&) const = default;
};
struct Features {
    std::string interior_type="none";
    std::vector<Id> roof_features;
    std::vector<Mooring> boat_moorings;
    bool operator==(const Features&) const = default;
};
struct Parcel { Id id; Rect bounds,frontYard,backYard; };
struct Object {
    Id id,prefab;
    V3 position{},rotation{},scale{1,1,1}; // degrees XYZ
    bool baked=false;
    std::string tag; // what it is in the game: "safehouse", or the name of a fence ("Fence - Island Storage")
    Features features;
};
struct Poi {
    Id id,kind;
    std::string name;
    V3 position;
    int subtype=0;
    bool robbable=false;
    std::vector<Id> missions;
    Features features;
};
struct Prefab {
    Id id,category,recipe,mesh,collision;
    V3 min,max;
    bool placeable=true;
    std::vector<V3> vertices;
    std::vector<std::array<uint32_t,4>> faces; // ABC and 0xRRGGBB
};
struct Transform { V3 position{},rotation{}; };
struct Overlay {
    std::set<Id> deleted;
    std::map<Id,Transform> transforms;
};
struct Document {
    Overlay overlay;
    std::vector<PolygonArea> polygon_areas;
    std::string psia;
    std::string name="port_solace";
    uint32_t seed=1337;
    int side=1024;
    std::vector<Node> nodes;
    std::vector<Road> roads;
    std::vector<DistrictRow> districts;
    Streets streets;
    std::vector<Id> streetGaps;
    std::vector<Parcel> parcels;
    std::vector<Object> objects;
    std::vector<Poi> pois;
    std::vector<uint16_t> height; // centimetres + 32768
    std::vector<uint8_t> rgba; // land, beach, water, district index
};
using Catalog=std::map<Id,Prefab>;
using Path=std::filesystem::path;
Catalog catalog(const Path& directory);
void validate(const Document&,const Catalog&);
Document load(const Path&,const Catalog&);
void save(const Path&,const Document&,const Catalog&);

using Record=std::variant<Node,Road,DistrictRow,Parcel,Object,Poi,Overlay,Network,PolygonArea>;
struct Change { std::optional<Record> before,after; size_t index=size_t(-1); };
enum Dirty : unsigned { Visual=1, Collision=2, Parking=4, Navigation=8, Traffic=16, Gameplay=32 };
namespace planning { struct Bake; }
struct Rebuild { unsigned dirty; Change change; std::shared_ptr<const planning::Bake> plan; };
// Callback runs at a simulation safe point. On rejection leave the running scene intact.
using Apply=std::function<bool(const Document&,const Rebuild&)>;
class History {
    Document& doc;
    const Catalog& assets;
    Apply apply;
    std::vector<Change> commands;
    size_t cursor=0;
    bool run(const Change&);
public:
    History(Document& d,const Catalog& c,Apply a):doc(d),assets(c),apply(std::move(a)){}
    bool edit(Change);
    bool renameStreet(const Id&,Id root,Id suffix,bool lock=true);
    bool ReplaceRoadSegment(const Id&,const Id&);
    bool Stamp(const Path& table,const Id& type,const Id& prefix,V3 center,Id snap={},float scale=1,float degrees=0);
    bool DeleteObject(const Id&);
    bool MoveObject(const Id&,V3 position,V3 rotation);
    bool BulldozeRegion(Rect bounds,unsigned filterMask=7);
    bool undo();
    bool redo();
};
}
