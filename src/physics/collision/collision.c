#include "collision.h"
#include "../physics.h"
#include "polytope.h"
#include "../../exception/exception.h"
#include <math.h>

// -- buffer

int addCollisionEvent(
    collisionEventBuffer* buf,
    physicsEntity* a,
    physicsEntity* b,
    collisionHit hit
) {
    if(!buf) return 0;

    // full?
    if(buf->top == buf->capacity) {
        // raise high water mark
        size_t cap = buf->capacity ? buf->capacity * 2 : PHYSICS_SIZE_STEP;
        buf->buf = xrealloc(buf->buf, cap * sizeof(collisionEvent));
        buf->capacity = cap;
    }

    // add event
    collisionEvent* ev = &buf->buf[buf->top++];
    ev->a = a;
    ev->b = b;
    ev->hit = hit;

    return 1;    
}

collisionEvent* pollCollisionEvent(collisionEventBuffer* buf) {
    if(!buf) return NULL;

    static size_t idx = 0;

    // auto prime
    if(idx == buf->top) {
        idx = 0;
        return NULL;
    }
    
    return &buf->buf[idx++];
}

void resetCollisionEvents(collisionEventBuffer* buf) {
    if(!buf) return;    

    // reset it
    buf->top = 0;
}

void freeCollisionEvents(collisionEventBuffer* buf) {
    free(buf->buf);
}

// -- primitives

// sign helper for OBB support
float fsignf(float x) {
    return (x > 0.0f) - (x < 0.0f);
}

// support function of OBB
float3 obbSupport(float3 axis, void* ctx) {
    obb* box = ctx;

    float3 result = box->center;
    for(int i = 0; i < 3; i++) {
        result = vecAdd3(result, vecMul3(
            box->transform.col[i],
            fsignf(vecDot3(axis, box->transform.col[i])) * box->extent.dat[i])
        );
    }

    return result;
}

// support function of ellipsoid
float3 ellipsoidSupport(float3 axis, void* ctx) {
    ellipsoid* ell = ctx;

    float3 dTrans0;
    for(int i = 0; i < 3; i++) {
        dTrans0.dat[i] =
            ell->radii.dat[i] * ell->radii.dat[i]
            * vecDot3(axis, ell->transform.col[i]);
    }
    float3 dTrans;
    for(int i = 0; i < 3; i++) {
        dTrans.dat[i] =
            ell->transform.col[0].dat[i] * dTrans0.dat[0] +
            ell->transform.col[1].dat[i] * dTrans0.dat[1] +
            ell->transform.col[2].dat[i] * dTrans0.dat[2];
    }

    float3 result = dTrans;
    result = vecDiv3(result, sqrtf(vecDot3(axis, dTrans)));
    result = vecAdd3(ell->center, result);

    return result;
}

// -- collision helpers

int collideSupport(
    supportFunction aSupport, supportFunction bSupport,
    void* aCtx              , void* bCtx,
    collisionHit* hit
) {
    // the simplex (polytope for EPA) to use
    polytope p = {0};

    // use GJK to find collision
    if(!collideGJK(aSupport, bSupport, aCtx, bCtx, &p)) return 0;

    // use EPA to get collision point estimate
    float3 point = {0};
    float3 normal = {0};
    float penetration = 0.0f;
    collideEPA(aSupport, bSupport, aCtx, bCtx, &p,
        &point, &normal, &penetration);

    // return collision hit
    hit->point = point;
    hit->normal = normal;
    hit->penetration = penetration;

    return 1;
}

// -- collision

collisionFunc collisionMatrix[3][3] = {
    { collideBoxBox, collideBoxEllipsoid,       collideBoxMesh       },
    { NULL,          collideEllipsoidEllipsoid, collideEllipsoidMesh },
    { NULL,          NULL,                      collideMeshMesh      }
};

int collideBoxBox(void* av, void* bv, collisionHit* result) {
    obb* a = av;
    obb* b = bv;
    
    return collideSupport(
        obbSupport, obbSupport,
        a         , b,
        result
    );
}

int collideBoxEllipsoid(void* av, void* bv, collisionHit* result) {
    obb* a = av;
    ellipsoid* b = bv;
    
    return collideSupport(
        obbSupport, ellipsoidSupport,
        a         , b,
        result
    );

    return 1;
}

int collideBoxMesh(void* av, void* bv, collisionHit* result) {
    obb* a = av;
    meshCollider* b = bv;

    // TODO mesh bvh

    return 1;
}

int collideEllipsoidEllipsoid(void* av, void* bv, collisionHit* result) {
    ellipsoid* a = av;
    ellipsoid* b = bv;

    return collideSupport(
        ellipsoidSupport, ellipsoidSupport,
        a         , b,
        result
    );

    return 1;
}

int collideEllipsoidMesh(void* av, void* bv, collisionHit* result) {
    ellipsoid* a = av;
    meshCollider* b = bv;
    
    // TODO mesh bvh

    return 1;
}

int collideMeshMesh(void* av, void* bv, collisionHit* result) {
    meshCollider* a = av;
    meshCollider* b = bv;

    // TODO mesh bvh
    
    return 1;
}

// -- raycast

int raycastBox(ray* r, obb* box, rayHit* hit) {
    // TODO all of me
}

int raycastEllipsoid(ray* r, ellipsoid* ellipsoid, rayHit* hit) {
    // TODO all of me
}

int raycastMesh(ray* r, meshCollider* mesh, rayHit* hit) {
    // TODO all of me
}

// -- scene

void doEntityCollision(
    spatialIndex* index,
    collisionEventBuffer* buf,
    physicsEntity* ent
) {
    // query overlapping bounds
    spatialIter iter = spatialQuery(index, bvhQueryAABB, &ent->collider->global);
    physicsEntity* cur;

    while(spatialNext(&iter, (void**)&cur)) {
        // avoid self-collision and duplicate pairs
        if(cur->id <= ent->id) continue;

        // prepare collision data
        collisionHit hit;

        // choose correct collision handler
        int neg = ent->collider->shape > cur->collider->shape;
        collisionFunc func = !neg
            ? collisionMatrix[ent->collider->shape][cur->collider->shape]
            : collisionMatrix[cur->collider->shape][ent->collider->shape];
        if(!func) continue;

        // call collision handler with correct argument order
        int collided = !neg
            ? func(&ent->collider->local, &cur->collider->local, &hit)
            : func(&cur->collider->local, &ent->collider->local, &hit);

        // collided?
        if(!collided) continue;

        // append collision event
        if(neg) hit.normal = vecNeg3(hit.normal);
        addCollisionEvent(buf, ent, cur, hit);
    }
}

// helper for collider key comparison
static int colliderKeyEqual(colliderKey a, colliderKey b) {
    return a.submesh == b.submesh &&
           a.shape == b.shape &&
           a.skin == b.skin;
}

// helper for entity collision precomputation that updates transform
void updateEntityCollisionTransform(physicsEntity* pent) {
    collider* col = pent->collider;

    // apply center offset to entity transform
    mat4 transform = matMul4(
        translationToMat4(col->centerOffset),
        pent->transform
    );

    switch(col->shape) {
        case COLLIDER_BOX:
            col->local.box.transform = mat4ToMat3(transform);
            col->local.box.center = mat4ExPosition(&transform);
            break;

        case COLLIDER_ELLIPSOID:
            col->local.ellipsoid.transform = mat4ToMat3(transform);
            col->local.ellipsoid.center = mat4ExPosition(&transform);
            break;

        case COLLIDER_MESH:
            col->local.mesh.transform = pent->transform;
            break;

        default:
            break;
    }

    // compute global bounds
    col->global = aabbToWorld(col->localBounds, transform);
}

void precomputeEntityCollision(physicsEntity* pent, meshSubmesh* sm) {
    // consult cache, on miss recompute
    colliderKey newKey = (colliderKey){
        .submesh = sm,
        .skin = pent->collider->skin,
        .shape = pent->collider->shape
    };
    if(!colliderKeyEqual(pent->collider->key, newKey)) {
        pent->collider->key = newKey;

        // get mesh bounds
        aabb bounds = sm->bounds;

        // add collider skin
        float3 skin = {
            pent->collider->skin,
            pent->collider->skin,
            pent->collider->skin
        };
        bounds.lower = vecSub3(bounds.lower, skin);
        bounds.upper = vecAdd3(bounds.upper, skin);

        // get center / extent representation
        pent->collider->centerOffset = aabbCenter(bounds);
        float3 extent = aabbExtent(bounds);

        // distinguish collider types
        switch(pent->collider->shape) {
            case COLLIDER_BOX:
                pent->collider->local.box.extent = extent;
                break;

            case COLLIDER_ELLIPSOID:
                pent->collider->local.ellipsoid.radii = extent;
                break;

            case COLLIDER_MESH:
                pent->collider->local.mesh.submesh = sm;
                break;

            default:
                break;
        }

        // cache local bounds relative to collider center
        pent->collider->localBounds = (aabb) {
            vecSub3(bounds.lower, pent->collider->centerOffset),
            vecSub3(bounds.upper, pent->collider->centerOffset)
        };
    }

    // always update world transform
    updateEntityCollisionTransform(pent);
    
}
