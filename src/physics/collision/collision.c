#include "collision.h"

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

// -- collision helpers

// OBB helper: finds the vertex at a certain index
float3 obbVertex(obb* box, int index) {
    float3 vertex = {
        index & 1 ? box->bounds.upper.x : box->bounds.lower.x,
        index & 2 ? box->bounds.upper.y : box->bounds.lower.y,
        index & 4 ? box->bounds.upper.z : box->bounds.lower.z
    };

    return mat4TransformPoint(box->transform, vertex);
}

// OBB helper: finds the axis at a certain index
float3 obbAxis(obb* box, int index) {
    switch(index) {
        case 0: return mat4ExRight(&box->transform);
        case 1: return mat4ExUp(&box->transform);
        case 2: return mat4ExForward(&box->transform);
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

// gets support point of ellipsoid following axis
float3 ellipsoidSupport(ellipsoid* ell, float3 axis) {
	// square radius matrix
	mat3 radii2 = matMul3(ell->radii, ell->radii);

	// compute transformed axes
	float3 dTrans = matVec3(matTran3(ell->transform), axis);
	float3 dRadii = matVec3(radii2, dTrans);

	// compute numerator and denominator
	float denom = sqrtf(vecDot3(dTrans, dRadii));
	float3 dNum = matVec3(ell->transform, dRadii);

	// return support
    return vecAdd3(ell->center, vecDiv3(dNum, denom));
}

// -- collision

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
	float3 aPoint = mat4ExPosition(&a->transform);
	float3 bPoint = mat4ExPosition(&b->transform);
	float3 distance = vecSub3(aPoint, bPoint);
	float3 normal = vecNormalized3(distance);

	// approximate contact point TODO (very rough!)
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
	


	// fill result
	result->point = point;
	result->normal = normal;
	result->penetration = penetration;

	return 1;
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

	float aMin, aMax, bMin, bMax;
	float3 axis;
	float penetration = INFINITY;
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

// -- scene

// find collisions of a physical entity, filling a buffer
void doEntityCollision(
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

        // choose correct collision handler
        int neg = ent->col->shape > cur->col->shape;
        collisionFunc func = !neg
			? collisionMatrix[ent->col->shape][cur->col->shape]
			: collisionMatrix[cur->col->shape][ent->col->shape];
        if(!func) continue;

		// call collision handler with correct argument order
        int collided = !neg
			? func(&ent->collision, &cur->collision, &hit)
			: func(&cur->collision, &ent->collision, &hit);

		// collided?
        if(!collided) continue;

        // append collision event
        if(neg) hit.normal = vecNeg3(hit.normal);
        addCollisionEvent(buf, ent, cur, hit);
    }
}


// helper to compute collision data from physics entity
void precomputeEntityCollision(physicsEntity* pent, meshSubmesh* sm) {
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
			
			// compute bounds
			pent->bounds = aabbToWorld(meshBounds, transform);
		} break;

		case COLLIDER_ELLIPSOID: {
			// get center / extent representation
			float3 center = aabbCenter(meshBounds);
			float3 extent = aabbExtent(meshBounds);

			// transform origin
			mat4 transform = matMul4(translationToMat4(center), pent->transform);

			// the ellipsoid centered on the entity, precompute radius
			pent->collision.ellipsoid.radii = (mat3){
				extent.x, 0.0f, 0.0f,
				0.0f, extent.y, 0.0f,
				0.0f, 0.0f, extent.z
			};

			// convert transform to only rotation / scale
			pent->collision.ellipsoid.transform = mat4ToMat3(transform);
			
			// extract center
			pent->collision.ellipsoid.center = mat4ExPosition(&transform);
			
			// compute bounds
			pent->bounds = aabbToWorld(
				(aabb){ vecNeg3(extent), extent },
				transform
			);
		} break;

		case COLLIDER_MESH: {
			// simply, the mesh itself
			pent->collision.mesh.submesh = sm;
			pent->collision.mesh.transform = pent->transform;
			
			// compute bounds
			pent->bounds = aabbToWorld(meshBounds, pent->transform);
		} break;
		default: break;
	}
}

