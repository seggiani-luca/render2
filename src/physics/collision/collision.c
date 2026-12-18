#include "collision.h"
#include "../physics.h"
#include "../../exception/exception.h"
#include <math.h>
#include <string.h>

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

// max vertices for EPA
#define EPA_MAX_VERTICES 128

// max faces for EPA
#define EPA_MAX_FACES    256

// struct for polytope point
typedef struct {
	// point on A support
	float3 a;
	
	// point on B support
	float3 b;
	
	// point on Minkowsky difference 
	float3 m;
} simplexPoint;

// struct for polytope normal
typedef struct {
    float3 normal;  // face normal
    float distance; // face distance
} polytopeNormal;

// struct for polytope
typedef struct {
    // vertices and their count
	union {
		simplexPoint vertices[EPA_MAX_VERTICES];
		struct {
			simplexPoint a, b, c, d;
		};
	};
    size_t vertexCount;

    // faces and their count (3 indices per face)
    size_t faces[EPA_MAX_FACES * 3];
    size_t faceCount;

    // normals and their count
    polytopeNormal normals[EPA_MAX_FACES];
    size_t normalCount;
} polytope;

// typedef of support function, used in GJK
typedef float3 (*supportFunction)(float3 axis, void* ctx);

// line case of simplex update
int updateSimplexLine(polytope* s, float3* axis) {
    float3 ab = vecSub3(s->b.m, s->a.m);
    float3 ao = vecNeg3(s->a.m);

    if(vecDot3(ab, ao) > 0) {
        *axis = vecCross3(vecCross3(ab, ao), ab);
    } else {
        s->vertexCount = 1;
        *axis = ao;
    }

    return 0;
}

// triangle case of simplex update
int updateSimplexTriangle(polytope* s, float3* axis) {
    float3 ab = vecSub3(s->b.m, s->a.m);
    float3 ac = vecSub3(s->c.m, s->a.m);
    float3 ao = vecNeg3(s->a.m);

    float3 abc = vecCross3(ab, ac);

    if(vecDot3(vecCross3(abc, ac), ao) > 0) {
        if(vecDot3(ac, ao) > 0) {
            s->b = s->c;
            s->vertexCount = 2;

            *axis = vecCross3(vecCross3(ac, ao), ac);
        } else {
            s->vertexCount = 2;
            return updateSimplexLine(s, axis);
        }
    } else {
        if(vecDot3(vecCross3(ab, abc), ao) > 0) {
            s->vertexCount = 2;
            return updateSimplexLine(s, axis);
        } else {
            if(vecDot3(abc, ao) > 0) {
                *axis = abc;
            } else {
                simplexPoint tmp = s->b;
                s->b = s->c;
                s->c = tmp;

                *axis = vecNeg3(abc);
            }
        }
    }

    return 0;
}

// tetrahedron case of simplex update
int updateSimplexTetrahedron(polytope* s, float3* axis) {
	float3 ab = vecSub3(s->b.m, s->a.m);
	float3 ac = vecSub3(s->c.m, s->a.m);
	float3 ad = vecSub3(s->d.m, s->a.m);
	float3 ao = vecNeg3(s->a.m);

	float3 abc = vecCross3(ab, ac);
	float3 acd = vecCross3(ac, ad);
	float3 adb = vecCross3(ad, ab);

	if(vecDot3(abc, ao) > 0) {
		s->vertexCount = 3;
		return updateSimplexTriangle(s, axis);
	}
	if(vecDot3(acd, ao) > 0) {
		s->b = s->c;
		s->c = s->d;
		s->vertexCount = 3;
		return updateSimplexTriangle(s, axis);
	}
	if(vecDot3(adb, ao) > 0) {
		s->c = s->b;
		s->b = s->d;
		s->vertexCount = 3;
		return updateSimplexTriangle(s, axis);
	}

	return 1;
}

// updates a simplex with a new support point, returning axis,
// returns 1 when the origin is contained
int updateSimplex(polytope* s, simplexPoint point, float3* axis) {
	// shift simplex 
	for(int i = s->vertexCount; i > 0; i--)
		s->vertices[i] = s->vertices[i - 1];

	// add point
    s->a = point;
    if(s->size < 4) s->size++;

	// call dimensional handler
    switch(s->size) {
        case 1:
			// simply invert the point
            *axis = vecNeg3(point.m);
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
	void* aCtx              , void* bCtx,
	simplex* s // simplex for EPA, has to be zero-initialized
) {
	// random first axis
	float3 axis = (float3){ 1.0f, 0.0f, 0.0f };

	// first Minkowski difference point
	float3 aPoint = aSupport(axis, aCtx);
	float3 bPoint = bSupport(vecNeg3(axis), bCtx);
	float3 mPoint = vecSub3(aPoint, bPoint);

	// first dot product check
	if(vecDot3(axis, mPoint) < 0) return 0;

	// add first point and get second axis
	updateSimplex(s, (simplexPoint){ aPoint, bPoint, mPoint }, &axis);

	// enter main loop
	for(;;) {
		// Minkowski difference point
		float3 aPoint = aSupport(axis, aCtx);
		float3 bPoint = bSupport(vecNeg3(axis), bCtx);
		float3 mPoint = vecSub3(aPoint, bPoint);
	
		// dot product check
		if(vecDot3(axis, mPoint) < 0) return 0;

		// update simplex
		if(updateSimplex(s, (simplexPoint){ aPoint, bPoint, mPoint }, &axis)) return 1;
	}
}

// implementation of the EPA collision point estimation algorithm
static int collideEPA(
	supportFunction aSupport, supportFunction bSupport,
	void* aCtx              , void* bCtx,
	simplex* s,         // simplex from GJK
	float3* point,      // collision point
	float3* normal,     // collision normal
	float* penetration  // collision penetration
) {
	// initialize polytope
	polytope p;
	polytopeFromSimplex(&p, &s); // TODO generate vertices only here

	// initialize polytope faces
	size_t initialFaces[12] = {
		0, 1, 2,
		0, 3, 1,
		0, 2, 3,
		1, 3, 2
	};
	memcpy(p.faces, initialFaces, sizeof(initialFaces));
	p.faceCount = 4;

	// initialize normals
	int minFace;
	getFaceNormals(&p, &minFace);

	// enter main loop
	float3 minNormal;
	float minDistance = INFINITY;
	while(minDistance == INFINITY) {
		// minimum face normal and distance 
		*normal = normals[minFace].normal;
		minDistance = normals[minFace].distance;

		// Minkowski difference point
		float3 aPoint = aSupport(*normal, aCtx);
		float3 bPoint = bSupport(vecNeg3(*normal), bCtx);
		float3 mPoint = vecSub3(aPoint, bPoint);

		float sDistance = vecDot3(minNormal, mPoint);
	
		// check if distance lower
		if(fabsf(sDistance - minDistance) > 0.01f) {
			// discard minimum distance
			minDistance = INFINITY;

			// track unique edges
			size_t uniqueEdges[IDK_THE_BUF_SIZE];
			size_t uniqueEdgeCount = 0;

			for (size_t i = 0; i < /* heh */; i++) {
				if (vecDot3(normals[i].normal, mPoint) > 0) {
					size_t f = i * 3;

					addIfUnique(uniqueEdges, &uniqueEdgeCount, &p, f,     f + 1);
					addIfUnique(uniqueEdges, &uniqueEdgeCount, &p, f + 1, f + 2);
					addIfUnique(uniqueEdges, &uniqueEdgeCount, &p, f + 2, f    );

					// remove triangle at index f
					p->faces[f    ] = p->faces[count - 3];
					p->faces[f + 1] = p->faces[count - 2];
					p->faces[f + 2] = p->faces[count - 1];
					p->count -= 3;

					i--;
				}
			}

			// create new faces
			size_t newFaces[IDK_THE_BUF_SIZE];
			size_t newFaceCount = 0;
			for(size_t i = 0; i < uniqueEdgeCount; i++) {
				newFaces[newFaceCount++] = uniqueEdges[i];
				newFaces[newFaceCount++] = uniqueEdges[i + 1];
				newFaces[newFaceCount++] = p->count; // ??? 
			}
			
			// add point to polytope
			expandPolytope(&p, mPoint);

			// recalculate normals
			int newMinFace;
			polytopeNormal newNormals[IDK_THE_BUF_SIZE];
			getFaceNormals(&p, newNormals, &newMinFace);

			float oldDistance = INFINITY;

			for (size_t i = 0; i < /* hehh*/; i++) {
				if (normals[i].w < oldMinDistance) {
					oldMinDistance = normals[i].w;
					minFace = i;
				}
			}
 
			if (newNormals[newMinFace].w < oldMinDistance) {
				minFace = newMinFace + normals.size();
			}
 
			// copy faces  and normals, separate struct with helpers?
			// faces  .insert(faces  .end(), newFaces  .begin(), newFaces  .end());
			// normals.insert(normals.end(), newNormals.begin(), newNormals.end());
		}
	}


	// and here i guess return?
}

// collision detection with GJK + EPA, returns collision hit
static int collideSupport(
	supportFunction aSupport, supportFunction bSupport,
	void* aCtx              , void* bCtx,
	collisionHit* hit
) {
	// the simplex to use
	simplex s = {0};

	// use GJK to find collision
	if(!collideGJK(aSupport, bSupport, aCtx, bCtx, &s)) return 0;

	// use EPA to get collision point estimate
	float3 point = {0};
	float3 normal = {0};
	float penetration = 0.0f;
	collideEPA(aSupport, bSupport, aCtx, bCtx, &s,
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

	return 1;
}

int collideEllipsoidEllipsoid(void* av, void* bv, collisionHit* result) {
	ellipsoid* a = av;
	ellipsoid* b = bv;

	return collideSupport(
		ellipsoidSupport, ellipsoidSupport,
		a         , b,
		result
	);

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

