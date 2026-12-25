#ifndef DATA_MESH_H
#define DATA_MESH_H

#include "data/data.h"       // dataRef, dataTable, dataImport
#include "spatial/spatial.h" // aabb, spatialBvh, spatialIndex, dirt
#include "glad/glad.h"       // OpenGL loader & GL types
#include <stddef.h>          // size_t, NULL, offsetof

// -- meshes 

// size of submesh name
#define MESH_NAME_SIZ 64

// vertex data type (mirrors OpenGL)
typedef struct {
    float x, y, z;    // position
    float u, v;       // UV
    float nx, ny, nz; // normal
    float tx, ty, tz; // tangent
    float bx, by, bz; // bitangent
    float r, g, b;    // color
} vertex;

// surface data type, that is a range of vertices that use the same material 
typedef struct meshSurface {
    // name of surface 
    char name[MESH_NAME_SIZ];
    
    // array of vertices
    vertex* verts;

    // number of vertices
    size_t vertCount;
    
    // capacity for vertices (for dynamic relocation) 
    size_t vertCapacity;

    // OpenGL VAO
    GLuint vao;

    // OpenGL VBO
    GLuint vbo;
} meshSurface;

// submesh data type, that is a range of surfaces (a subobject of a mesh) 
typedef struct meshSubmesh {
    // name of submesh
    char name[MESH_NAME_SIZ];

    // array of surfaces
    meshSurface* surfaces;

    // number of surfaces
    size_t surfaceCount;

    // submesh bounds
    aabb bounds;
} meshSubmesh;

// mesh data type. that is a range of submeshes
typedef struct {
    // array of submeshes 
    meshSubmesh* submeshes;

    // number of submeshes 
    size_t submeshCount;
} mesh;

// get submesh of mesh
meshSubmesh* meshSubmeshGet(mesh* m, int idx);

// get surface of submesh
meshSurface* meshSurfaceGet(meshSubmesh* sm, int idx);

// print mesh info
void meshPrint(void* dat);

// mesh handler declarations
DATA_TABLE_DECL(mesh)

#endif
