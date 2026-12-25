#ifndef POLYTOPE_H
#define POLYTOPE_H

#include "math/math.h" // float3, mat4, quat, transform
#include <stddef.h>    // size_t, NULL, offsetof

// max vertices of polytope 
#define POLY_MAX_VERTICES 128

// max faces of polytope 
#define POLY_MAX_FACES 256

// struct for polytope point
typedef struct {
    // point on A support
    float3 a;
    
    // point on B support
    float3 b;
    
    // point on Minkowsky difference 
    float3 m;
} simplexPoint;

// struct for polytope normal
typedef struct {
    float3 normal;  // face normal
    float distance; // face distance
} polytopeNormal;

// struct for polytope, interpreted by GJK as a simplex and by EPA as an actual
// polytope. In both cases it represents a portion of the Minkowski space of
// two convex shapes, see gjk.c and epa.c
struct polytope{
    // vertices and their count
    union {
        simplexPoint vertices[POLY_MAX_VERTICES];
        struct {
            simplexPoint a, b, c, d;
        };
    };
    size_t vertexCount;

    // faces and their count (3 indices per face)
    size_t faces[POLY_MAX_FACES * 3];
    size_t faceCount;

    // normals and their count
    polytopeNormal normals[POLY_MAX_FACES];
    size_t normalCount;
};

#endif
