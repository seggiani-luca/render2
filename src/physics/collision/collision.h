#ifndef PHYSICS_COLLISION_H
#define PHYSICS_COLLISION_H

#include "data/mesh/mesh.h"            // mesh, meshSubmesh, meshSurface
#include "math/math.h"                 // float3, mat4, quat, transform
#include "physics/geometry/manifold.h" // contact, manifold
#include "physics/geometry/polytope.h" // simplexPoint, polytopeNormal
#include "spatial/spatial.h"           // aabb, spatialBvh, spatialIndex, dirt
#include <stddef.h>                    // size_t, NULL, offsetof
#include <stdint.h>                    // uint32_t, uintptr_t

// forward declaration for physics events
typedef struct physicsEntity physicsEntity;

// -- primitives

// typedef of OBB box
typedef struct {
    float3 center;
    float3 extent;
    mat3 transform;
} obb;

// typedef of ellipsoid 
typedef struct {
    float3 center;
    float3 radii;
    mat3 transform;
} ellipsoid;

// typedef of mesh collider
typedef struct {
    meshSubmesh* submesh;
    mat4 transform;
} meshCollider;

// -- collider 

// types of colliders
typedef enum {
    COLLIDER_BOX       = 0,
    COLLIDER_ELLIPSOID = 1,
    COLLIDER_MESH      = 2,
    COLLIDER_SHAPES
} colliderShape;

// key for collider, associates a collider to an entity 
typedef struct {
    // submesh the collider is based on
    meshSubmesh* submesh;

    // shape of collider
    colliderShape shape;

    // skin of collider
    float skin;
} colliderKey;

// definition of collider
struct collider {
    // skin thickness of collider
    float skin;

    // shape of collider
    colliderShape shape;

    // local computed collision bounds
    union {
        obb box;
        ellipsoid ellipsoid;
        meshCollider mesh;
    } local;

    // global computed collision bounds 
    aabb global;
    
    // cached center offset of local bounds
    float3 centerOffset;

    // cached local bounds of collider
    aabb localBounds;
    
    // key for this collider 
    colliderKey key;
};
typedef struct collider collider;

// -- results

// typedef of collision result
typedef struct {
    // point of collision
    float3 point;

    // normal of collision, A to B
    float3 normal;

    // penetration amount of collision
    float penetration;
} collisionHit;

// typedef of raycast result
typedef struct {
    // TODO (medium priority)
} rayHit;

// -- buffer

// collision event
struct collisionEvent {
    // first entity involved 
    uint32_t a;
    
    // second entity involved 
    uint32_t b;

    // collision info
    collisionHit hit;
};
typedef struct collisionEvent collisionEvent;

// buffer of collision events
struct collisionEventBuffer {
    // buffer of collision events
    collisionEvent* buf;

    // top of the event stack 
    size_t top; 

    // high water mark 
    size_t capacity;
};
typedef struct collisionEventBuffer collisionEventBuffer;

// add collision event to buffer
int collisionEventAdd(
    collisionEventBuffer* buf,
    uint32_t a,
    uint32_t b,
    collisionHit hit
);

// poll collision event from buffer
collisionEvent* collisionEventPoll(collisionEventBuffer* buf);

// reset collision event buffer 
void collisionEventsReset(collisionEventBuffer* buf);

// free collision event buffer 
void collisionEventsFree(collisionEventBuffer* buf);

// -- map

// collision buffer size
#define COLLISION_SIZE_STEP 512 

// load factor numerator and denominator for collision map
#define COL_LOAD_FACTOR_NUM   3
#define COL_LOAD_FACTOR_DENOM 4

// forward declaration of collision manifold
typedef struct manifold manifold;

// collision states in map
#define COLLISION_EMPTY     0
#define COLLISION_ACTIVE    1
#define COLLISION_DELETED   2

// collision state
typedef struct {
    // objects involved in collision
    uint32_t a;
    uint32_t b;
    
    // inverse masses
    float invMassA;
    float invMassB;
    
    // inverse inertia tensors (world)
    mat3 invInertiaA;
    mat3 invInertiaB;

    // collision manifold
    manifold manifold;
    
    // is the collision active?
    int active;

    // was the collision last seen?
    int seen;
} collisionState;

// collision map
typedef struct {
    // manifold representing collision 
    collisionState* collisions;

    // number of collisons
    size_t collisionCount;
    
    // capacity for collisons 
    size_t collisionCapacity;       
} collisionMap;

// creates a new collision map
collisionMap* collisionMapNew();

// resets an existing collision map
void collisionMapReset(collisionMap* map);

// frees a collision map
void collisionMapFree(collisionMap* map);

// gets manifold from collision map
collisionState* collisionMapGet(collisionMap* map, uint32_t idA, uint32_t idB);

// sets manifold in collision map
collisionState* collisionMapSet(
    collisionMap* map,
    uint32_t a, uint32_t b,
    manifold mfold
);

// removes manifold at certain id from collision map
int collisionMapRemove(collisionMap* map, uint32_t idA, uint32_t idB);

// polls next entity in collision map
collisionState* collisionMapPoll(collisionMap* map, size_t* idx);

// -- manifold

// collision state lifetime in physics frames
#define COLLISION_LIFETIME 2

// updates manifolds in collision map with new events
void collisionStateUpdate(collisionEvent* ev, collisionMap* map, spatialIndex* idx);

// purges unseen state in collision map
void collisionStatePurge(collisionMap* map, spatialIndex* idx);

// -- collision helpers

// max GJK iterations
#define GJK_MAX_ITERS 100

// typedef of support function, used in GJK
typedef float3 (*supportFunction)(float3 axis, void* ctx);

// forward declaration of polytope, used in GJK
typedef struct polytope polytope;

// implementation of the GJK collision detection algorithm
int collideGJK(
    supportFunction aSupport, supportFunction bSupport,
    void* aCtx              , void* bCtx,
    polytope* s // simplex for EPA, has to be zero-initialized
);

// implementation of the EPA collision point estimation algorithm
void collideEPA(
    supportFunction aSupport, supportFunction bSupport,
    void* aCtx              , void* bCtx,
    polytope* p,        // simplex from GJK
    float3* point,      // collision point
    float3* normal,     // collision normal
    float* penetration  // collision penetration
);

// collision detection with GJK + EPA, returns collision hit
int collideSupport(
    supportFunction aSupport, supportFunction bSupport,
    void* aCtx              , void* bCtx,
    collisionHit* hit
);

// -- collision

// collision (1, 1) between OBB and OBB
int collideBoxBox(void* av, void* bv, collisionHit* result);

// collision (1, 2) between OBB and ellipsoid 
int collideBoxEllipsoid(void* av, void* bv, collisionHit* result);

// collision (1, 3) between OBB and mesh 
int collideBoxMesh(void* av, void* bv, collisionHit* result);

// collision (2, 2) between ellipsoid and ellipsoid 
int collideEllipsoidEllipsoid(void* av, void* bv, collisionHit* result);

// collision (2, 3) between ellipsoid and mesh 
int collideEllipsoidMesh(void* av, void* bv, collisionHit* result);

// collision (3, 3) between mesh and mesh 
int collideMeshMesh(void* av, void* bv, collisionHit* result);

//              |  BOX      ELLIPSOID  MESH
// -------------+-------------------------------
// BOX          |  OBB-OBB  OBB-Ell.   OBB-Mesh
// ELLIPSOID    |  /        Ell.-Ell.  Ell.-Mesh
// MESH         |  /        /          Mesh-Mesh

// typedef for collision function
typedef int (*collisionFunc)(void* a, void* b, collisionHit* hit);

// the actual collision function matrix. quite neat!
extern collisionFunc collisionMatrix[3][3];

// max EPA iterations
#define EPA_MAX_ITERS 100

// EPA tolerance
#define EPA_TOLERANCE 0.001f

// -- raycast

// raycast on OBB
int raycastBox(ray* r, obb* box, rayHit* hit);

// raycast on ellipsoid
int raycastEllipsoid(ray* r, ellipsoid* ellipsoid, rayHit* hit);

// raycast on mesh 
int raycastMesh(ray* r, meshCollider* mesh, rayHit* hit);

// -- scene

// finds active collisions of a physical entity, filling a buffer
void entityCollisionDo(
    spatialIndex* index,
    collisionEventBuffer* buf,
    physicsEntity* ent
);

// precomputes collision data of a physical entity 
void entityCollisionPrecompute(physicsEntity* pent, meshSubmesh* sm);

#endif
