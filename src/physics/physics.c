#include "physics.h"
#include "../scene/scene.h"
#include <math.h>

// -- collision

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

// the collision matrix for the given collider shapes is:
//
//              |  BOX      ELLIPSOID  MESH
// -------------+-------------------------------
// BOX          |  OBB-OBB  OBB-Ell.   OBB-Mesh
// ELLIPSOID    |  /        Ell.-Ell.  Ell.-Mesh
// MESH         |  /        /          Mesh-Mesh
//
// plus on raycast check function per shape

// typedef for collision function
typedef int (*collisionFunc)(void* a, void* b, collisionHit* hit);

// OBB helper: fins the vertex at a certain index
float3 obbVertex(obb* box, int index) {
    float4 vertex = {
        index & 1 ? box->bounds.upper.x : box->bounds.lower.x,
        index & 2 ? box->bounds.upper.y : box->bounds.lower.y,
        index & 4 ? box->bounds.upper.z : box->bounds.lower.z,
		1.0f
    };

    float4 vertexProj = matVec4(box->transform, vertex);
	return (float3){ vertexProj.x, vertexProj.y, vertexProj.z };
}

// OBB helper: finds the axis at a certain index
float3 obbAxis(obb* box, int index) {
    switch(index) {
        case 0: return *(float3*)mat4ExRight(&box->transform);
        case 1: return *(float3*)mat4ExUp(&box->transform);
        case 2: return *(float3*)mat4ExForward(&box->transform);
    }

    return (float3){0};
}

// projects vertex to separating axis, adjourning min and max 
void collideProjectMinMax(float3 vertex, float3 axis, float* min, float* max) {
	float dot = vecDot3(vertex, axis);
	if(dot < *min) *min = dot;
	if(dot > *max) *max = dot;
}

// checks if min and max bounds intersect
int collideIntersectMinMax(float aMin, float aMax, float bMin, float bMax) {
	return (aMax >= bMin) && (bMax >= aMin);
}

// does the projection and check step of the SAT theorem algorithm
int collideProjectSAT(
    float3 axis,
    float3* aVertices,
    int aCount,
    float3* bVertices,
    int bCount,
    float* penetration
) {
    float norm = vecNorm3(axis);
    if(norm < EPSILON) return 1;

    float aMin = INFINITY, aMax = -INFINITY;
    float bMin = INFINITY, bMax = -INFINITY;

	// check a's vertices
    for(int i = 0; i < aCount; i++)
        collideProjectMinMax(aVertices[i], axis, &aMin, &aMax);

	// check b's vertices
    for(int i = 0; i < bCount; i++)
        collideProjectMinMax(bVertices[i], axis, &bMin, &bMax);

    if(!collideIntersectMinMax(aMin, aMax, bMin, bMax))
        return 0;

	// update penetration
	float d = fminf(aMax - bMin, bMax - aMin);
	d /= norm;
	if(d < *penetration) *penetration = d;

    return 1;
}

// collision (1, 1) between OBB and OBB
int collideBoxBox(
    void* av,
    void* bv,
    collisionHit* result
) {
	obb* a = av;
	obb* b = bv;

	float aMin, aMax, bMin, bMax;
	float3 axis;
	float penetration = INFINITY;

	// precompute vertices
	float3 aVertices[8];
	float3 bVertices[8];
	for(int i = 0; i < 8; i++) {
		aVertices[i] = obbVertex(a, i);
		bVertices[i] = obbVertex(b, i);
	}

	// check a's normals
	for(int i = 0; i < 3; i++) {
		aMin = bMin = INFINITY;
		aMax = bMax = -INFINITY;
	
		// get axis
		axis = obbAxis(a, i);
	
		// test
		if(!collideProjectSAT(axis, aVertices, 8, bVertices, 8, &penetration))
    		return 0;
	}

	// check b's normals
	for(int i = 0; i < 3; i++) {
		aMin = bMin = INFINITY;
		aMax = bMax = -INFINITY;
	
		// get axis
		axis = obbAxis(b, i);
	
		// test
		if(!collideProjectSAT(axis, aVertices, 8, bVertices, 8, &penetration))
    		return 0;
	}

	// check the cross products
	for(int i = 0; i < 3; i++) {
		for(int j = 0; j < 3; j++) {
			aMin = bMin = INFINITY;
			aMax = bMax = -INFINITY;
		
			// get axis
			float3 aAxis = obbAxis(a, i);
			float3 bAxis = obbAxis(b, j);
			axis = vecCross3(aAxis, bAxis);
	
			// test
			if(!collideProjectSAT(axis, aVertices, 8, bVertices, 8, &penetration))
				return 0;
		}
	}

	// approximate normal
	float3 aPoint = *(float3*)mat4ExPosition(&a->transform);
	float3 bPoint = *(float3*)mat4ExPosition(&b->transform);
	float3 distance = vecSub3(aPoint, bPoint);
	float3 normal = vecNormalized3(distance);

	// approximate contact point (very rough!)
	float3 point = vecAdd3(bPoint, vecDiv3(distance, 2));

	// fill result
	result->point = point;
	result->normal = normal;
	result->penetration = penetration;

	return 1;
}

int collideBoxEllipsoid(
    void* av,
    void* bv,
    collisionHit* result
) {
	obb* a = av;
	ellipsoid* b = bv;
}

int collideBoxMesh(
    void* av,
    void* bv,
    collisionHit* result
) {
	obb* a = av;
	meshCollider* b = bv;
}

int collideEllipsoidEllipsoid(
    void* av,
    void* bv,
    collisionHit* result
) {
	ellipsoid* a = av;
	ellipsoid* b = bv;
}

int collideEllipsoidMesh(
    void* av,
    void* bv,
    collisionHit* result
) {
	ellipsoid* a = av;
	meshCollider* b = bv;
}

int collideMeshMesh(
    void* av,
    void* bv,
    collisionHit* result
) {
	meshCollider* a = av;
	meshCollider* b = bv;
}

// -- raycast

int raycastBox(
    ray* r,
    obb* box,
    rayHit* hit
) {

}

int raycastEllipsoid(
    ray* r,
    ellipsoid* ellipsoid,
    rayHit* hit
) {

}

int raycastMesh(
    ray* r,
    meshSubmesh* mesh,
    mat4* transform,
    rayHit* hit
) {

}

// collision function matrix
collisionFunc collisionMatrix[3][3] = {
	{ collideBoxBox, collideBoxEllipsoid,       collideBoxMesh       },
	{ NULL,          collideEllipsoidEllipsoid, collideEllipsoidMesh },
	{ NULL,          NULL,                      collideMeshMesh      }
};

// -- integration 

// find collisions of a physical entity, filling a buffer
void collideEntity(
    spatialIndex* index,
    collisionEventBuffer* buf,
    physicsEntity* ent
) {
    // query overlapping bounds
    spatialIter iter = spatialQuery(index, bvhQueryAABB, &ent->bounds);
    physicsEntity* cur;

    while(spatialNext(&iter, (void**)&cur)) {
        // avoid self-collision and duplicate pairs
        if(cur->id <= ent->id) continue;

        // prepare collision data
        collisionHit hit;

        // dispatch collision handler
        int neg = ent->col->shape > cur->col->shape;
        collisionFunc func = !neg ?
            collisionMatrix[ent->col->shape][cur->col->shape] :
            collisionMatrix[cur->col->shape][ent->col->shape];

        if(!func) continue;

        int collided = !neg ?
            func(&ent->collision, &cur->collision, &hit) :
            func(&cur->collision, &ent->collision, &hit);

        if(!collided) continue;

        // append collision event
        if(neg) hit.normal = vecNeg3(hit.normal);
        addCollisionEvent(buf, ent, cur, hit);
    }
}

// integrate a physical entity
void doPhysicsEntity(physicsEntity* ent) {
	// get entity bounds
}

void physics(scene* scn) {
	if(!scn) return;

	physicsScene* phs = &scn->physics;

	// reset collision events
	resetCollisionEvents(&phs->collisions);

	// first get an iterator on all entities in the physics phase
	spatialIter iter = spatialAll(&phs->index);
	physicsEntity* cur = NULL;

	// get all collisions
	while(spatialNext(&iter, (void**)&cur)) {
		collideEntity(&phs->index, &phs->collisions, cur);
	}

	// DEBUG: get me some collisions
	collisionEvent* ev;
	while((ev = pollCollisionEvent(&phs->collisions))) {
		// print collision event
		printf("Collision between %p and %p\n",
			ev->a, ev->b
		);
		printf("Point: "); vecPrint3(ev->hit.point);
		printf(", Normal: "); vecPrint3(ev->hit.normal);
		printf(", Penetration: %f\n\n", ev->hit.penetration);
	}

	// update all entities in the physics phase
	while(spatialNext(&iter, (void**)&cur)) {
		doPhysicsEntity(cur);
	}
}

// -- spatial index

// helper to compute collision data from physics entity
void physicsEntityCollisionData(physicsEntity* pent, meshSubmesh* sm) {
	// get mesh bounds
	aabb meshBounds = sm->bounds;

	// add collider skin
	float skin = pent->col->skin;
	meshBounds.lower = vecSub3(meshBounds.lower,
		(float3){ skin, skin, skin }
	);
	meshBounds.upper = vecAdd3(meshBounds.upper,
		(float3){ skin, skin, skin }
	);

	// distinguish collider types
	switch(pent->col->shape) {
		case COLLIDER_BOX: {
			// get center / extent representation
			float3 center = aabbCenter(meshBounds);
			float3 extent = aabbExtent(meshBounds);

			// transform origin
			mat4 transform = matMul4(translationToMat4(center), pent->transform);
			meshBounds.lower = vecSub3(meshBounds.lower, center);
			meshBounds.upper = vecSub3(meshBounds.upper, center);

			// the OBB centered on the entity
			pent->collision.box.bounds = meshBounds;
			pent->collision.box.transform = transform;
			pent->bounds = aabbToWorld(meshBounds, transform);
		} break;

		case COLLIDER_ELLIPSOID: {
			// get center / extent representation
			float3 center = aabbCenter(meshBounds);
			float3 extent = aabbExtent(meshBounds);

			// transform origin
			mat4 transform = matMul4(translationToMat4(center), pent->transform);

			// the ellipsoid centered on the entity
			pent->collision.ellipsoid.radii = extent;
			pent->collision.ellipsoid.transform = transform;
			pent->bounds = aabbToWorld(
				(aabb){ vecNeg3(extent), extent },
				transform
			);
		} break;

		case COLLIDER_MESH: {
			// simply, the mesh itself
			pent->collision.mesh.submesh = sm;
			pent->collision.mesh.transform = pent->transform;
			pent->bounds = aabbToWorld(meshBounds, pent->transform);
		} break;
		default: break;
	}
}

void* physicsFilter(
	scene* scn __attribute__((unused)),
	entity* ent,
	void* ctx __attribute((unused))
) {
	// get transform
    field* transformF = getField(ent, PHS_TRANSFORM_NAME);
	if(!transformF) return NULL;

	// get world position
    mat4 transform = worldPosition(ent, 1);

	// get rigid body, collider and mesh
    rigidBodyField* rbF = (rigidBodyField*)getField(ent, PHS_RIGID_BODY_NAME);
    colliderField* colF = (colliderField*)getField(ent, PHS_COLLIDER_NAME);
    meshField* meshF = (meshField*)getField(ent, REN_MESH_NAME);

	// check collider (rigid body can be NULL, kinematic)
    if(!colF) return NULL;

	// check mesh
    mesh* msh = meshF && meshF->ref ? meshF->ref->data : NULL;
    if(!msh) return NULL;
	
	// get submesh
    meshSubmesh* sm = getMeshSubmesh(msh, meshF->submesh);
    if(!sm) return NULL;

	// create entity
    physicsEntity* pent = xmalloc(sizeof(physicsEntity));
	pent->id = ent->id;
    pent->transform = transform;
	pent->rb = rbF ? &rbF->val : NULL;
	pent->col = &colF->val;

	// create collision and bounds
	physicsEntityCollisionData(pent, sm);

    return pent;
}

void physicsFree(void* ent, void* ctx __attribute__((unused)) ) {
    free(ent);
}

void physicsPrint(
	scene* scn __attribute__((unused)),
	void* ent,
	void* ctx __attribute__((unused))
) {
    physicsEntity* pent = ent;
    
    printf("Rigid Body: %p\n", (void*)pent->rb);
    printf("Collider: %p\n", (void*)pent->col);
}

aabb physicsBounds(
	scene* scn __attribute__((unused)),
	void* ent,
	void* ctx __attribute__((unused))
) {
    physicsEntity* pent = ent;
	
	return pent->bounds;
}

// physics spatial callabacks 
spatialCallbacks physicsSpatialCbacks = {
	.filter = physicsFilter,
	.free = physicsFree,
	.print = physicsPrint,
	.bounds = physicsBounds,
	.ctx = NULL 
};

void newPhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// create spatial index 
	phs->index = newSpatialIndex(&physicsSpatialCbacks);

	// reset collision buffer
	phs->collisions.buf = NULL;
	phs->collisions.top = 0;	
	phs->collisions.capacity = 0;	
}

void updatePhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// update spatial index 
	updateSpatialIndex(scn, &phs->index);
}

void resetPhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// reset spatial index 
	resetSpatialIndex(&phs->index);

	// reset collision buffer
	resetCollisionEvents(&phs->collisions);
}

void freePhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// free spatial index 
	freeSpatialIndex(&phs->index);

	// free collision buffer
	freeCollisionEvents(&phs->collisions);
}

void printPhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// print spatial index 
	printSpatialIndex(&phs->index);
}
