#include "math/math.h"                   // float3, mat4, quat, transform
#include "physics/collision/collision.h" // collider, GJK/EPA, collision events
#include "physics/geometry/polytope.h"   // simplexPoint, polytopeNormal
#include <stddef.h>                      // size_t, NULL, offsetof

// line case of simplex update
static int updateSimplexLine(polytope* s, float3* axis) {
    float3 ab = vecSub3(s->b.m, s->a.m);
    float3 ao = vecNeg3(s->a.m);

    if(vecDot3(ab, ao) > 0) {
        *axis = vecCross3(vecCross3(ab, ao), ab);
    } else {
        s->vertexCount = 1;
        *axis = ao;
    }

    return 0;
}

// triangle case of simplex update
static int updateSimplexTriangle(polytope* s, float3* axis) {
    float3 ab = vecSub3(s->b.m, s->a.m);
    float3 ac = vecSub3(s->c.m, s->a.m);
    float3 ao = vecNeg3(s->a.m);

    float3 abc = vecCross3(ab, ac);

    if(vecDot3(vecCross3(abc, ac), ao) > 0) {
        if(vecDot3(ac, ao) > 0) {
            s->b = s->c;
            s->vertexCount = 2;

            *axis = vecCross3(vecCross3(ac, ao), ac);
        } else {
            s->vertexCount = 2;
            return updateSimplexLine(s, axis);
        }
    } else {
        if(vecDot3(vecCross3(ab, abc), ao) > 0) {
            s->vertexCount = 2;
            return updateSimplexLine(s, axis);
        } else {
            if(vecDot3(abc, ao) > 0) {
                *axis = abc;
            } else {
                simplexPoint tmp = s->b;
                s->b = s->c;
                s->c = tmp;

                *axis = vecNeg3(abc);
            }
        }
    }

    return 0;
}

// tetrahedron case of simplex update
static int updateSimplexTetrahedron(polytope* s, float3* axis) {
    float3 ab = vecSub3(s->b.m, s->a.m);
    float3 ac = vecSub3(s->c.m, s->a.m);
    float3 ad = vecSub3(s->d.m, s->a.m);
    float3 ao = vecNeg3(s->a.m);

    float3 abc = vecCross3(ab, ac);
    float3 acd = vecCross3(ac, ad);
    float3 adb = vecCross3(ad, ab);

    if(vecDot3(abc, ao) > 0) {
        s->vertexCount = 3;
        return updateSimplexTriangle(s, axis);
    }
    if(vecDot3(acd, ao) > 0) {
        s->b = s->c;
        s->c = s->d;
        s->vertexCount = 3;
        return updateSimplexTriangle(s, axis);
    }
    if(vecDot3(adb, ao) > 0) {
        s->c = s->b;
        s->b = s->d;
        s->vertexCount = 3;
        return updateSimplexTriangle(s, axis);
    }

    return 1;
}

// updates a simplex with a new support point, returning axis,
// returns 1 when the origin is contained
static int updateSimplex(polytope* s, simplexPoint point, float3* axis) {
    // shift simplex 
    for(int i = s->vertexCount; i > 0; i--)
        s->vertices[i] = s->vertices[i - 1];

    // add point
    s->a = point;
    if(s->vertexCount < 4) s->vertexCount++;

    // call dimensional handler
    switch(s->vertexCount) {
        case 1:
            // simply invert the point
            *axis = vecNeg3(point.m);
            return 0;
        case 2: return updateSimplexLine(s, axis);
        case 3: return updateSimplexTriangle(s, axis);
        case 4: return updateSimplexTetrahedron(s, axis);
    }

    return -1;
}

int collideGJK(
    supportFunction aSupport, supportFunction bSupport,
    void* aCtx              , void* bCtx,
    polytope* s // simplex for EPA, has to be zero-initialized
) {
    // random first axis
    float3 axis = (float3){ 1.0f, 0.0f, 0.0f };

    // first Minkowski difference point
    float3 aPoint = aSupport(axis, aCtx);
    float3 bPoint = bSupport(vecNeg3(axis), bCtx);
    float3 mPoint = vecSub3(aPoint, bPoint);

    // first dot product check
    if(vecDot3(axis, mPoint) < 0) return 0;

    // add first point and get second axis
    updateSimplex(s, (simplexPoint){ aPoint, bPoint, mPoint }, &axis);

    // enter main loop
    for(size_t i = 0; i < GJK_MAX_ITERS; i++) {
        // Minkowski difference point
        float3 aPoint = aSupport(axis, aCtx);
        float3 bPoint = bSupport(vecNeg3(axis), bCtx);
        float3 mPoint = vecSub3(aPoint, bPoint);
    
        // dot product check
        if(vecDot3(axis, mPoint) < 0) return 0;

        // update simplex
        if(updateSimplex(s, (simplexPoint){ aPoint, bPoint, mPoint }, &axis)) return 1;
    }

    return 0;
}
