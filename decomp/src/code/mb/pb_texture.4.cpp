// code\mb\pb_texture.cpp, continued: pbLoadLightMaps to pbRemoveAllTextures,
// from the whole-object source (pb_texture_rest.cpp). This unit owns the
// object's .bss; statics.txt exports the statics the asm uses.
// pbLoadLightMaps needs loading_lightmaps static (cl then schedules its store
// after the first model count load), so it lives here.
#define PB_TEXTURE_BSS
#include "pb_texture_rest.cpp"
