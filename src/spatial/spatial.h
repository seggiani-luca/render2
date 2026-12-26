#ifndef SPATIAL_H
#define SPATIAL_H

#include "math/math.h" // float3, mat4, quat, transform
#include <stddef.h>    // size_t, NULL, offsetof
#include <stdint.h>    // uint32_t, uintptr_t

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

// default empty bound definition
extern aabb boundsEmpty;

// checks if bounds are empty
int boundsAreEmpty(aabb box);

// true if b is entirely contained in a
int aabbContains(aabb a, aabb b);

// true if a and b overlap
int aabbIntersects(aabb a, aabb b);

// returns the smallest AABB containing both
aabb aabbUnion(aabb a, aabb b);

// surface area, useful for BVH insertion heuristics
float aabbSurfaceArea(aabb box);

// are two AABBs equal?
int aabbEqual(aabb a, aabb b);

// gets the AABB of an OBB obtained by transforming an AABB 
aabb aabbToWorld(aabb box, mat4 transform);

// gets AABB center
float3 aabbCenter(aabb box);

// gets AABB extent 
float3 aabbExtent(aabb box);

// typedef of plane
typedef struct {
    float3 point;
    float3 normal;
} plane;

// checks if an AABB lies in the positive half-space defined by a plane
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
int dirtEventAdd(scene* scn, uint32_t id, dirtEventType type);

// poll dirt event from buffer
dirtEvent* dirtEventPoll(scene* scn);

// swap dirt event read/write buffers (clearing old read buffer)
void dirtEventsSwap(scene* scn);

// reset dirt event buffer 
void dirtEventsReset(scene* scn);

// free dirt event buffer 
void dirtEventsFree(scene* scn);

// -- spatial index 

// proxy buffer size
#define PROXY_SIZE_STEP 512 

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

    // retrieves the entity's world-space bounds,
    // return emptyBounds on non-geometric objects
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

// spatial map within the index
struct spatialMap {
    // proxies are generic entities in the map
    spatialProxy* proxies;

    // number of proxies
    size_t proxyCount;
    
    // capacity for proxies 
    size_t proxyCapacity;
};
typedef struct spatialMap spatialMap;

// creates a new spatial map
spatialMap* mapNew();

// resets an existing spatial map
void mapReset(spatialMap* map, spatialCallbacks* cbacks);

// frees a spatial map
void mapFree(spatialMap* map, spatialCallbacks* cbacks);

// gets proxy from spatial map
spatialProxy* mapGet(spatialMap* map, uint32_t id);

// sets entity at certain id in spatial map
spatialProxy* mapSet(spatialMap* map, uint32_t id, void* ent, spatialCallbacks* cbacks);

// removes entity at certain id from spatial map
int mapRemove(spatialMap* map, uint32_t id, spatialCallbacks* cbacks);

// debug prints a spatial map
void mapPrint(spatialMap* map, spatialCallbacks* cbacks);

// a spatial index which allows spatial queries and traversal
struct spatialIndex {
    // spatial callbacks for index
    spatialCallbacks* cbacks;

    // map
    spatialMap* map;

    // BVH index 
    spatialBvh* bvh;
};
typedef struct spatialIndex spatialIndex;

// creates spatial index from a scene
spatialIndex spatialIndexNew(spatialCallbacks* cbacks);

// updates spatial index from a scene
void spatialIndexUpdate(scene* scn, spatialIndex* idx);

// resets spatial index from a scene
void spatialIndexReset(spatialIndex* idx);

// frees spatial index from a scene
void spatialIndexFree(spatialIndex* idx);

// prints spatial index from a scene
void spatialIndexPrint(spatialIndex* idx);

// -- queries

// gets entity with given id in spatial iterator
void* spatialQueryId(spatialIndex* idx, uint32_t id);

// fixed buffer capacity for spatial query results
#define SPATIAL_QUERY_CAPACITY 4096

// spatial iterator typedef
struct spatialIter {
    // spatial index 
    spatialIndex* idx;

    // cursor in results or map
    size_t cursor;

    // number of query results
    size_t count;

    // whether iterating all proxies in map
    int all;

    // fixed buffer for BVH query results
    uintptr_t results[SPATIAL_QUERY_CAPACITY];
};
typedef struct spatialIter spatialIter;

// advance spatial iterator
int spatialNext(spatialIter* it, void** result);

// queries a spatial iterator for all entities in the index 
spatialIter spatialAll(spatialIndex* idx);

// queries a spatial iterator with a configurable predicate
spatialIter spatialQuery(spatialIndex* idx, bvhQueryFunc func, void* ctx);

#endif
