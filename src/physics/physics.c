#include "physics.h"
#include "../scene/scene.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// -- simulation 

// simulates physics on a scene
void physics(scene* scn) {
	if(!scn) return;

	// update physics scene if modified
	if(scn->physicsDirty) updatePhysicsScene(scn);
}

// -- views

// max depth of scenes
#define SCN_MAX_DEPTH 16

// physics scene iterator
typedef struct {
	sceneIter base;

	// last depth 
	int lastDepth;

	// stack of transforms
	struct {
		// stack vector
		mat4 vec[SCN_MAX_DEPTH];

		// stack current pointer
		int cur;
	} stack;
} physicsSceneIter;

// gets a physics scene iterator for a scene
static physicsSceneIter getPhysicsScIter(scene* s) {
	sceneIter base = getScIter(s);

	return (physicsSceneIter){
		.base = base,

		// root transform
		.stack.vec[0] = transformToMat4(transformIdent()),

		// reset stack
		.lastDepth = 0,
		.stack.cur = 0
	};
}

// advances a physics scene iterator
static entity* physicsScIterNext(physicsSceneIter* it) {
	entity* new = scIterNext(&it->base);
	if(!new) return NULL;

	// compute delta
	int depthDelta = it->base.depth - it->lastDepth;

	// update stack cursor
	it->stack.cur += depthDelta;
	if(it->stack.cur < 1 || it->stack.cur >= SCN_MAX_DEPTH) return NULL;

	// get transform
	field* f = getField(new, PHS_TRANSFORM_NAME);
	transform tf;
	if(f) tf = ((transformField*)f)->val;
	else tf = transformIdent();

	// convert to matrix 
	mat4 local = transformToMat4(tf);

	// compose with previous transform
	it->stack.vec[it->stack.cur] =
		matMul4(it->stack.vec[it->stack.cur - 1], local);

	it->lastDepth = it->base.depth;
	return new;
}

// gets current transform from physics scene iterator
static mat4 physicsScTransform(const physicsSceneIter* it) {
	return it->stack.vec[it->stack.cur];
}

// appends physics entity to physics scene
static void appendPhysicsEntity(physicsScene* scn, physicsEntity* ent) {
	// append
	ent->next = scn->root;
	scn->root = ent;
}

void newPhysicsScene(scene* scn) {
	if(!scn) return;

	physicsScene* phs = &scn->physics;
	memset(phs, 0, sizeof(physicsScene));

	// create arena
	phs->a = newArena();
}

void updatePhysicsScene(scene* scn) {
	if(!scn) return;

	physicsScene* phs = &scn->physics;

	// rewind scene
	rewindPhysicsScene(scn);
	scn->physicsDirty = 0;

	// go through scene hierarchy
	physicsSceneIter iter = getPhysicsScIter(scn);
	do {
		entity* cur = iter.base.cur;
		mat4 curTrans = physicsScTransform(&iter);

		// get transform (field)
		field* transform = getField(cur, PHS_TRANSFORM_NAME);

		// TODO: filter by rigidbody and collider once implemented
		if(transform) {
			// create entity
			physicsEntity* ent = arenaAlloc(&phs->a, sizeof(physicsEntity));
			ent->transform = curTrans;

			// append
			appendPhysicsEntity(phs, ent);
		}
	} while(physicsScIterNext(&iter));
}

void rewindPhysicsScene(scene* scn) {
	if(!scn) return;

	physicsScene* phs = &scn->physics;

	// reset arena
	resetArena(&phs->a);

	// clear everything after arena
	memset((char*)phs + sizeof(phs->a), 0,
		sizeof(*phs) - sizeof(phs->a));
}

void freePhysicsScene(scene* scn) {
	if(!scn) return;

	physicsScene* phs = &scn->physics;

	// free arena
	freeArena(&phs->a);
}

void printPhysicsScene(scene* scn) {
	if(!scn) return;

	physicsScene* phs = &scn->physics;

	printf("%s (Physics View):\n", scn->name);

	// physics entities
	printf("Physics Entities:\n");
	physicsEntity* cur = phs->root;
	while(cur) {
		// TODO: print rigidbody and collider once implemented

		printf("Transform:\n");
		matPrint4(cur->transform);

		printf("\n");
		cur = cur->next;
	}

	printf("\n");
}
