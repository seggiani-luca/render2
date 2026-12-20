#ifndef DATA_MATERIAL_H
#define DATA_MATERIAL_H

#include "../data.h"
#include "../shader/shader.h"
#include "../texture/texture.h"
#include "../../math/math.h"
#include "../../../lib/glad/glad.h"

// -- material 

// material blend mode
typedef enum {
    BLEND_OPAQUE,
    BLEND_TRANSPARENT
} blendMode;

// material data type
typedef struct {
    // material shader
    shader* shader;

    // blend mode
    blendMode blend;

    // opacity
    float opacity;

    // albedo color
    color albedoCol;

    // albedo map 
    texture* albedoMap;
    
    // emission 
    float emission;

    // emission map 
    texture* emissionMap;

    // metallic
    color metallic;

    // metallic map 
    texture* metallicMap;

    // roughness
    color roughness;
    
    // roughness map 
    texture* roughnessMap;
        
    // subsurface color
    color subsurfCol;
    
    // normal map 
    texture* normalMap;
    
    // occlusion map 
    texture* occlusionMap;
} material;

// print material info
void materialPrint(void* dat);

// material handler declarations
DATA_TABLE_DECL(material)

#endif
