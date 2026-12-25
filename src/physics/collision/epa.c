#include "math/math.h"                   // float3, mat4, quat, transform
#include "physics/collision/collision.h" // collider, GJK/EPA, collision events
#include "physics/geometry/polytope.h"   // simplexPoint, polytopeNormal
#include <math.h>                        // fabsf, sqrtf, sinf, cosf, tanf
#include <string.h>                      // memcpy, memset, strcmp, strncpy

// EPA helper to get face normals and return closest face
static void getFaceNormals(
    polytope* p,
    polytopeNormal* normals, size_t* normalCount,
    size_t* faces, size_t faceCount,
    size_t* minFace
) {
    size_t minTriangle = 0;
    float minDistance = INFINITY;

    // go through faces
    for(size_t i = 0; i < faceCount; i++) {
        size_t f = i * 3;

        float3 a = p->vertices[faces[f    ]].m;
        float3 b = p->vertices[faces[f + 1]].m;
        float3 c = p->vertices[faces[f + 2]].m;

        // compute normal
        float3 normal = vecNormalized3(vecCross3(
            vecSub3(b, a),
            vecSub3(c, a)
        ));
        float distance = vecDot3(normal, a);

        if(distance < 0) {
            normal = vecNeg3(normal);
            distance *= -1;
        }

        // emplace normal
        normals[(*normalCount)++] = (polytopeNormal){
            .normal = normal,
            .distance = distance
        };

        // keep track of closest
        if(distance < minDistance) {
            minTriangle = i;
            minDistance = distance;
        }
    }

    *minFace = minTriangle;
}

// EPA helper to add unique edge
static void addIfUnique(
    size_t* uniqueEdges,
    size_t* uniqueEdgeCount,
    polytope* p,
    size_t edge1,
    size_t edge2
) {
    // get edges
    size_t a = p->faces[edge1];
    size_t b = p->faces[edge2];

    for(size_t i = 0; i < *uniqueEdgeCount; i += 2) {
        if(uniqueEdges[i] == b && uniqueEdges[i + 1] == a) {
            // reverse edge already exists: remove it
            for(size_t j = i; j + 2 < *uniqueEdgeCount; j += 2) {
                uniqueEdges[j] = uniqueEdges[j + 2];
                uniqueEdges[j + 1] = uniqueEdges[j + 3];
            }

            *uniqueEdgeCount -= 2;
            return;
        }
    }

    // no reverse edge: append this edge
    uniqueEdges[*uniqueEdgeCount] = a;
    uniqueEdges[*uniqueEdgeCount + 1] = b;
    *uniqueEdgeCount += 2;
}

void collideEPA(
    supportFunction aSupport, supportFunction bSupport,
    void* aCtx              , void* bCtx,
    polytope* p,        // simplex from GJK
    float3* point,      // collision point
    float3* normal,     // collision normal
    float* penetration  // collision penetration
) {
    // initialize polytope faces
    size_t initialFaces[12] = {
        0, 1, 2,
        0, 3, 1,
        0, 2, 3,
        1, 3, 2
    };
    memcpy(p->faces, initialFaces, sizeof(initialFaces));
    p->faceCount = 4;

    // initialize normals
    size_t minFace;
    getFaceNormals(p,
        p->normals, &p->normalCount,
        p->faces, p->faceCount,
        &minFace);

    // enter main loop
    float3 minNormal;
    float minDistance = INFINITY;
    for(size_t i = 0; (minDistance == INFINITY) && (i < EPA_MAX_ITERS); i++) {
        // minimum face normal and distance 
        minNormal = p->normals[minFace].normal;
        minDistance = p->normals[minFace].distance;

        // Minkowski difference point
        float3 aPoint = aSupport(minNormal, aCtx);
        float3 bPoint = bSupport(vecNeg3(minNormal), bCtx);
        float3 mPoint = vecSub3(aPoint, bPoint);

        // check if distance lower
        float sDistance = vecDot3(minNormal, mPoint);
        if(fabsf(sDistance - minDistance) > EPA_TOLERANCE) {
            // discard minimum distance
            minDistance = INFINITY;

            // track unique edges
            size_t uniqueEdges[POLY_MAX_FACES * 4];
            size_t uniqueEdgeCount = 0;

            for (size_t i = 0; i < p->normalCount; i++) {
                if (vecDot3(p->normals[i].normal, mPoint) > 0) {
                    size_t f = i * 3;

                    addIfUnique(uniqueEdges, &uniqueEdgeCount, p, f,     f + 1);
                    addIfUnique(uniqueEdges, &uniqueEdgeCount, p, f + 1, f + 2);
                    addIfUnique(uniqueEdges, &uniqueEdgeCount, p, f + 2, f    );

                    // remove triangle at index f
                    size_t last = (p->faceCount - 1) * 3;
                    
                    p->faces[f]     = p->faces[last];
                    p->faces[f + 1] = p->faces[last + 1];
                    p->faces[f + 2] = p->faces[last + 2];
                    
                    p->faceCount--;

                    // remove normal too
                    p->normals[i] = p->normals[p->normalCount - 1];
                    p->normalCount--;
                    i--;
                }
            }

            // create new faces
            size_t newFaces[POLY_MAX_FACES * 3];
            size_t newFaceCount = 0;
            for(size_t i = 0; i < uniqueEdgeCount; i += 2) {
                size_t nf = newFaceCount * 3;
                
                newFaces[nf]     = uniqueEdges[i];
                newFaces[nf + 1] = uniqueEdges[i + 1];
                newFaces[nf + 2] = p->vertexCount;
                
                newFaceCount++;
            }
            
            // add point to polytope
            p->vertices[p->vertexCount++] = (simplexPoint){
                aPoint, bPoint, mPoint
            };

            // recalculate normals
            size_t newMinFace;
            polytopeNormal newNormals[POLY_MAX_FACES];
            size_t newNormalCount = 0;
            getFaceNormals(p,
                newNormals, &newNormalCount,
                newFaces, newFaceCount,
                &newMinFace);

            float oldMinDistance = INFINITY;
            for(size_t i = 0; i < p->normalCount; i++) {
                if(p->normals[i].distance < oldMinDistance) {
                    oldMinDistance = p->normals[i].distance;
                    minFace = i;
                }
            }
 
            if(newNormals[newMinFace].distance < oldMinDistance) {
                minFace = newMinFace + p->normalCount;
            }

            // add faces
            for(size_t i = 0; i < newFaceCount; i++) {
                size_t pf = p->faceCount * 3;
                size_t nf = i * 3;
                
                p->faces[pf    ] = newFaces[nf];
                p->faces[pf + 1] = newFaces[nf + 1];
                p->faces[pf + 2] = newFaces[nf + 2];

                p->faceCount++;
            }

            // add normals
            for(size_t i = 0; i < newNormalCount; i++) {
                p->normals[p->normalCount++] = newNormals[i];
            }
        }
    }

    // sanitize 
    if(minDistance == INFINITY) minDistance = EPA_TOLERANCE;

    // get point in Minkowski space
    float3 mPoint = vecMul3(minNormal, minDistance);
    size_t f = minFace * 3;

    simplexPoint* v0 = &p->vertices[p->faces[f]];
    simplexPoint* v1 = &p->vertices[p->faces[f + 1]];
    simplexPoint* v2 = &p->vertices[p->faces[f + 2]];

    mat3 pointMat = (mat3){
        v0->m.x, v0->m.y, v0->m.z,
        v1->m.x, v1->m.y, v1->m.z,
        v2->m.x, v2->m.y, v2->m.z,
    };
    mat3 invPointMat = matInv3(pointMat);

    // get barycentric coordinates
    float3 bar = matVec3(invPointMat, mPoint);

    // now we can compute point in A and B 
    float3 aPoint = vecAdd3(vecAdd3(
            vecMul3(v0->a, bar.x),
            vecMul3(v1->a, bar.y)
        ),
        vecMul3(v2->a, bar.z)
    );

    float3 bPoint = vecAdd3(vecAdd3(
            vecMul3(v0->b, bar.x),
            vecMul3(v1->b, bar.y)
        ),
        vecMul3(v2->b, bar.z)
    );

    // interpolate
    *point = vecDiv3(vecAdd3(aPoint, bPoint), 2.0f);

    // return collision data
    *normal = minNormal;
    *penetration = minDistance + EPA_TOLERANCE;
}
