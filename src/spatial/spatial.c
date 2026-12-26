#include "exception/exception.h" // xmalloc, xcalloc, xrealloc
#include "math/math.h"           // float3, vecSub3, vecAdd3, ...
#include "scene/entity/entity.h" // entityFromId, entityFree
#include "scene/scene.h"         // scene
#include "spatial/spatial.h"     // aabb, spatialBvh, spatialIndex, dirt
#include <math.h>                // fmaxf, fminf
#include <stdint.h>              // uint32_t, SIZE_MAX, uintptr_t
#include <stdio.h>               // printf
#include <stdlib.h>              // free
#include <string.h>              // memset

// -- primitives

aabb boundsEmpty = {
    .lower = (float3){ 0.0f, 0.0f, 0.0f },
    .upper = (float3){ 0.0f, 0.0f, 0.0f }
};

int boundsAreEmpty(aabb box) {
    return
        box.lower.x == 0.0f &&
        box.lower.y == 0.0f &&
        box.lower.z == 0.0f &&
        box.upper.x == 0.0f &&
        box.upper.y == 0.0f &&
        box.upper.z == 0.0f;
}

int aabbContains(aabb a, aabb b) {
    int lower =
        (b.lower.x >= a.lower.x) &&
        (b.lower.y >= a.lower.y) &&
        (b.lower.z >= a.lower.z);

    int upper =
        (b.upper.x <= a.upper.x) &&
        (b.upper.y <= a.upper.y) &&
        (b.upper.z <= a.upper.z);

    return lower && upper;
}

int aabbIntersects(aabb a, aabb b) {
    return
        (a.lower.x <= b.upper.x && a.upper.x >= b.lower.x) &&
        (a.lower.y <= b.upper.y && a.upper.y >= b.lower.y) &&
        (a.lower.z <= b.upper.z && a.upper.z >= b.lower.z);
}

aabb aabbUnion(aabb a, aabb b) {
    float3 lower = vecMin3(a.lower, b.lower);
    float3 upper = vecMax3(a.upper, b.upper);

    aabb r = {
        .lower = lower,
        .upper = upper
    };
    return r;
}

float aabbSurfaceArea(aabb box) {
    float3 sub = vecSub3(box.upper, box.lower);

    return 2 * sub.x * sub.y +
           2 * sub.x * sub.z +
           2 * sub.y * sub.z;
}

float3 aabbCenter(aabb box) {
    return vecDiv3(
        vecAdd3(box.lower, box.upper), 2.0f
    );
}

float3 aabbExtent(aabb box) {
    return vecDiv3(
        vecSub3(box.upper, box.lower), 2.0f
    );
}

int aabbEqual(aabb a, aabb b) {
    return
        a.lower.x == b.lower.x &&
        a.lower.y == b.lower.y &&
        a.lower.z == b.lower.z &&
        a.upper.x == b.upper.x &&
        a.upper.y == b.upper.y &&
        a.upper.z == b.upper.z;
}

aabb aabbToWorld(aabb box, mat4 transform) {
    // compute center / extent representation
    float3 center = aabbCenter(box);
    float3 extent = aabbExtent(box); 

    // compute new center
    float3 newCenter = mat4TransformPoint(transform, center);

    // compute new extent
    mat3 absTransform = matAbs3(mat4ToMat3(transform));
    float3 newExtent = matVec3(absTransform, extent);

    aabb r = {
        .lower = vecSub3(newCenter, newExtent),
        .upper = vecAdd3(newCenter, newExtent)
    };
    return r;
}

int aabbIntersectsHalfSpace(aabb box, plane p) {
    // convert to plane coordinates
    box.lower = vecSub3(box.lower, p.point);
    box.upper = vecSub3(box.upper, p.point);

    // check positive
    float3 positive = {
        .x = p.normal.x >= 0.0f ? box.upper.x : box.lower.x,
        .y = p.normal.y >= 0.0f ? box.upper.y : box.lower.y,
        .z = p.normal.z >= 0.0f ? box.upper.z : box.lower.z
    };

    return vecDot3(p.normal, positive) >= 0.0f;
}

int aabbIntersectsFrustum(aabb box, frustum f) {
    // check all faces
    for(int i = 0; i < 6; i++) {
        if(!aabbIntersectsHalfSpace(box, f.planes[i]))
            return 0;
    }

    return 1;
}

int aabbIntersectsRay(aabb box, ray r) {
    // initialize t
    float tmin = 0;
    float tmax = RAY_HORIZON;

    // go through all axes
    for(int i = 0; i < 3; i++) {
        // early containment check 
        if(r.direction.dat[i] == 0.0f) {
            if(r.point.dat[i] < box.lower.dat[i] 
            || r.point.dat[i] > box.upper.dat[i]) {
                return 0;
            }

            continue;
        }

        // t for minimum and maximum coordinate of bounds
        float t1 = (box.lower.dat[i] - r.point.dat[i]) / r.direction.dat[i];
        float t2 = (box.upper.dat[i] - r.point.dat[i]) / r.direction.dat[i];

        // swap if needed
        if(t1 > t2) {
            float tmp = t1;
            t1 = t2;
            t2 = tmp;
        }

        // update bounds
        tmin = fmaxf(tmin, t1);
        tmax = fminf(tmax, t2);

        // early impossibility check
        if(tmin > tmax) return 0;
    }

    return tmax >= 0;
}

// -- bvh

spatialBvh* bvhNew() {
    spatialBvh* tree = xmalloc(sizeof(spatialBvh));
    tree->root = NULL;

    return tree;
}

// recursively removes children of BVH node
void bvhFreeChildren(bvhNode* node) {
    if(!node) return;
    bvhFreeChildren(node->left);
    bvhFreeChildren(node->right);

    free(node);
}

void bvhReset(spatialBvh* tree) {
    if(!tree) return;

    if(tree->root) bvhFreeChildren(tree->root);
    tree->root = NULL;
}

void bvhFree(spatialBvh* tree) {
    if(!tree) return;
    
    bvhReset(tree);
    free(tree);
}

// heuristic for best sibling
float bvhHeuristic(bvhNode* old, bvhNode* new) {
    float oldSurface = aabbSurfaceArea(old->bounds);
    float newSurface = aabbSurfaceArea(
            aabbUnion(old->bounds, new->bounds)
    );

    return newSurface - oldSurface;
}

// get best sibling of leaf in root
bvhNode* bvhBestSibling(bvhNode* root, bvhNode* leaf) {
    while(root->left && root->right) {
        float leftHeuristic = bvhHeuristic(root->left, leaf);
        float rightHeuristic = bvhHeuristic(root->right, leaf);

        root = leftHeuristic < rightHeuristic ? root->left : root->right;
    }

    return root;
}

// retrofits a BVH tree
static void bvhRefit(bvhNode* node) {
    while(node) {
        if(node->left && node->right) {
            node->bounds = aabbUnion(
                node->left->bounds,
                node->right->bounds
            );
        }

        node = node->parent;
    }
}


bvhNode* bvhAdd(spatialBvh* tree, uintptr_t object, aabb bounds) {
    if(!tree) return 0;

    if(boundsAreEmpty(bounds)) return NULL;

    // create leaf
    bvhNode* leaf = xmalloc(sizeof(bvhNode));
    leaf->object = object;
    leaf->bounds = bounds;
    leaf->left = NULL;
    leaf->right = NULL;

    // if root, done
    if(!tree->root) {
        leaf->parent = NULL;
        tree->root = leaf;
        return leaf;
    }
    
    // find best sibling and its old parent
    bvhNode* sibling = bvhBestSibling(tree->root, leaf);
    bvhNode* oldParent = sibling->parent;

    // create new parent
    bvhNode* newParent = xmalloc(sizeof(bvhNode));
    newParent->parent = oldParent;
    newParent->bounds = aabbUnion(leaf->bounds, sibling->bounds);

    leaf->parent = newParent;
    sibling->parent = newParent;

    newParent->left = leaf;
    newParent->right = sibling;

    if(oldParent == NULL) {
        // old parent was root
        tree->root = newParent;
    } else {
        // old parent was not root
        if(oldParent->left == sibling) oldParent->left = newParent;
        else                           oldParent->right = newParent;
    }

    // adjust bounds
    bvhRefit(leaf->parent);

    return leaf;
}

int bvhRemove(spatialBvh* tree, bvhNode* node) {
    if(!tree) return 0;
    if(!node) return 0;

    // only leaves
    if(node->left || node->right) return 0;

    if(node->parent == NULL) {
        // node was root
        tree->root = NULL;
    } else {
        // node was not root
        bvhNode* parent = node->parent;
        bvhNode* sibling;
        if(node->parent->left == node) sibling = node->parent->right;
        else                           sibling = node->parent->left;
        
        bvhNode* grandparent = parent->parent;

        if(grandparent == NULL) {
            // node was nephew (?) of root
            tree->root = sibling;
        } else {
            // node was not nephew of root
            if(grandparent->left == parent) grandparent->left = sibling;
            else                            grandparent->right = sibling;
        }
        sibling->parent = grandparent;

        free(parent);

        // adjust bounds
        bvhRefit(grandparent);
    }

    // free node
    free(node);

    return 1;
}

bvhNode* bvhUpdate(
    spatialBvh* tree,
    bvhNode* node,
    uintptr_t object,
    aabb bounds
) {
    if(!tree) return 0;
    if(!node) return 0;

    // check if the bounds have actually changed
    if(aabbEqual(bounds, node->bounds)) return node;

    // only leaves
    if(node->left || node->right) return 0;

    // should behave differently wether the bounding box has changed or not
    if(!node->parent || aabbContains(node->parent->bounds, bounds)) {
        // update data
        node->object = object;
        node->bounds = bounds;

        // adjust bounds
        bvhRefit(node->parent);
        return node;
    } else {
        // readd from scratch to avoid degradation
        bvhRemove(tree, node);
        return bvhAdd(tree, object, bounds);
    }
}

// typedef for BVH query function
typedef int (*bvhQueryFunc)(aabb bounds, void* ctx);

// queries nodes within a BVH
static void bvhQueryNode(
    bvhNode* node,
    uintptr_t* results,
    size_t capacity,
    size_t* count,
    bvhQueryFunc func,
    void* ctx
) {
    if(!node || *count >= capacity) return;

    // prune subtree
    if(!func(node->bounds, ctx)) return;

    // found leaf
    if(!node->left && !node->right) {
        results[(*count)++] = node->object;
        return;
    }

    // recurse down the tree
    bvhQueryNode(node->left, results, capacity, count, func, ctx);
    bvhQueryNode(node->right, results, capacity, count, func, ctx);
}

size_t bvhQuery(
    spatialBvh* tree,
    uintptr_t* results,
    size_t capacity,
    bvhQueryFunc func,
    void* ctx
) {
    if(!tree || !tree->root || !results || !func) return 0;

    // call recursive function
    size_t count = 0;
    bvhQueryNode(tree->root, results, capacity, &count, func, ctx);

    return count;
}

int bvhQueryAABB(aabb bounds, void* ctx) {
    return aabbIntersects(bounds, *(aabb*)ctx);
}

int bvhQueryFrustum(aabb bounds, void* ctx) {
    return aabbIntersectsFrustum(bounds, *(frustum*)ctx);
}

int bvhQueryRay(aabb bounds, void* ctx) {
    return aabbIntersectsRay(bounds, *(ray*)ctx);
}

// debug prints a BVH node
static void bvhPrintNode(bvhNode* node, int depth) {
    if(!node) return;

    for(int i = 0; i < depth; i++) {
        printf("  ");
    }

    if(!node->left && !node->right) {
        printf("Leaf %lx | ", node->object);
    } else {
        printf("Node: | ");
    }

    printf(
        "[(%.2f, %.2f, %.2f) - (%.2f, %.2f, %.2f)]\n",
        node->bounds.lower.x,
        node->bounds.lower.y,
        node->bounds.lower.z,
        node->bounds.upper.x,
        node->bounds.upper.y,
        node->bounds.upper.z
    );

    bvhPrintNode(node->left, depth + 1);
    bvhPrintNode(node->right, depth + 1);
}

void bvhPrint(spatialBvh* tree) {
    if(!tree) {
        printf("BVH: (null)\n");
        return;
    }

    printf("BVH:\n");
    bvhPrintNode(tree->root, 0);
}

// -- change buffer

int dirtEventAdd(scene* scn, uint32_t id, dirtEventType type) {
    if(!scn) return 0;  
    
    // get write buffer
    dirtEventBuffer* buf = &scn->dirtWriteBuf;

    // full?
    if(buf->top == buf->capacity) {
        // raise high water mark
        size_t cap = buf->capacity ? buf->capacity * 2 : DIRT_SIZE_STEP;
        buf->buf = xrealloc(buf->buf, cap * sizeof(dirtEvent));
        buf->capacity = cap;
    }

    // add event
    dirtEvent* ev = &buf->buf[buf->top++];
    ev->id = id;
    ev->type = type;

    return 1;
}

dirtEvent* dirtEventPoll(scene* scn) {
    if(!scn) return NULL;
    
    // get read buffer
    dirtEventBuffer* buf = &scn->dirtReadBuf;
    static size_t idx = 0;

    // auto prime
    if(idx == buf->top) {
        idx = 0;
        return NULL;
    }
    
    return &buf->buf[idx++];
}

void dirtEventsSwap(scene* scn) {
    if(!scn) return;

    // consume deletion events
    for(size_t i = 0; i < scn->dirtReadBuf.top; i++) {
        dirtEvent* ev = &scn->dirtReadBuf.buf[i];
        if(ev->type == DIRT_DELETE) {
            // free entity
            entity* ent = entityFromId(ev->id);
            entityFree(ent);
        }
    }

    // clear consumed read buffer
    scn->dirtReadBuf.top = 0;

    // swap read and write buffers
    dirtEventBuffer tmp = scn->dirtReadBuf;
    scn->dirtReadBuf = scn->dirtWriteBuf;
    scn->dirtWriteBuf = tmp;
}

void dirtEventsReset(scene* scn) {
    if(!scn) return;    
    
    // reset both buffers
    scn->dirtReadBuf.top = 0;
    scn->dirtWriteBuf.top = 0;
}

void dirtEventsFree(scene* scn) {
    if(!scn) return;

    free(scn->dirtReadBuf.buf);
    free(scn->dirtWriteBuf.buf);
}

// -- spatial map

spatialMap* mapNew() {
    spatialMap* map = xmalloc(sizeof(spatialMap));
    map->proxies = xcalloc(PROXY_SIZE_STEP, sizeof(spatialProxy));
    map->proxyCount = 0;
    map->proxyCapacity = PROXY_SIZE_STEP;

    return map;
}

void mapReset(spatialMap* map, spatialCallbacks* cbacks) {
    if(!map) return;

    // destroy owned representations
    if(cbacks && cbacks->free) {
        for(size_t i = 0; i < map->proxyCapacity; i++) {
            spatialProxy* proxy = &map->proxies[i];

            if(proxy->active == PROXY_ACTIVE)
                cbacks->free(proxy->entity, cbacks->ctx);
        }
    }

    map->proxyCount = 0;
    memset(map->proxies, 0, map->proxyCapacity * sizeof(spatialProxy));
}

void mapFree(spatialMap* map, spatialCallbacks* cbacks) {
    if(!map) return;

    mapReset(map, cbacks);
    free(map->proxies);
    free(map);
}

// quick hash for proxies
static size_t hashId(uint32_t id, size_t capacity) {
    id ^= id >> 16;
    id *= 0x7feb352d;
    id ^= id >> 15;
    id *= 0x846ca68b;
    id ^= id >> 16;

    return id % capacity;
}

// helper for map reashing 
static void mapRehash(spatialMap* map, spatialProxy* proxy) {
    // first valid bucket
    size_t start = hashId(proxy->id, map->proxyCapacity);

    // look for free slot
    for(size_t i = 0; i < map->proxyCapacity; i++) {
        size_t pos = (start + i) % map->proxyCapacity;
        spatialProxy* p = &map->proxies[pos];

        // only if free
        if(p->active != PROXY_ACTIVE) {
            // create proxy
            *p = *proxy; 

            // update count
            map->proxyCount++;
            
            return;
        }
    }
}

spatialProxy* mapGet(spatialMap* map, uint32_t id) {
    if(!map) return 0;

    // first valid bucket 
    size_t start = hashId(id, map->proxyCapacity);

    // look for free slot
    for(size_t i = 0; i < map->proxyCapacity; i++) {
        size_t pos = (start + i) % map->proxyCapacity;
        spatialProxy* proxy = &map->proxies[pos];

        // replace if already exists
        if(proxy->active == PROXY_ACTIVE && proxy->id == id) {
            // found it
            return proxy;
        }

    }

    // not found
    return NULL;
}

spatialProxy* mapSet(spatialMap* map, uint32_t id, void* ent, spatialCallbacks* cbacks) {
    if(!map) return 0;
    if(!ent) return 0;

    // first valid bucket 
    size_t start = hashId(id, map->proxyCapacity);

    // first deleted bucket
    size_t deleted = SIZE_MAX;

    // was a new entry added?
    int grow = 0;

    // look for free slot
    for(size_t i = 0; i < map->proxyCapacity; i++) {
        size_t pos = (start + i) % map->proxyCapacity;
        spatialProxy* proxy = &map->proxies[pos];

        // replace if already exists
        if(proxy->active == PROXY_ACTIVE && proxy->id == id) {
            // don't alias
            if(proxy->entity != ent) {
                if(cbacks && cbacks->free)
                    cbacks->free(proxy->entity, cbacks->ctx);
                proxy->entity = ent;
            }

            return proxy;
        }

        // if deleted, mark it 
        if(proxy->active == PROXY_DELETED && deleted == SIZE_MAX) {
            deleted = pos;
        }

        // go all the way to the first empty slot 
        if(proxy->active == PROXY_EMPTY) {
            // did we have a deleted slot?
            if(deleted != SIZE_MAX) {
                proxy = &map->proxies[deleted];
            }

            // create proxy
            *proxy = (spatialProxy) {
                .id = id,
                .entity = ent,
                .active = PROXY_ACTIVE
            };

            // update count
            map->proxyCount++;
            
            grow = 1;
            break;
        }
    }

    // no free ones, try the deleted slot
    if(!grow && deleted != SIZE_MAX) {
        spatialProxy* proxy = &map->proxies[deleted];

        *proxy = (spatialProxy) {
            .id = id,
            .entity = ent,
            .active = PROXY_ACTIVE
        };

        // update count
        map->proxyCount++;
        
        grow = 1;
    }

    // check if the map should grow
    if(grow) {
        // calculate load factor
        int overload = (map->proxyCount    * LOAD_FACTOR_DENOM)
                     > (map->proxyCapacity * LOAD_FACTOR_NUM);

        if(overload) {
            // grow map
            size_t oldCap = map->proxyCapacity;
            size_t newCap = oldCap * 2;

            spatialProxy* oldMap = map->proxies;
            spatialProxy* newMap = xcalloc(newCap, sizeof(spatialProxy));
            
            // set new map
            map->proxies = newMap;
            map->proxyCount = 0;
            map->proxyCapacity = newCap;

            // rehash 
            for(size_t i = 0; i < oldCap; i++) {
                spatialProxy* p = &oldMap[i];

                if(p->active == PROXY_ACTIVE) mapRehash(map, p);
            }

            free(oldMap);
        }

        return mapGet(map, id);
    } else return NULL;
}

int mapRemove(spatialMap* map, uint32_t id, spatialCallbacks* cbacks) {
    if(!map) return 0;

    // first valid bucket 
    size_t start = hashId(id, map->proxyCapacity);

    // look for free slot
    for(size_t i = 0; i < map->proxyCapacity; i++) {
        size_t pos = (start + i) % map->proxyCapacity;
        spatialProxy* proxy = &map->proxies[pos];

        // empty means done
        if(proxy->active == PROXY_EMPTY)
            return 0;

        // found it
        if(proxy->active == PROXY_ACTIVE && proxy->id == id) {
            if(cbacks && cbacks->free)
                cbacks->free(proxy->entity, cbacks->ctx);
            proxy->entity = NULL;
            proxy->active = PROXY_DELETED;
            map->proxyCount--;
            
            return 1;
        }
    }

    return 0;
}

void mapPrint(spatialMap* map, spatialCallbacks* cbacks) {
    if(!map) {
        printf("Map: (null)\n");
        return;
    }

    printf("Map (%zu proxies):\n", map->proxyCount);

    // go through map, printing
    for(size_t i = 0; i < map->proxyCapacity; i++) {
        spatialProxy* proxy = &map->proxies[i];

        if(proxy->active != PROXY_ACTIVE)
            continue;

        printf("[%zu] Entity ID: %u\n", i, proxy->id);

        // print domain specific state
        if(cbacks && cbacks->print) {
            cbacks->print(
                NULL,
                proxy->entity,
                cbacks->ctx
            );
        }
    }
}

// -- spatial index

spatialIndex spatialIndexNew(spatialCallbacks* cbacks) {
    // allocate
    spatialIndex idx;

    // setup map
    idx.map = mapNew();

    // setup callbacks
    idx.cbacks = cbacks;

    // setup BVH
    idx.bvh = bvhNew();

    return idx;
}

// update BVH bounds for an existing proxy
static void updateProxyBounds(
    scene* scn,
    spatialIndex* idx,
    spatialProxy* proxy
) {
    // get the updated bounds
    aabb bounds = idx->cbacks->bounds(
        scn, proxy->entity, idx->cbacks->ctx
    );

    // check if the bounds are empty
    if(boundsAreEmpty(bounds)) {
        // if it was in BVH, remove from it
        if(proxy->bvh) bvhRemove(idx->bvh, proxy->bvh);

        proxy->bvh = NULL;
    } else {
        // if it was in BVH, update in it
        if(proxy->bvh) proxy->bvh = bvhUpdate(
            idx->bvh, proxy->bvh, proxy->id, bounds
        );

        // otherwise add to it
        else proxy->bvh = bvhAdd(idx->bvh, proxy->id, bounds);
    }
}

void spatialIndexUpdate(scene* scn, spatialIndex* idx) {
    // poll changes
    dirtEvent* ev;
    while((ev = dirtEventPoll(scn))) {
        // check if we already tracked this entity
        spatialProxy* proxy = mapGet(idx->map, ev->id);

        // update map
        switch(ev->type) {

            // MOVE means the entity moved, without changing its components
            case DIRT_MOVE:
            // MODIFY means anything might have happened, filter the entity and recompute bounds
            case DIRT_MODIFY:
            // CREATE means the entity was never seen before in the index
            case DIRT_CREATE: {
                // filter entity
                void* ent = idx->cbacks->filter(
                    scn,
                    entityFromId(ev->id),
                    idx->cbacks->ctx
                );

                // entity existing means we should add / modify it
                if(ent) {
                    // update the map
                    proxy = mapSet(idx->map, ev->id, ent, idx->cbacks);

                    // get the updated bounds and update the BVH
                    updateProxyBounds(scn, idx, proxy);

                // NULL entity means it's not to be tracked anymore: if we tracked it, remove it
                } else if(proxy) {
                    // remove from BVH if present
                    if(proxy->bvh) bvhRemove(idx->bvh, proxy->bvh);

                    // remove from map
                    mapRemove(idx->map, ev->id, idx->cbacks);
                }
            } break;

            // DELETE means we deleted this entity
            case DIRT_DELETE: {
                // if we didn't track it, do nothing
                if(!proxy) break;

                // remove from BVH if it was there
                if(proxy->bvh) bvhRemove(idx->bvh, proxy->bvh);

                // remove from map
                mapRemove(idx->map, ev->id, idx->cbacks);
            } break;

            default: break;
        }
    }
}

void spatialIndexReset(spatialIndex* idx) {
    if(!idx) return;

    // reset map
    mapReset(idx->map, idx->cbacks);

    // reset BVH
    bvhReset(idx->bvh);
}

void spatialIndexFree(spatialIndex* idx) {
    if(!idx) return;

    // free map
    mapFree(idx->map, idx->cbacks);

    // free BVH
    bvhFree(idx->bvh);
}

void spatialIndexPrint(spatialIndex* idx) {
    if(!idx) return;

    printf("Spatial Index:\n");

    // print map
    mapPrint(idx->map, idx->cbacks);

    // print BVH
    bvhPrint(idx->bvh);
}

// -- queries

void* spatialQueryId(spatialIndex* idx, uint32_t id) {
	// just a thin wrapper on the entity map
    spatialProxy* proxy = mapGet(idx->map, id);
    return proxy ? proxy->entity : NULL;
}

int spatialNext(spatialIter* it, void** result) {
    if(!it || !it->idx || !it->idx->map || !result) return 0;

    // on all entries, use the map
    if(it->all) {
        while(it->cursor < it->idx->map->proxyCapacity) {
            spatialProxy* proxy = &it->idx->map->proxies[it->cursor++];

            if(proxy->active != PROXY_ACTIVE)
                continue;

            *result = proxy->entity;
            return 1;
        }

        it->cursor = 0;
        *result = NULL;
        return 0;
    }

    // otherwise use the result buffer of the spatial query
    while(it->cursor < it->count) {
        uint32_t id = (uint32_t)it->results[it->cursor++];
        spatialProxy* proxy = mapGet(it->idx->map, id);
        if(!proxy) continue;

        *result = proxy->entity;
        return 1;
    }

    it->cursor = 0;
    *result = NULL;
    return 0;
}

spatialIter spatialAll(spatialIndex* idx) {
    return (spatialIter) {
        .idx = idx,
        .cursor = 0,
        .count = 0,
        .all = 1
    };
}

spatialIter spatialQuery(spatialIndex* idx, bvhQueryFunc func, void* ctx) {
    spatialIter it = {
        .idx = idx,
        .cursor = 0,
        .count = 0,
        .all = 0
    };

    if(idx && idx->bvh) {
        it.count = bvhQuery(
            idx->bvh,
            it.results,
            SPATIAL_QUERY_CAPACITY,
            func,
            ctx
        );
    }

    return it;
}
