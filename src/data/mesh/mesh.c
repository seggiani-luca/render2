#include "data/data.h"           // dataRef, dataTable, dataImport
#include "data/mesh/mesh.h"      // mesh, meshSubmesh, meshSurface
#include "exception/exception.h" // eventLog, throw, xmalloc
#include "math/math.h"           // float3, mat4, quat, transform
#include "render/render.h"       // renderScene, camera, atmosphere
#include "glad/glad.h"           // OpenGL loader & GL types
#include "window/window.h"       // window, winRenderCallback, winUpdate
#include <math.h>                // fabsf, sqrtf, sinf, cosf, tanf
#include <stddef.h>              // size_t, NULL, offsetof
#include <stdio.h>               // FILE, printf, fprintf, fopen
#include <stdlib.h>              // malloc, calloc, realloc, free, exit
#include <string.h>              // memcpy, memset, strcmp, strncpy

// hook into main window
extern window* mainWin;

extern int meshDecode(mesh* mesh, FILE* file);

void meshPrint(void* dat) {
    mesh* msh = (mesh*)dat;

    size_t surfaceCount = 0;
    size_t vertCount = 0;

    for (size_t i = 0; i < msh->submeshCount; i++) {
        meshSubmesh* sm = &msh->submeshes[i];

        surfaceCount += sm->surfaceCount;

        for (size_t j = 0; j < sm->surfaceCount; j++) {
            vertCount += sm->surfaces[j].vertCount;
        }
    }

    printf("Mesh (submeshes: %zu, surfaces: %zu, vertices: %zu)",
        msh->submeshCount, surfaceCount, vertCount);
}

// generates a VBO and VAO for a surface
static void generateGLSurface(meshSurface* surf) {
    // generate VBO
    glGenBuffers(1, &surf->vbo);
    GL_ERR("VBO generation");

    glBindBuffer(GL_ARRAY_BUFFER, surf->vbo);
    GL_ERR("VBO binding");

    glBufferData(
        GL_ARRAY_BUFFER,
        surf->vertCount * sizeof(vertex),
        surf->verts,
        GL_STATIC_DRAW
    );
    GL_ERR("VBO data");

    // generate VAO
    glGenVertexArrays(1, &surf->vao);
    GL_ERR("VAO generation");

    glBindVertexArray(surf->vao);
    GL_ERR("VAO binding");

    // bind VBO to VAO
    glBindBuffer(GL_ARRAY_BUFFER, surf->vbo);
    GL_ERR("VBO to VAO binding");

    // vertex position attribute
    glVertexAttribPointer(
        0, 3, GL_FLOAT, GL_FALSE,
        sizeof(vertex), (void*)offsetof(vertex, x)
    );
    glEnableVertexAttribArray(0);

    // vertex UV attribute
    glVertexAttribPointer(
        1, 2, GL_FLOAT, GL_FALSE,
        sizeof(vertex), (void*)offsetof(vertex, u)
    );
    glEnableVertexAttribArray(1);

    // vertex normal attribute
    glVertexAttribPointer(
        2, 3, GL_FLOAT, GL_FALSE,
        sizeof(vertex), (void*)offsetof(vertex, nx)
    );
    glEnableVertexAttribArray(2);

    // vertex color attribute
    glVertexAttribPointer(
        3, 3, GL_FLOAT, GL_FALSE,
        sizeof(vertex), (void*)offsetof(vertex, r)
    );
    glEnableVertexAttribArray(3);

    // vertex tangent attribute
    glVertexAttribPointer(
        4, 3, GL_FLOAT, GL_FALSE,
        sizeof(vertex), (void*)offsetof(vertex, tx)
    );
    glEnableVertexAttribArray(4);

    // vertex bitangent attribute
    glVertexAttribPointer(
        5, 3, GL_FLOAT, GL_FALSE,
        sizeof(vertex), (void*)offsetof(vertex, bx)
    );
    glEnableVertexAttribArray(5);

    GL_ERR("vertex attribute configuration");
}

// calculates tangent and bitangent vectors for all surfaces
void generateTangentSpace(mesh* msh) {
    for(size_t i = 0; i < msh->submeshCount; i++) {
        meshSubmesh* sm = &msh->submeshes[i];

        for(size_t j = 0; j < sm->surfaceCount; j++) {
            meshSurface* sf = &sm->surfaces[j];

            // compute tangent and bitangent vectors
            for(size_t k = 0; k < sf->vertCount; k += 3) {
                vertex* v1 = &sf->verts[k + 0];
                vertex* v2 = &sf->verts[k + 1];
                vertex* v3 = &sf->verts[k + 2];
                
                // compute delta vectors in 3D and UV space
                float3 edge1 = vecSub3(
                    (float3){v2->x, v2->y, v2->z},
                    (float3){v1->x, v1->y, v1->z}
                );  
                float3 edge2 = vecSub3(
                    (float3){v3->x, v3->y, v3->z},
                    (float3){v1->x, v1->y, v1->z}
                );
                float2 deltaUV1 = {
                    v2->u - v1->u,
                    v2->v - v1->v
                };
                float2 deltaUV2 = {
                    v3->u - v1->u,
                    v3->v - v1->v
                };

                // inverse denominator
                float det = deltaUV1.x * deltaUV2.y -
                            deltaUV2.x * deltaUV1.y;    
                if(fabsf(det) < 1e-8f) continue;
    
                float f = 1.0f / det;
                
                // tangent calculation
                float tx = f * (deltaUV2.y * edge1.x - deltaUV1.y * edge2.x);
                float ty = f * (deltaUV2.y * edge1.y - deltaUV1.y * edge2.y);
                float tz = f * (deltaUV2.y * edge1.z - deltaUV1.y * edge2.z);
                
                // bitangent calculations
                float bx = f * (-deltaUV2.x * edge1.x + deltaUV1.x * edge2.x);
                float by = f * (-deltaUV2.x * edge1.y + deltaUV1.x * edge2.y);
                float bz = f * (-deltaUV2.x * edge1.z + deltaUV1.x * edge2.z);

                // accumulate on all vertices of triangle
                for(int i = 0; i < 3; i++) {
                    vertex* v = &sf->verts[k + i];
                
                    v->tx = tx;
                    v->ty = ty;
                    v->tz = tz;
                
                    v->bx = bx;
                    v->by = by;
                    v->bz = bz;
                }
            }

            // go through, normalizing contributions
            for(size_t k = 0; k < sf->vertCount; k++) {
                vertex* v = &sf->verts[k];
            
                float3 N = {v->nx, v->ny, v->nz};
                float3 T = {v->tx, v->ty, v->tz};
                float3 B_old = {v->bx, v->by, v->bz};
            
                // re-orthogonalize after transformation
                T = vecNormalized3(vecSub3(T, vecMul3(N, vecDot3(N, T))));
                float3 B = vecNormalized3(vecCross3(N, T));
                
                // preserve handedness
                if(vecDot3(B, B_old) < 0.0f)
                    B = vecMul3(B, -1.0f);
            
                v->tx = T.x; v->ty = T.y; v->tz = T.z;
                v->bx = B.x; v->by = B.y; v->bz = B.z;
            }
        }
    }
}

// generates OpenGL objects for all surfaces
void generateGLMeshes(mesh* msh) {
    // move to main window context
    GLFWwindow* old = glfwGetCurrentContext();
    glfwMakeContextCurrent(mainWin->gl);

    for(size_t i = 0; i < msh->submeshCount; i++) {
        meshSubmesh* sm = &msh->submeshes[i];

        for(size_t j = 0; j < sm->surfaceCount; j++) {
            generateGLSurface(&sm->surfaces[j]);
        }
    }

    // unbind and restore context
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glfwMakeContextCurrent(old);
}

// destroys OpenGL objects for a surface
static void destroyGLSurface(meshSurface* surf) {
    glDeleteBuffers(1, &surf->vbo);
    glDeleteVertexArrays(1, &surf->vao);

    surf->vbo = 0;
    surf->vao = 0;
}

// destroys OpenGL objects for all surfaces
void destroyGLMeshes(mesh* msh) {
    GLFWwindow* old = glfwGetCurrentContext();
    glfwMakeContextCurrent(mainWin->gl);

    for(size_t i = 0; i < msh->submeshCount; i++) {
        meshSubmesh* sm = &msh->submeshes[i];

        for(size_t j = 0; j < sm->surfaceCount; j++) {
            destroyGLSurface(&sm->surfaces[j]);
        }
    }

    glfwMakeContextCurrent(old);
}

// frees mesh CPU-side allocations
static void freeMeshData(mesh* msh) {
    if(!msh) return;

    for(size_t i = 0; i < msh->submeshCount; i++) {
        meshSubmesh* sm = &msh->submeshes[i];

        for(size_t j = 0; j < sm->surfaceCount; j++) {
            free(sm->surfaces[j].verts);
        }

        free(sm->surfaces);
    }

    free(msh->submeshes);
}

void* mesh_import(FILE* file) {
    // initialize mesh
    mesh* new_mesh = xmalloc(sizeof(mesh));
    memset(new_mesh, 0, sizeof(mesh));

    if(!meshDecode(new_mesh, file)) {
        eventLog(ERROR, IO, "Couldn't parse mesh");
        freeMeshData(new_mesh);
        free(new_mesh);
        return NULL;
    }

    // generate tangent space
    generateTangentSpace(new_mesh);

    // generate OpenGL buffers
    generateGLMeshes(new_mesh);

    return new_mesh;
}

void mesh_free(void* dat) {
    if (!dat) return;

    mesh* msh = (mesh*)dat;

    // free OpenGL objects
    destroyGLMeshes(msh);

    // free CPU-side allocations
    freeMeshData(msh);
    free(msh);
}

meshSubmesh* meshSubmeshGet(mesh* m, int idx) {
    if(!m) return NULL;
    if(m->submeshCount== 0) return NULL;
    if(idx < 0) idx = 0;
    if((size_t)idx >= m->submeshCount) idx = m->submeshCount - 1;

    return &m->submeshes[idx];
}

meshSurface* meshSurfaceGet(meshSubmesh* sm, int idx) {
    if(!sm) return NULL;
    if(sm->surfaceCount== 0) return NULL;
    if(idx < 0) idx = 0;
    if((size_t)idx >= sm->surfaceCount) idx = sm->surfaceCount - 1;

    return &sm->surfaces[idx];
}

// mesh handler implementations
DATA_TABLE_IMPL(mesh)
