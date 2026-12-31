#pragma once
#include "builder/document.h"
struct WorldData;
namespace builder {
Document snapshot(const WorldData&,uint32_t seed);
void applyLayout(WorldData&,const Document&,const Catalog&,bool beforeUpload);
void prepare(WorldData&,uint32_t seed);
void afterInit(WorldData&,uint32_t seed);
}
