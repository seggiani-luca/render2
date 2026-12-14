#include "spatial.h"
#include "../scene/scene.h"
#include "../exception/exception.h"
#include <string.h>
#include <math.h>

// -- primitives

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

int aabbIntersectsHalfSpace(aabb box, plane p) {
    float3 positive = {
        .x = p.normal.x >= 0 ? box.upper.x : box.lower.x,
        .y = p.normal.y >= 0 ? box.upper.y : box.lower.y,
        .z = p.normal.z >= 0 ? box.upper.z : box.lower.z
    };

    return vecDot3(p.normal, positive) + p.distance >= 0;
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
        if(r.direction.dat[i] == 0) {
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

int addDirtEvent(scene* scn, uint32_t id, dirtEventType type) {
	if(!scn) return 0;	
	
	// get buffer
	dirtEventBuffer* buf = &scn->dirtBuf;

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

dirtEvent* pollDirtEvent(scene* scn) {
	if(!scn) return NULL;
	
	// get buffer
	dirtEventBuffer* buf = &scn->dirtBuf;
	static size_t idx = 0;

	// auto prime
	if(idx == buf->top) {
		idx = 0;
		return NULL;
	}
	
	return &buf->buf[idx++];
}

void resetDirtEvents(scene* scn) {
	if(!scn) return;	
	
	// get buffer
	dirtEventBuffer* buf = &scn->dirtBuf;

	// reset it
	buf->top = 0;
}

void freeDirtEvents(scene* scn) {
	// get buffer
	dirtEventBuffer* buf = &scn->dirtBuf;

	free(buf->buf);
}

// -- spatial index

spatialIndex newSpatialIndex(spatialCallbacks* cbacks) {
	// allocate
	spatialIndex idx;

	// setup map
	idx.proxies = xcalloc(PROXY_SIZE_STEP, sizeof(spatialProxy));
	idx.proxyCount = 0;
	idx.proxyCapacity = PROXY_SIZE_STEP;

	// setup callbacks
	idx.cbacks = cbacks;

	// setup BVH
	idx.bvh = bvhNew();

	return idx;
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
static void mapRehash(spatialIndex* idx, spatialProxy* proxy) {
	// first valid bucket
    size_t start = hashId(proxy->id, idx->proxyCapacity);

	// lok for free slot
    for(size_t i = 0; i < idx->proxyCapacity; i++) {
        size_t pos = (start + i) % idx->proxyCapacity;
        spatialProxy* p = &idx->proxies[pos];

		// only if free
        if(p->active != PROXY_ACTIVE) {
			// create proxy
            *p = *proxy; 

			// update count
            idx->proxyCount++;
            
			return;
        }
    }
}

// gets proxy from map
spatialProxy* mapGet(spatialIndex* idx, uint32_t id) {
    if(!idx) return 0;

	// first valid bucket 
    size_t start = hashId(id, idx->proxyCapacity);

	// look for free slot
    for(size_t i = 0; i < idx->proxyCapacity; i++) {
        size_t pos = (start + i) % idx->proxyCapacity;
        spatialProxy* proxy = &idx->proxies[pos];

		// replace if already exists
		if(proxy->active == PROXY_ACTIVE && proxy->id == id) {
			// found it
			return proxy;
		}

	}

	// not found
	return NULL;
}

// sets entity at certain id
spatialProxy* mapSet(spatialIndex* idx, uint32_t id, void* ent) {
    if(!idx) return 0;
    if(!ent) return 0;

	// first valid bucket 
    size_t start = hashId(id, idx->proxyCapacity);

	// first deleted bucket
    size_t deleted = SIZE_MAX;

	// was a new entry added?
	int grow = 0;

	// look for free slot
    for(size_t i = 0; i < idx->proxyCapacity; i++) {
        size_t pos = (start + i) % idx->proxyCapacity;
        spatialProxy* proxy = &idx->proxies[pos];

		// replace if already exists
		if(proxy->active == PROXY_ACTIVE && proxy->id == id) {
			// don't alias
			if(proxy->entity != ent) {
				idx->cbacks->free(proxy->entity, idx->cbacks->ctx);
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
                proxy = &idx->proxies[deleted];
			}

			// create proxy
            *proxy = (spatialProxy) {
                .id = id,
                .entity = ent,
                .active = PROXY_ACTIVE
            };

			// update count
            idx->proxyCount++;
			
			grow = 1;
			break;
        }
    }

	// no free ones, try the deleted slot
	if(!grow && deleted != SIZE_MAX) {
		spatialProxy* proxy = &idx->proxies[deleted];

		*proxy = (spatialProxy) {
			.id = id,
			.entity = ent,
			.active = PROXY_ACTIVE
		};

		// update count
		idx->proxyCount++;
		
		grow = 1;
	}

	// check if the map should grow
	if(grow) {
		// calculate load factor
		int overload = (idx->proxyCount    * LOAD_FACTOR_DENOM)
		             > (idx->proxyCapacity * LOAD_FACTOR_NUM);

		if(overload) {
			// grow map
			size_t oldCap = idx->proxyCapacity;
			size_t newCap = oldCap * 2;

			spatialProxy* oldMap = idx->proxies;
			spatialProxy* newMap = xcalloc(newCap, sizeof(spatialProxy));
			
			// set new map
			idx->proxies = newMap;
			idx->proxyCount = 0;
			idx->proxyCapacity = newCap;

			// rehash 
			for(size_t i = 0; i < oldCap; i++) {
				spatialProxy* p = &oldMap[i];

				if(p->active == PROXY_ACTIVE) mapRehash(idx, p);
			}

			free(oldMap);
		}

		return mapGet(idx, id);
	} else return NULL;
}

// removes entity at certain id
int mapRemove(spatialIndex* idx, uint32_t id) {
    if(!idx) return 0;

	// first valid bucket 
    size_t start = hashId(id, idx->proxyCapacity);

	// look for free slot
    for(size_t i = 0; i < idx->proxyCapacity; i++) {
        size_t pos = (start + i) % idx->proxyCapacity;
        spatialProxy* proxy = &idx->proxies[pos];

		// empty means done
        if(proxy->active == PROXY_EMPTY)
            return 0;

		// found it
        if(proxy->active == PROXY_ACTIVE && proxy->id == id) {
			idx->cbacks->free(proxy->entity, idx->cbacks->ctx);
			proxy->entity = NULL;
			proxy->active = PROXY_DELETED;
			idx->proxyCount--;
			
			return 1;
        }
    }

    return 0;
}

void updateSpatialIndex(scene* scn, spatialIndex* idx) {
	// poll changes
	dirtEvent* ev;
	while((ev = pollDirtEvent(scn))) {
		// filter entity if needed
		void* ent = NULL;
		if(ev->type != DIRT_DELETE) {
			ent = idx->cbacks->filter(
				scn,
				entityFromId(ev->id),
				idx->cbacks->ctx
			);
		}

		// update map
		switch(ev->type) {
			case DIRT_MOVE:
			case DIRT_MODIFY: {
				spatialProxy* proxy = mapGet(idx, ev->id);
				if(!proxy) {
					logEvent(ERROR, SCENE, "BVH became inconsistent at modify of id %d", ev->id);
					continue;
				}
				bvhNode* node = proxy->bvh;

    			if(ent) {
					spatialProxy* newProxy = mapSet(idx, ev->id, ent);
					newProxy->bvh = bvhUpdate(idx->bvh, node, ev->id,
						idx->cbacks->bounds(scn, ent, idx->cbacks->ctx)
					);
				} else {
					bvhRemove(idx->bvh, proxy->bvh);
					mapRemove(idx, ev->id);
				}
				break;
			}

			case DIRT_CREATE: {
    			if(ent) {
					spatialProxy* newProxy = mapSet(idx, ev->id, ent);
					newProxy->bvh = bvhAdd(idx->bvh, ev->id,
						idx->cbacks->bounds(scn, ent, idx->cbacks->ctx)
					);
				}
				break;
			}

			case DIRT_DELETE: {
				spatialProxy* proxy = mapGet(idx, ev->id);
				if(!proxy) {
					logEvent(ERROR, SCENE, "BVH became inconsistent at delete of id %d", ev->id);
					continue;
				}

				bvhRemove(idx->bvh, proxy->bvh);
				mapRemove(idx, ev->id);
				break;
			}

			default: break;
		}
	}
}

void resetSpatialIndex(spatialIndex* idx) {
    if(!idx) return;

    // destroy owned representations
    for(size_t i = 0; i < idx->proxyCapacity; i++) {
        spatialProxy* proxy = &idx->proxies[i];

        if(proxy->active == PROXY_ACTIVE)
            idx->cbacks->free(proxy->entity, idx->cbacks->ctx);
    }

	idx->proxyCount = 0;
	memset(idx->proxies, 0, idx->proxyCapacity * sizeof(spatialProxy));

	// reset BVH
	bvhReset(idx->bvh);
}

void freeSpatialIndex(spatialIndex* idx) {
    if(!idx) return;

    // destroy owned representations
    for(size_t i = 0; i < idx->proxyCapacity; i++) {
        spatialProxy* proxy = &idx->proxies[i];

        if(proxy->active == PROXY_ACTIVE)
            idx->cbacks->free(proxy->entity, idx->cbacks->ctx);
    }

    // free BVH
	bvhFree(idx->bvh);

    free(idx->proxies);
}

void printSpatialIndex(spatialIndex* idx) {
    if(!idx) return;

    printf("Spatial Index (%zu proxies)\n", idx->proxyCount);

	// go through map, printing
    for(size_t i = 0; i < idx->proxyCapacity; i++) {
        spatialProxy* proxy = &idx->proxies[i];

        if(proxy->active != PROXY_ACTIVE)
            continue;

        printf("[%zu] Entity ID: %u\n", i, proxy->id);

		// print domain specific state
        if(idx->cbacks->print) {
            idx->cbacks->print(
                NULL,
                proxy->entity,
                idx->cbacks->ctx
            );
		}
    }

	// print BVH
	bvhPrint(idx->bvh);
}

// -- queries

int spatialNext(spatialIter* it, void** result) {
	// TODO temporary, traversal through BVH likely cleaner
	if(!it || !it->idx || !result) return 0;

    while(it->cursor < it->idx->proxyCapacity) {
        spatialProxy* proxy = &it->idx->proxies[it->cursor++];

        if(proxy->active != PROXY_ACTIVE)
            continue;

        *result = proxy->entity;
        return 1;
    }

    return 0;
}

spatialIter spatialAll(spatialIndex* idx) {
	// TODO temporary, traversal through BVH likely cleaner 
	return (spatialIter) {
        .idx = idx,
        .cursor = 0
    };
}

spatialIter spatialBounds(spatialIndex* idx, aabb bounds) {

}

spatialIter spatialFrustum(spatialIndex* idx, frustum f) {

}

spatialIter spatialRay(spatialIndex* idx, ray r) {

}
