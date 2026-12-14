#ifndef SPATIAL_H
#define SPATIAL_H

#include "../math/math.h"
#include <stddef.h>
#include <stdint.h>

// forward declaration of scene 
typedef struct scene scene;

// forward declaration of entity 
typedef struct entity entity;

// -- primitives

// typedef of AABB box
typedef struct {
	float3 lower;
	float3 upper;
} aabb;

// true if b is entirely contained in a
int aabbContains(aabb a, aabb b);

// true if a and b overlap
int aabbIntersects(aabb a, aabb b);

// returns the smallest AABB containing both
aabb aabbUnion(aabb a, aabb b);

// surface area, useful for BVH insertion heuristics
float aabbSurfaceArea(aabb box);

// typedef of plane
typedef struct {
    float3 normal;
    float distance;
} plane;

// checks if an AABB lies in the half-space defined by a plane
int aabbIntersectsHalfSpace(aabb box, plane p);

// typedef of frustum
typedef enum {
    FRUSTUM_LEFT,
    FRUSTUM_RIGHT,
    FRUSTUM_TOP,
    FRUSTUM_BOTTOM,
    FRUSTUM_NEAR,
    FRUSTUM_FAR
} frustumPlanes;
typedef struct {
    plane planes[6];
} frustum;

// checks if an AABB lies within a frustum
int aabbIntersectsFrustum(aabb box, frustum f);

// ray length infinity
#define RAY_HORIZON 10000

// typedef of ray 
typedef struct {
	float3 point;
	float3 direction;
} ray;

// checks if an AABB lies on a ray
int aabbIntersectsRay(aabb box, ray r);

// -- bvh

// a BVH node, doubles as handle for BVH elements
struct bvhNode {
	// bounding box of node
	aabb bounds;

	// pointer to parent
	struct bvhNode* parent;

	// binary pointers to left and right nodes
	struct bvhNode* left;
	struct bvhNode* right;

	// object pointed to by the node, non-NULL on leaves only
	uintptr_t object;
};
typedef struct bvhNode bvhNode;

// a BVH (Bounding Volume Hierarchy) for spatial queries
struct spatialBvh {
	// root of tree
	bvhNode* root;
};
typedef struct spatialBvh spatialBvh;

// creates a new BVH
spatialBvh* bvhNew();

// resets an existing BVH
void bvhReset(spatialBvh* tree);

// frees a BVH
void bvhFree(spatialBvh* tree);

// adds an element to a BVH, returning its handle
bvhNode* bvhAdd(spatialBvh* tree, uintptr_t object, aabb bounds);

// removes an element from a BVH
int bvhRemove(spatialBvh* tree, bvhNode* node);

// updates an element in the BVH, can change the handle: returns the new one
bvhNode* bvhUpdate(spatialBvh* tree, bvhNode* node, uintptr_t object, aabb bounds);

// typedef for BVH query predicate 
typedef int (*bvhQueryFunc)(aabb bounds, void* ctx);

// BVH query predicate for simple AABB bounds check
int bvhQueryAABB(aabb bounds, void* ctx);

// BVH query predicate for frustums
int bvhQueryFrustum(aabb bounds, void* ctx);

// BVH query predicate for rays
int bvhQueryRay(aabb bounds, void* ctx);

// dispatches a query on a BVH based on a configurable predicate
size_t bvhQuery(
	spatialBvh* tree,
	uintptr_t* results,
	size_t capacity,
	bvhQueryFunc func,
	void* ctx
);

// debug prints a BVH
void bvhPrint(spatialBvh* tree);

// -- change buffer

// change (dirt) event in the scene
typedef enum {
	// an entity was modified, usually chill to update it alone
	DIRT_MODIFY,

	// an entity was deleted, remove it from views
	DIRT_DELETE,

	// an entity was created, add it to views
	DIRT_CREATE,

	// an entity was moved, means all childrens have to move too
	DIRT_MOVE
} dirtEventType;
struct dirtEvent {
	// subject entity
	uint32_t id;

	// type of event
	dirtEventType type;
};
typedef struct dirtEvent dirtEvent;

// dirty buffer size
#define DIRT_SIZE_STEP 1024

// buffer of dirt events
struct dirtEventBuffer {
	// buffer of dirt events
	dirtEvent* buf;

	// top of the event stack 
	size_t top; 

	// high water mark 
	size_t capacity;
};
typedef struct dirtEventBuffer dirtEventBuffer;

// add dirt event to buffer
int addDirtEvent(scene* scn, uint32_t id, dirtEventType type);

// poll dirt event from buffer
dirtEvent* pollDirtEvent(scene* scn);

// reset dirt event buffer 
void resetDirtEvents(scene* scn);

// free dirt event buffer 
void freeDirtEvents(scene* scn);

// -- spatial index 

// proxy buffer size
#define PROXY_SIZE_STEP 2 

// spatial filtering callbacks to run on entities
typedef struct {
    // optional callback context
    void* ctx; 
    
	// returns the filtered entity, if it is to be filtered, otherwise NULL 
    void* (*filter)(scene* scn, entity* ent, void* ctx);
	
	// frees a filtered entity
	void (*free)(void* ent, void* ctx);

	// prints an indexed entity 
    void (*print)(scene* scn, void* ent, void* ctx);

    // retrieves the entity's world-space bounds
    aabb (*bounds)(scene* scn, void* ent, void* ctx);
} spatialCallbacks;

// spatial proxy states in map
#define PROXY_EMPTY     0
#define PROXY_ACTIVE    1
#define PROXY_DELETED   2

// a spatial proxy contains an entity in the spatial index map
struct spatialProxy {
	// id of entity
	uint32_t id;

	// entity the proxy maps to
	void* entity;

	// bounds of proxy
	aabb bounds;

	// is the proxy active?
	int active;

	// BVH node
	bvhNode* bvh;
};
typedef struct spatialProxy spatialProxy;

// load factor numerator and denominator for spatial proxy map
#define LOAD_FACTOR_NUM   3
#define LOAD_FACTOR_DENOM 4

// a spatial index which allows spatial queries and traversal
struct spatialIndex {
	// proxies are generic entities in the map
	spatialProxy* proxies;

	// number of proxies
	size_t proxyCount;
	
	// capacity for proxies 
	size_t proxyCapacity;

	// spatial callbacks for index
	spatialCallbacks* cbacks;

	// BVH index 
	spatialBvh* bvh;
};
typedef struct spatialIndex spatialIndex;

// creates spatial index from a scene
spatialIndex newSpatialIndex(spatialCallbacks* cbacks);

// updates spatial index from a scene
void updateSpatialIndex(scene* scn, spatialIndex* idx);

// resets spatial index from a scene
void resetSpatialIndex(spatialIndex* idx);

// frees spatial index from a scene
void freeSpatialIndex(spatialIndex* idx);

// prints spatial index from a scene
void printSpatialIndex(spatialIndex* idx);

// -- queries

// spatial iterator typedef
struct spatialIter {
	// spatial index 
    spatialIndex* idx;

	// TODO temporary, traversal through BVH likely cleaner 
    size_t cursor;
};
typedef struct spatialIter spatialIter;

// advance spatial iterator
int spatialNext(spatialIter* it, void** result);

// queries a spatial iterator for all entities in the index 
spatialIter spatialAll(spatialIndex* idx);

// queries a spatial iterator for entities in an AABB box 
spatialIter spatialBounds(spatialIndex* idx, aabb bounds);

// queries a spatial iterator for entities in a frustum 
spatialIter spatialFrustum(spatialIndex* idx, frustum f);

// queries a spatial iterator for entities intersecting a ray 
spatialIter spatialRay(spatialIndex* idx, ray r);

#endif
