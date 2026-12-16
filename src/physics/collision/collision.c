#include "collision.h"
#include "../physics.h"
#include "../../exception/exception.h"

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

// -- primitives

// sign helper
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

// -- collision helpers

// typedef for simplex, used in GJK
typedef struct {
	// anonymous union for points
	union {
		float3 points[4]; // a, b, c, d
		struct {
			float3 a; float3 b; float3 c; float3 d;
		};
	};

	// size of simplex
	int size;
} simplex;

// typedef of support function, used in GJK
typedef float3 (*supportFunction)(float3 axis, void* ctx);

// line case of simplex update
int updateSimplexLine(simplex* s, float3* axis) {
    float3 ab = vecSub3(s->b, s->a);
    float3 ao = vecNeg3(s->a);

    if(vecDot3(ab, ao) > 0) {
        *axis = vecCross3(vecCross3(ab, ao), ab);
    } else {
        s->size = 1;
        *axis = ao;
    }

    return 0;
}

// triangle case of simplex update
int updateSimplexTriangle(simplex* s, float3* axis) {
    float3 ab = vecSub3(s->b, s->a);
    float3 ac = vecSub3(s->c, s->a);
    float3 ao = vecNeg3(s->a);

    float3 abc = vecCross3(ab, ac);

    if(vecDot3(vecCross3(abc, ac), ao) > 0) {
        if(vecDot3(ac, ao) > 0) {
            s->b = s->c;
            s->size = 2;

            *axis = vecCross3(vecCross3(ac, ao), ac);
        } else {
            s->size = 2;
            return updateSimplexLine(s, axis);
        }
    } else {
        if(vecDot3(vecCross3(ab, abc), ao) > 0) {
            s->size = 2;
            return updateSimplexLine(s, axis);
        } else {
            if(vecDot3(abc, ao) > 0) {
                *axis = abc;
            } else {
                float3 tmp = s->b;
                s->b = s->c;
                s->c = tmp;

                *axis = vecNeg3(abc);
            }
        }
    }

    return 0;
}

// tetrahedron case of simplex update
int updateSimplexTetrahedron(simplex* s, float3* axis) {
	float3 ab = vecSub3(s->b, s->a);
	float3 ac = vecSub3(s->c, s->a);
	float3 ad = vecSub3(s->d, s->a);
	float3 ao = vecNeg3(s->a);

	float3 abc = vecCross3(ab, ac);
	float3 acd = vecCross3(ac, ad);
	float3 adb = vecCross3(ad, ab);

	if(vecDot3(abc, ao) > 0) {
		s->size = 3;
		return updateSimplexTriangle(s, axis);
	}
	if(vecDot3(acd, ao) > 0) {
		s->b = s->c;
		s->c = s->d;
		s->size = 3;
		return updateSimplexTriangle(s, axis);
	}
	if(vecDot3(adb, ao) > 0) {
		s->c = s->b;
		s->b = s->d;
		s->size = 3;
		return updateSimplexTriangle(s, axis);
	}

	return 1;
}

// updates a simplex with a new support point, returning axis,
// returns 1 when the origin is contained
int updateSimplex(simplex* s, float3 point, float3* axis) {
	// shift simplex 
	for(int i = s->size; i > 0; i--)
		s->points[i] = s->points[i - 1];

	// add point
    s->a = point;
    if(s->size < 4) s->size++;

	// call dimensional handler
    switch(s->size) {
        case 1:
			// simply invert the point
            *axis = vecNeg3(point);
            return 0;
        case 2: return updateSimplexLine(s, axis);
        case 3: return updateSimplexTriangle(s, axis);
        case 4: return updateSimplexTetrahedron(s, axis);
    }

    return -1;
}

// implementation of the GJK collision detection algorithm
static int collideGJK(
	supportFunction aSupport, supportFunction bSupport,
	void* aCtx              , void* bCtx
) {
	// simplex that will be used
	simplex s = {0};

	// random first axis
	float3 axis = (float3){ 1.0f, 0.0f, 0.0f };

	// first Minkowski difference point
	float3 aPoint = aSupport(axis, aCtx);
	float3 bPoint = bSupport(vecNeg3(axis), bCtx);
	float3 mPoint = vecSub3(aPoint, bPoint);

	// first dot product check
	if(vecDot3(axis, mPoint) < 0) return 0;

	// add first point and get second axis
	updateSimplex(&s, mPoint, &axis);

	// enter main loop
	for(;;) {
		// Minkowski difference point
		float3 aPoint = aSupport(axis, aCtx);
		float3 bPoint = bSupport(vecNeg3(axis), bCtx);
		float3 mPoint = vecSub3(aPoint, bPoint);
	
		// dot product check
		if(vecDot3(axis, mPoint) < 0) return 0;

		// update simplex
		if(updateSimplex(&s, mPoint, &axis)) return 1;
	}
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
	
	return collideGJK(
		obbSupport, obbSupport,
		a         , b
	);
}

int collideBoxEllipsoid(void* av, void* bv, collisionHit* result) {
	obb* a = av;
	ellipsoid* b = bv;

	return 1;
}

int collideBoxMesh(void* av, void* bv, collisionHit* result) {
	obb* a = av;
	meshCollider* b = bv;

	return 1;
}

int collideEllipsoidEllipsoid(void* av, void* bv, collisionHit* result) {
	ellipsoid* a = av;
	ellipsoid* b = bv;

	return 1;
}

int collideEllipsoidMesh(void* av, void* bv, collisionHit* result) {
	ellipsoid* a = av;
	meshCollider* b = bv;

	return 1;
}

int collideMeshMesh(void* av, void* bv, collisionHit* result) {
	meshCollider* a = av;
	meshCollider* b = bv;

	return 1;
}

// -- raycast

int raycastBox(ray* r, obb* box, rayHit* hit) {

}

int raycastEllipsoid(ray* r, ellipsoid* ellipsoid, rayHit* hit) {

}

int raycastMesh(ray* r, meshCollider* mesh, rayHit* hit) {

}

// -- scene

void doEntityCollision(
    spatialIndex* index,
    collisionEventBuffer* buf,
    physicsEntity* ent
) {
    // query overlapping bounds
    spatialIter iter = spatialQuery(index, bvhQueryAABB, &ent->collision.global);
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
			? func(&ent->collision, &cur->collision, &hit)
			: func(&cur->collision, &ent->collision, &hit);

		// collided?
        if(!collided) continue;

        // append collision event
        if(neg) hit.normal = vecNeg3(hit.normal);
        addCollisionEvent(buf, ent, cur, hit);
    }
}


void precomputeEntityCollision(physicsEntity* pent, meshSubmesh* sm) {
	// get mesh bounds
	aabb meshBounds = sm->bounds;

	// add collider skin
	float skin = pent->collider->skin;
	meshBounds.lower = vecSub3(meshBounds.lower,
		(float3){ skin, skin, skin }
	);
	meshBounds.upper = vecAdd3(meshBounds.upper,
		(float3){ skin, skin, skin }
	);

	// distinguish collider types
	switch(pent->collider->shape) {
		case COLLIDER_BOX: {
			// get center / extent representation
			float3 center = aabbCenter(meshBounds);
			float3 extent = aabbExtent(meshBounds);

			// transform origin
			mat4 transform = matMul4(translationToMat4(center), pent->transform);
			meshBounds.lower = vecSub3(meshBounds.lower, center);
			meshBounds.upper = vecSub3(meshBounds.upper, center);

			// the OBB centered on the entity
			pent->collision.local.box.extent = extent; 

			// convert transform to only rotation / scale
			pent->collision.local.box.transform = mat4ToMat3(transform);
			
			// extract center
			pent->collision.local.box.center = mat4ExPosition(&transform);
			
			// compute bounds
			pent->collision.global = aabbToWorld(meshBounds, transform);
		} break;

		case COLLIDER_ELLIPSOID: {
			// get center / extent representation
			float3 center = aabbCenter(meshBounds);
			float3 extent = aabbExtent(meshBounds);

			// transform origin
			mat4 transform = matMul4(translationToMat4(center), pent->transform);

			// the ellipsoid centered on the entity, precompute radius
			pent->collision.local.ellipsoid.radii = extent; 

			// convert transform to only rotation / scale
			pent->collision.local.ellipsoid.transform = mat4ToMat3(transform);
			
			// extract center
			pent->collision.local.ellipsoid.center = mat4ExPosition(&transform);
			
			// compute bounds
			pent->collision.global = aabbToWorld(
				(aabb){ vecNeg3(extent), extent },
				transform
			);
		} break;

		case COLLIDER_MESH: {
			// simply, the mesh itself
			pent->collision.local.mesh.submesh = sm;
			pent->collision.local.mesh.transform = pent->transform;
			
			// compute bounds
			pent->collision.global = aabbToWorld(meshBounds, pent->transform);
		} break;
		default: break;
	}
}

