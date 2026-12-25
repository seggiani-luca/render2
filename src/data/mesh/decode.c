#include "data/decode.h"         // key-value line parsing helpers
#include "data/mesh/mesh.h"      // mesh, meshSubmesh, meshSurface
#include "exception/exception.h" // eventLog, throw, xmalloc
#include "math/math.h"           // float3, mat4, quat, transform
#include <ctype.h>               // ctype.h
#include <math.h>                // fabsf, sqrtf, sinf, cosf, tanf
#include <stdio.h>               // FILE, printf, fprintf, fopen
#include <stdlib.h>              // malloc, calloc, realloc, free, exit
#include <string.h>              // memcpy, memset, strcmp, strncpy

// size of OBJ file line
#define MESH_LINE_SIZ 4096

// max n-gon vertices
#define MAX_NGON_VERTS 16

// steps for vertex buffer increase
#define VERTEX_SIZE_STEP 128 

// -- helpers

// parses an OBJ line for a given key, updating vertex / color buffer if needed 
static inline int parseVertexKey(
    char* line,
    const char* key,
    int* cur,
    float* vBuf,
    float* cBuf
) {
    // only if key matches
    line = checkKey(line, key);
    if(!line) return 0;

    // default values
    float x, y, z;
    float r = 1.0f, g = 1.0f, b = 1.0f;

    // parse line
    int count = sscanf(line, "%f %f %f %f %f %f",
                       &x, &y, &z, &r, &g, &b);

    if(count < 3) return 0;

    // write buffer
    vBuf[*cur]     = x;
    vBuf[*cur + 1] = y;
    vBuf[*cur + 2] = z;

    cBuf[*cur]     = count >= 6 ? r : 1.0f;
    cBuf[*cur + 1] = count >= 6 ? g : 1.0f;
    cBuf[*cur + 2] = count >= 6 ? b : 1.0f;

    // advance buffer
    *cur += 3;

    return 1;
}

// resolves positive and negative OBJ indices
static int resolveIndex(int idx, int count) {
    if(idx > 0) return idx - 1;
    if(idx < 0) return count + idx;
    return -1;
}

// parses an OBJ face vertex: v, v/t, v//n or v/t/n
static int parseFaceVertex(
    char* ptr,
    int* v,
    int* t,
    int* n,
    int* offset
) {
    *t = 0;
    *n = 0;
    *offset = 0;

    if(sscanf(ptr, "%d/%d/%d%n", v, t, n, offset) == 3)
        return 1;

    if(sscanf(ptr, "%d//%d%n", v, n, offset) == 2)
        return 1;

    if(sscanf(ptr, "%d/%d%n", v, t, offset) == 2)
        return 1;

    if(sscanf(ptr, "%d%n", v, offset) == 1)
        return 1;

    return 0;
}

// finds a submesh by name, creating it if necessary
static meshSubmesh* findSubmesh(mesh* msh, const char* name) {
    for(size_t i = 0; i < msh->submeshCount; i++) {
        if(!strcmp(msh->submeshes[i].name, name))
            return &msh->submeshes[i];
    }

    msh->submeshes = xrealloc(
        msh->submeshes,
        sizeof(meshSubmesh) * (msh->submeshCount + 1)
    );

    meshSubmesh* sm = &msh->submeshes[msh->submeshCount++];
    memset(sm, 0, sizeof(meshSubmesh));
    snprintf(sm->name, sizeof(sm->name), "%s", name);
    
    return sm;
}

// finds a surface by name, creating it if necessary
static meshSurface* findSurface(
    meshSubmesh* sm,
    const char* name
) {
    // remove "<submesh name>_" prefix when present
    size_t prefixLen = strlen(sm->name);

    if(!strncmp(name, sm->name, prefixLen) && name[prefixLen] == '_')
        name += prefixLen + 1;

    for(size_t i = 0; i < sm->surfaceCount; i++) {
        if(!strcmp(sm->surfaces[i].name, name))
            return &sm->surfaces[i];
    }

    sm->surfaces = xrealloc(
        sm->surfaces,
        sizeof(meshSurface) * (sm->surfaceCount + 1)
    );

    meshSurface* surf = &sm->surfaces[sm->surfaceCount++];
    memset(surf, 0, sizeof(meshSurface));
    snprintf(surf->name, sizeof(surf->name), "%s", name);

    // initialize bounds
    sm->bounds.upper.x = -INFINITY;
    sm->bounds.upper.y = -INFINITY;
    sm->bounds.upper.z = -INFINITY;
    sm->bounds.lower.x =  INFINITY;
    sm->bounds.lower.y =  INFINITY;
    sm->bounds.lower.z =  INFINITY;

    return surf;
}

// appends a vertex to a surface
static void appendVertex(meshSubmesh* sm, meshSurface* surf, vertex vert) {
    // check if fits
    if(surf->vertCount >= surf->vertCapacity) {
        surf->vertCapacity = surf->vertCapacity
            ? surf->vertCapacity * 2 // bump
            : VERTEX_SIZE_STEP;      // init

        // reallocate
        surf->verts = xrealloc(
            surf->verts,
            sizeof(vertex) * surf->vertCapacity
        );
    }

    // append
    surf->verts[surf->vertCount++] = vert;

    // update submesh bounds
    float3 vec = (float3){ vert.x, vert.y, vert.z };
    sm->bounds.lower = vecMin3(sm->bounds.lower, vec);
    sm->bounds.upper = vecMax3(sm->bounds.upper, vec);
}

// -- decoder

// imports a mesh in .obj format
int meshDecode(mesh* msh, FILE* file) {
    char line[MESH_LINE_SIZ];

    // count unique attributes
    int maxVert = 0, maxUv = 0, maxNorm = 0;

    while(fgets(line, sizeof(line), file)) {
        if      (checkKey(line, "v"))  maxVert++;
        else if(checkKey(line, "vt")) maxUv++;
        else if(checkKey(line, "vn")) maxNorm++;
    }

    // reset file cursor
    fseek(file, 0, SEEK_SET);

    // allocate temporary attribute buffers
    float* tempVert = maxVert
        ? xmalloc(sizeof(float) * maxVert * 3) : NULL;

    float* tempCol = maxVert
        ? xmalloc(sizeof(float) * maxVert * 3) : NULL;

    float* tempUv = maxUv
        ? xmalloc(sizeof(float) * maxUv * 2) : NULL;

    float* tempNorm = maxNorm
        ? xmalloc(sizeof(float) * maxNorm * 3) : NULL;

    int nVert = 0;
    int nUv = 0;
    int nNorm = 0;

    // fetch all unique attributes
    while(fgets(line, sizeof(line), file)) {
        if(tempUv)
            parseFloatBufKey(line, "vt", 2, &nUv, tempUv);

        if(tempNorm)
            parseFloatBufKey(line, "vn", 3, &nNorm, tempNorm);

        if(tempVert)
            parseVertexKey(line, "v", &nVert, tempVert, tempCol);
    }

    // reset file cursor
    fseek(file, 0, SEEK_SET);

    // default object and surface
    meshSubmesh* currentSubmesh = NULL;
    meshSurface* currentSurface = NULL;

    // fetch objects, groups and faces
    while(fgets(line, sizeof(line), file)) {
        // object declaration: select submesh
        char submeshName[MESH_NAME_SIZ];
        if(parseStringKey(line, "o", MESH_NAME_SIZ, submeshName)) {     
            // select submesh
            currentSubmesh = findSubmesh(msh, submeshName);
            currentSurface = NULL;
        
            continue;
        }
        
        // group declaration: select surface
        char groupName[MESH_NAME_SIZ];
        if(parseStringKey(line, "g", MESH_NAME_SIZ, groupName)) {           
            if(!currentSubmesh) {
                eventLog(ERROR, IO, "OBJ group declared before object");
                goto fail;
            }
            
            // select surface
            currentSurface = findSurface(currentSubmesh, groupName);
        
            continue;
        }

        // face declaration
        char* face = checkKey(line, "f");
        if(!face) continue;

        // faces need groups
        if(!currentSurface) {
            eventLog(ERROR, IO, "OBJ face without active group");
            goto fail;
        }

        int v_idx[MAX_NGON_VERTS] = {0};
        int t_idx[MAX_NGON_VERTS] = {0};
        int n_idx[MAX_NGON_VERTS] = {0};

        int polyVerts = 0;
        char* ptr = face;

        // extract face indices
        while(polyVerts < MAX_NGON_VERTS) {
            int v, t, n, offset;

            if(!parseFaceVertex(ptr, &v, &t, &n, &offset))
                break;

            if(offset <= 0)
                break;

            v_idx[polyVerts] = v;
            t_idx[polyVerts] = t;
            n_idx[polyVerts] = n;

            polyVerts++;

            ptr += offset;

            while(*ptr && isspace((unsigned char)*ptr))
                ptr++;
        }

        if(polyVerts < 3)
            continue;

        // fan triangulate n-gons
        for(int i = 1; i < polyVerts - 1; i++) {
            int tri[3] = {0, i, i + 1};

            for(int k = 0; k < 3; k++) {
                int idx = tri[k];

                // resolve OBJ indices
                int vi = resolveIndex(v_idx[idx], nVert / 3);
                int ti = resolveIndex(t_idx[idx], nUv / 2);
                int ni = resolveIndex(n_idx[idx], nNorm / 3);

                // validate position
                if(vi < 0 || vi * 3 + 2 >= nVert) {
                    eventLog(ERROR, IO, "Invalid OBJ vertex index");
                    goto fail;
                }

                // initialize vertex
                vertex vert = {0};

                // position
                vert.x = tempVert[vi * 3];
                vert.y = tempVert[vi * 3 + 1];
                vert.z = tempVert[vi * 3 + 2];

                // color
                vert.r = tempCol[vi * 3];
                vert.g = tempCol[vi * 3 + 1];
                vert.b = tempCol[vi * 3 + 2];

                // UV
                if(t_idx[idx]) {
                    if(ti < 0 || ti * 2 + 1 >= nUv) {
                        eventLog(ERROR, IO, "Invalid OBJ UV index");
                        goto fail;
                    }

                    vert.u = tempUv[ti * 2];
                    vert.v = tempUv[ti * 2 + 1];
                }

                // normal
                if(n_idx[idx]) {
                    if(ni < 0 || ni * 3 + 2 >= nNorm) {
                        eventLog(ERROR, IO, "Invalid OBJ normal index");
                        goto fail;
                    }

                    vert.nx = tempNorm[ni * 3];
                    vert.ny = tempNorm[ni * 3 + 1];
                    vert.nz = tempNorm[ni * 3 + 2];
                } else {
                    vert.nx = 1.0f;
                }

                appendVertex(currentSubmesh, currentSurface, vert);
            }
        }
    }

    // release temporary buffers
    free(tempVert);
    free(tempCol);
    free(tempUv);
    free(tempNorm);

    return 1;

fail:
    free(tempVert);
    free(tempCol);
    free(tempUv);
    free(tempNorm);

    return 0;
}
