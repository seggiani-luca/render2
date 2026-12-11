#include "spatial.h"
#include "../scene/scene.h"
#include "../exception/exception.h"
#include <string.h>

// -- spatial primitives

// -- bvh

// -- change buffer

int addDirtEvent(scene* scn, uint32_t id, dirtEventType type) {
	if(!scn) return 0;	
	
	// get buffer
	dirtEventBuffer* buf = &scn->dirtBuf;

	// full?
	if(buf->top == DIRT_SIZE_STEP - 1) return 0;

	// add event
	dirtEvent* ev = &buf->buf[buf->top++];
	ev->id = id;
	ev->type = type;

	return 1;
}

void resetDirtEvents(scene* scn) {
	if(!scn) return;	
	
	// get buffer
	dirtEventBuffer* buf = &scn->dirtBuf;

	// reset it
	buf->top = 0;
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

// -- spatial index

spatialIndex newSpatialIndex(spatialCallbacks* cbacks) {
	// allocate
	spatialIndex idx;

	// setup map
	idx.proxies = xcalloc(PROXY_SIZE_STEP, sizeof(spatialProxy));
	idx.proxyCount = 0;

	// setup callbacks
	idx.cbacks = cbacks;

	// setup BVH
	// TODO
	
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

// sets entity at certain id
int mapSet(spatialIndex* idx, uint32_t id, void* ent) {
    if(!idx) return 0;
    if(!ent) return 0;

	// first valid bucket 
    size_t start = hashId(id, PROXY_SIZE_STEP);

	// first deleted bucket
    size_t deleted = SIZE_MAX;

	// look for free slot
    for(size_t i = 0; i < PROXY_SIZE_STEP; i++) {
        size_t pos = (start + i) % PROXY_SIZE_STEP;
        spatialProxy* proxy = &idx->proxies[pos];

		// replace if already exists
		if(proxy->active == PROXY_ACTIVE && proxy->id == id) {
			idx->cbacks->free(proxy->entity, idx->cbacks->ctx);
			proxy->entity = ent;
			return 1;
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

            return 1;
        }
    }

    return 0;
}

// removes entity at certain id
int mapRemove(spatialIndex* idx, uint32_t id) {
    if(!idx) return 0;

	// first valid bucket 
    size_t start = hashId(id, PROXY_SIZE_STEP);

	// look for free slot
    for(size_t i = 0; i < PROXY_SIZE_STEP; i++) {
        size_t pos = (start + i) % PROXY_SIZE_STEP;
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
			case DIRT_MODIFY: 
			case DIRT_CREATE: 
			case DIRT_MOVE: {
    			if(ent) mapSet(idx, ev->id, ent);
    			else mapRemove(idx, ev->id);
				break;
			}
			case DIRT_DELETE: {
				mapRemove(idx, ev->id);
				break;
			}

			default: break;
		}

		// update BVH
		// TODO
	}
}

void resetSpatialIndex(spatialIndex* idx) {
    if(!idx) return;

    // destroy owned representations
    for(size_t i = 0; i < PROXY_SIZE_STEP; i++) {
        spatialProxy* proxy = &idx->proxies[i];

        if(proxy->active == PROXY_ACTIVE)
            idx->cbacks->free(proxy->entity, idx->cbacks->ctx);
    }

	idx->proxyCount = 0;
	memset(idx->proxies, 0, PROXY_SIZE_STEP * sizeof(spatialProxy));
}

void freeSpatialIndex(spatialIndex* idx) {
    if(!idx) return;

    // destroy owned representations
    for(size_t i = 0; i < PROXY_SIZE_STEP; i++) {
        spatialProxy* proxy = &idx->proxies[i];

        if(proxy->active == PROXY_ACTIVE)
            idx->cbacks->free(proxy->entity, idx->cbacks->ctx);
    }

    // free BVH
    // TODO: freeSpatialBvh(&idx->bvh);

    free(idx->proxies);
}

void printSpatialIndex(spatialIndex* idx) {
    if(!idx) return;

    printf("Spatial Index (%zu proxies)\n", idx->proxyCount);

	// go through map, printing
    for(size_t i = 0; i < PROXY_SIZE_STEP; i++) {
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
}

// -- queries

int spatialNext(spatialIter* it, void** result) {
	// TODO temporary, traversal through BVH likely cleaner
	if(!it || !it->idx || !result) return 0;

    while(it->cursor < PROXY_SIZE_STEP) {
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

spatialIter spatialRange(spatialIndex* idx, aabb bounds) {
	// TODO fat chance
}

spatialIter spatialPlane(spatialIndex* idx, plane p) {
	// TODO fat chance
}

spatialIter spatialFrustum(spatialIndex* idx, frustum f) {
	// TODO fat chance
}

spatialIter spatialRay(spatialIndex* idx, ray r) {
	// TODO fat chance
}

spatialIter spatialSphere(spatialIndex* idx, sphere s) {
	// TODO fat chance
}
