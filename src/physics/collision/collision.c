#include "data/mesh/mesh.h"                  // mesh, meshSubmesh, meshSurface
#include "exception/exception.h"             // eventLog, throw, xmalloc
#include "math/math.h"                       // float3, mat4, quat, transform
#include "physics/collision/collision.h"     // collider, GJK/EPA, collision events
#include "physics/geometry/manifold.h"       // contact, manifold
#include "physics/integration/integration.h" // rigidBody & integration steps
#include "physics/physics.h"                 // physicsEntity, physicsScene, physics
#include "spatial/spatial.h"                 // aabb, spatialBvh, spatialIndex, dirt
#include <math.h>                            // fabsf, sqrtf, sinf, cosf, tanf
#include <stdint.h>                          // uint32_t, uintptr_t
#include <stdlib.h>                          // malloc, calloc, realloc, free, exit
#include <string.h>                          // memcpy, memset, strcmp, strncpy

// -- buffer

int collisionEventAdd(
    collisionEventBuffer* buf,
    uint32_t a,
    uint32_t b,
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

collisionEvent* collisionEventPoll(collisionEventBuffer* buf) {
    if(!buf) return NULL;

    static size_t idx = 0;

    // auto prime
    if(idx == buf->top) {
        idx = 0;
        return NULL;
    }
    
    return &buf->buf[idx++];
}

void collisionEventsReset(collisionEventBuffer* buf) {
    if(!buf) return;    

    // reset it
    buf->top = 0;
}

void collisionEventsFree(collisionEventBuffer* buf) {
    free(buf->buf);
}

// -- map 

collisionMap* collisionMapNew() {
    collisionMap* map = xmalloc(sizeof(collisionMap));
    map->collisions = xcalloc(COLLISION_SIZE_STEP, sizeof(collisionState));
    map->collisionCount = 0;
    map->collisionCapacity = COLLISION_SIZE_STEP;

    return map;
}

void collisionMapReset(collisionMap* map) {
    if(!map) return;

    map->collisionCount = 0;
    memset(map->collisions, 0, map->collisionCapacity * sizeof(collisionState));
}

void collisionMapFree(collisionMap* map) {
    if(!map) return;

    collisionMapReset(map);
    free(map->collisions);
    free(map);
}

// quick hash for collision manifolds 
static size_t hashId(uint32_t idA, uint32_t idB, size_t capacity) {
    // combine
    uint64_t id = ((uint64_t)idA << 32) | (uint64_t)idB;

    id ^= id >> 30;
    id *= UINT64_C(0xbf58476d1ce4e5b9);
    id ^= id >> 27;
    id *= UINT64_C(0x94d049bb133111eb);
    id ^= id >> 31;

    return id % capacity;
}

// helper for map reashing 
static void collisionMapRehash(collisionMap* map, collisionState* coll) {
    // first valid bucket
    size_t start = hashId(coll->a, coll->b, map->collisionCapacity);

    // look for free slot
    for(size_t i = 0; i < map->collisionCapacity; i++) {
        size_t pos = (start + i) % map->collisionCapacity;
        collisionState* c = &map->collisions[pos];

        // only if free
        if(c->active != COLLISION_ACTIVE) {
            // create collision
            *c = *coll; 

            // update count
            map->collisionCount++;
            
            return;
        }
    }
}

collisionState* collisionMapGet(collisionMap* map, uint32_t idA, uint32_t idB) {
    if(!map) return 0;

    // first valid bucket 
    size_t start = hashId(idA, idB, map->collisionCapacity);

    // look for free slot
    for(size_t i = 0; i < map->collisionCapacity; i++) {
        size_t pos = (start + i) % map->collisionCapacity;
        collisionState* coll = &map->collisions[pos];

        // replace if already exists
        if(coll->active == COLLISION_ACTIVE &&
           coll->a == idA && coll->b == idB) {
            // found it
            return coll;
        }

    }

    // not found
    return NULL;
}

collisionState* collisionMapSet(
    collisionMap* map,
    uint32_t a, uint32_t b,
    manifold mfold
) {
    if(!map) return 0;

    // first valid bucket 
    size_t start = hashId(a, b, map->collisionCapacity);

    // first deleted bucket
    size_t deleted = SIZE_MAX;

    // was a new entry added?
    int grow = 0;

    // look for free slot
    for(size_t i = 0; i < map->collisionCapacity; i++) {
        size_t pos = (start + i) % map->collisionCapacity;
        collisionState* coll = &map->collisions[pos];

        // replace if already exists
        if(coll->active == COLLISION_ACTIVE &&
           coll->a == a && coll->b == b) {
            // copy over, only manifold
            coll->manifold = mfold;

            return coll;
        }

        // if deleted, mark it 
        if(coll->active == COLLISION_DELETED && deleted == SIZE_MAX) {
            deleted = pos;
        }

        // go all the way to the first empty slot 
        if(coll->active == COLLISION_EMPTY) {
            // did we have a deleted slot?
            if(deleted != SIZE_MAX) {
                coll = &map->collisions[deleted];
            }

            // create proxy
            *coll = (collisionState) {
                .a = a, .b = b,
                .manifold = mfold,
                .active = COLLISION_ACTIVE
            };

            // update count
            map->collisionCount++;
            
            grow = 1;
            break;
        }
    }

    // no free ones, try the deleted slot
    if(!grow && deleted != SIZE_MAX) {
        collisionState* coll = &map->collisions[deleted];

        *coll = (collisionState) {
            .a = a, .b = b,
            .manifold = mfold,
            .active = COLLISION_ACTIVE
        };

        // update count
        map->collisionCount++;
        
        grow = 1;
    }

    // check if the map should grow
    if(grow) {
        // calculate load factor
        int overload = (map->collisionCount    * COL_LOAD_FACTOR_DENOM)
                     > (map->collisionCapacity * COL_LOAD_FACTOR_NUM);

        if(overload) {
            // grow map
            size_t oldCap = map->collisionCapacity;
            size_t newCap = oldCap * 2;

            collisionState* oldMap = map->collisions;
            collisionState* newMap = xcalloc(newCap, sizeof(collisionState));
            
            // set new map
            map->collisions = newMap;
            map->collisionCount = 0;
            map->collisionCapacity = newCap;

            // rehash 
            for(size_t i = 0; i < oldCap; i++) {
                collisionState* c = &oldMap[i];

                if(c->active == COLLISION_ACTIVE) collisionMapRehash(map, c);
            }

            free(oldMap);
        }

        return collisionMapGet(map, a, b);
    } else return NULL;
}

int collisionMapRemove(collisionMap* map, uint32_t idA, uint32_t idB) {
    if(!map) return 0;

    // first valid bucket 
    size_t start = hashId(idA, idB, map->collisionCapacity);

    // look for free slot
    for(size_t i = 0; i < map->collisionCapacity; i++) {
        size_t pos = (start + i) % map->collisionCapacity;
        collisionState* coll = &map->collisions[pos];

        // empty means done
        if(coll->active == COLLISION_EMPTY)
            return 0;

        // found it
        if(coll->active == COLLISION_ACTIVE &&
           coll->a == idA && coll->b == idB) {
            coll->active = COLLISION_DELETED;
            map->collisionCount--;
            
            return 1;
        }
    }

    return 0;
}

collisionState* collisionMapPoll(collisionMap* map, size_t* idx) {
    while(*idx < map->collisionCapacity) {
        collisionState* coll = &map->collisions[(*idx)++];

        if(coll->active != COLLISION_ACTIVE) continue;

        return coll;
    }

    return NULL;
}

// -- manifolds

// initializes new contact from collision event 
static void initializeContact(
	contact* cont,
	collisionEvent* ev,
	physicsEntity* a, physicsEntity* b
) {
    *cont = (contact){0};

    // the easy part
    cont->point = ev->hit.point;
    cont->normal = ev->hit.normal;
    cont->penetration = ev->hit.penetration;

    // get radii
    cont->radiusA = a->rigidbody
        ? vecSub3(ev->hit.point, a->rigidbody->position)
        : (float3){0};

    cont->radiusB = b->rigidbody
        ? vecSub3(ev->hit.point, b->rigidbody->position)
        : (float3){0};

	// initialize local anchors to rebuild contact later
	if(a->rigidbody) cont->localAnchorA = quatRotate(
		quatConj(a->rigidbody->orientation),
		vecSub3(ev->hit.point, a->rigidbody->position)
	);
	if(b->rigidbody) cont->localAnchorB = quatRotate(
		quatConj(b->rigidbody->orientation),
		vecSub3(ev->hit.point, b->rigidbody->position)
	);
}

// initializes new collision from collision event 
static void initializeCollision(
    collisionState* coll,
    physicsEntity* a, physicsEntity* b
) {
    rigidBody* ra = a->rigidbody;
    rigidBody* rb = b->rigidbody;

    // get inverted masses
    coll->invMassA = ra &&
        (ra->class == BODY_FULL || ra->class == BODY_POSITION)
        ? 1.0f / ra->mass : 0.0f;

    coll->invMassB = rb &&
        (rb->class == BODY_FULL || rb->class == BODY_POSITION)
        ? 1.0f / rb->mass : 0.0f;

    // get inverted inertia tensors in world space
    coll->invInertiaA = ra &&
        (ra->class == BODY_FULL || ra->class == BODY_ORIENTATION)
        ? inertiaTensorToWorld(
            ra->inverseInertiaTensor,
            ra->orientation
        ) : (mat3){0};

    coll->invInertiaB = rb &&
        (rb->class == BODY_FULL || rb->class == BODY_ORIENTATION)
        ? inertiaTensorToWorld(
            rb->inverseInertiaTensor,
            rb->orientation
        ) : (mat3){0};
}

void collisionStateUpdate(collisionEvent* ev, collisionMap* map, spatialIndex* idx) {
	// get entities
	physicsEntity* a = (physicsEntity*)spatialQueryId(idx, ev->a);
	physicsEntity* b = (physicsEntity*)spatialQueryId(idx, ev->b);
	if(!a || !b) return; // just to be safe

    // get contact from collision event
    contact cont;
    initializeContact(&cont, ev, a, b);

    // find targeted collision state, if one exists
    collisionState* prev = collisionMapGet(map, ev->a, ev->b);

    if(prev) {
        // collision state already existed, mark it as seen
		prev->seen = COLLISION_LIFETIME;

		// update manifold
		manifoldAdd(&prev->manifold, &cont, a->rigidbody, b->rigidbody);
		
		// refresh collision state
		initializeCollision(prev, a, b);
    } else {
        // collision state didn't already exist, create manifold 
		manifold mfold = {0};
		mfold.count = 1;
		mfold.contacts[0] = cont;
		
		// insert manifold into collision state map
		collisionState* state = collisionMapSet(map, ev->a, ev->b, mfold);
		
		// initialize collision state
		initializeCollision(state, a, b);
		
		// mark it as seen
		state->seen = COLLISION_LIFETIME;
	}
}

void collisionStatePurge(collisionMap* map, spatialIndex* idx) {
    // iterator
	size_t i = 0;
    collisionState* coll = NULL;

	// go through collision states 
    while((coll = collisionMapPoll(map, &i))) {
		// get entities
		physicsEntity* a = (physicsEntity*)spatialQueryId(idx, coll->a);
		physicsEntity* b = (physicsEntity*)spatialQueryId(idx, coll->b);

		// remove unseen or empty
		if(coll->seen == 0
		|| (!a || !b)
		|| coll->manifold.count == 0) {
			collisionMapRemove(map, coll->a, coll->b);
		} else {
			coll->seen--;

			// remove invalid contact points	
			manifoldClean(
			    &coll->manifold,
			   	a->rigidbody, b->rigidbody 
			);
		}
	}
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

    // TODO (medium priority) mesh bvh
	(void)a;
	(void)b;
	(void)result;

    return 1;
}

int collideEllipsoidEllipsoid(void* av, void* bv, collisionHit* result) {
    ellipsoid* a = av;
    ellipsoid* b = bv;

    return collideSupport(
        ellipsoidSupport, ellipsoidSupport,
        a               , b,
        result
    );

    return 1;
}

int collideEllipsoidMesh(void* av, void* bv, collisionHit* result) {
    ellipsoid* a = av;
    meshCollider* b = bv;
    
    // TODO (medium priority) mesh bvh
	(void)a;
	(void)b;
	(void)result;

    return 1;
}

int collideMeshMesh(void* av, void* bv, collisionHit* result) {
    meshCollider* a = av;
    meshCollider* b = bv;

    // TODO (medium priority) mesh bvh
	(void)a;
	(void)b;
	(void)result;
    
    return 1;
}

// -- raycast

int raycastBox(ray* r, obb* box, rayHit* hit) {
    // TODO (medium priority) all of me
	(void)r;
	(void)box;
	(void)hit;
	return 0;
}

int raycastEllipsoid(ray* r, ellipsoid* ellipsoid, rayHit* hit) {
    // TODO (medium priority) all of me
	(void)r;
	(void)ellipsoid;
	(void)hit;
	return 0;
}

int raycastMesh(ray* r, meshCollider* mesh, rayHit* hit) {
    // TODO (medium priority) all of me
	(void)r;
	(void)mesh;
	(void)hit;
	return 0;
}

// -- scene

void entityCollisionDo(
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
        collisionEventAdd(buf, ent->id, cur->id, hit);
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
		pent->transform,
        translationToMat4(col->centerOffset)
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

void entityCollisionPrecompute(physicsEntity* pent, meshSubmesh* sm) {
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
