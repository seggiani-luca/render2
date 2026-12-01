#ifndef DATA_MATERIAL_H
#define DATA_MATERIAL_H

#include "../data.h"
#include "../shader/shader.h"
#include "../texture/texture.h"
#include "../../math/math.h"
#include "../../../lib/glad/glad.h"

// -- material 

// material data type
typedef struct {
	// material shader
	shader* shader;

	// albedo color
	color albedoCol;

	// albedo map 
	texture* albedoMap;
	
	// emission 
	float emission;

	// emission map 
	texture* emissionMap;

	// metallic
	float metallic;

	// metallic map 
	texture* metallicMap;

	// roughness
	float roughness;
	
	// roughness map 
	texture* roughnessMap;
	
	// subsurface color
	color subsurfCol;
} material;

// print material info
void materialPrint(void* dat);

// material handler declarations
DATA_TABLE_DECL(material)

#endif
