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
#define EPA_MAX_FACES 256

// EPA tolerance
#define EPA_TOLERANCE 0.001f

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
    if(s->vertexCount < 4) s->vertexCount++;

	// call dimensional handler
    switch(s->vertexCount) {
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
	polytope* s // simplex for EPA, has to be zero-initialized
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
	for(size_t i = 0; i < GJK_MAX_ITERS; i++) {
		// Minkowski difference point
		float3 aPoint = aSupport(axis, aCtx);
		float3 bPoint = bSupport(vecNeg3(axis), bCtx);
		float3 mPoint = vecSub3(aPoint, bPoint);
	
		// dot product check
		if(vecDot3(axis, mPoint) < 0) return 0;

		// update simplex
		if(updateSimplex(s, (simplexPoint){ aPoint, bPoint, mPoint }, &axis)) return 1;
	}

	return 0;
}

// EPA helper to get face normals and return closest face
static void getFaceNormals(
	polytope* p,
	polytopeNormal* normals, size_t* normalCount,
	size_t* faces, size_t faceCount,
	size_t* minFace
) {
	size_t minTriangle = 0;
	float minDistance = INFINITY;

	// go through faces
	for(size_t i = 0; i < faceCount; i++) {
		size_t f = i * 3;

		float3 a = p->vertices[faces[f    ]].m;
		float3 b = p->vertices[faces[f + 1]].m;
		float3 c = p->vertices[faces[f + 2]].m;

		// compute normal
		float3 normal = vecNormalized3(vecCross3(
			vecSub3(b, a),
			vecSub3(c, a)
		));
		float distance = vecDot3(normal, a);

		if(distance < 0) {
			normal = vecNeg3(normal);
			distance *= -1;
		}

		// emplace normal
		normals[(*normalCount)++] = (polytopeNormal){
		    .normal = normal,
		    .distance = distance
		};

		// keep track of closest
		if(distance < minDistance) {
			minTriangle = i;
			minDistance = distance;
		}
	}

	*minFace = minTriangle;
}

// EPA helper to add unique edge
static void addIfUnique(
	size_t* uniqueEdges,
	size_t* uniqueEdgeCount,
	polytope* p,
	size_t edge1,
	size_t edge2
) {
	// get edges
    size_t a = p->faces[edge1];
    size_t b = p->faces[edge2];

    for(size_t i = 0; i < *uniqueEdgeCount; i += 2) {
        if(uniqueEdges[i] == b && uniqueEdges[i + 1] == a) {
            // reverse edge already exists: remove it
            for(size_t j = i; j + 2 < *uniqueEdgeCount; j += 2) {
                uniqueEdges[j] = uniqueEdges[j + 2];
                uniqueEdges[j + 1] = uniqueEdges[j + 3];
            }

            *uniqueEdgeCount -= 2;
            return;
        }
    }

    // no reverse edge: append this edge
    uniqueEdges[*uniqueEdgeCount] = a;
    uniqueEdges[*uniqueEdgeCount + 1] = b;
    *uniqueEdgeCount += 2;
}

// implementation of the EPA collision point estimation algorithm
static void collideEPA(
	supportFunction aSupport, supportFunction bSupport,
	void* aCtx              , void* bCtx,
	polytope* p,        // simplex from GJK
	float3* point,      // collision point
	float3* normal,     // collision normal
	float* penetration  // collision penetration
) {
	// initialize polytope faces
	size_t initialFaces[12] = {
		0, 1, 2,
		0, 3, 1,
		0, 2, 3,
		1, 3, 2
	};
	memcpy(p->faces, initialFaces, sizeof(initialFaces));
	p->faceCount = 4;

	// initialize normals
	size_t minFace;
	getFaceNormals(p,
		p->normals, &p->normalCount,
		p->faces, p->faceCount,
		&minFace);

	// enter main loop
	float3 minNormal;
	float minDistance = INFINITY;
	for(size_t i = 0; (minDistance == INFINITY) && (i < EPA_MAX_ITERS); i++) {
		// minimum face normal and distance 
		minNormal = p->normals[minFace].normal;
		minDistance = p->normals[minFace].distance;

		// Minkowski difference point
		float3 aPoint = aSupport(minNormal, aCtx);
		float3 bPoint = bSupport(vecNeg3(minNormal), bCtx);
		float3 mPoint = vecSub3(aPoint, bPoint);

		// check if distance lower
		float sDistance = vecDot3(minNormal, mPoint);
		if(fabsf(sDistance - minDistance) > EPA_TOLERANCE) {
			// discard minimum distance
			minDistance = INFINITY;

			// track unique edges
			size_t uniqueEdges[EPA_MAX_FACES * 4];
			size_t uniqueEdgeCount = 0;

			for (size_t i = 0; i < p->normalCount; i++) {
				if (vecDot3(p->normals[i].normal, mPoint) > 0) {
					size_t f = i * 3;

					addIfUnique(uniqueEdges, &uniqueEdgeCount, p, f,     f + 1);
					addIfUnique(uniqueEdges, &uniqueEdgeCount, p, f + 1, f + 2);
					addIfUnique(uniqueEdges, &uniqueEdgeCount, p, f + 2, f    );

					// remove triangle at index f
					size_t last = (p->faceCount - 1) * 3;
					
					p->faces[f]     = p->faces[last];
					p->faces[f + 1] = p->faces[last + 1];
					p->faces[f + 2] = p->faces[last + 2];
					
					p->faceCount--;

					// remove normal too
					p->normals[i] = p->normals[p->normalCount - 1];
					p->normalCount--;
					i--;
				}
			}

			// create new faces
			size_t newFaces[EPA_MAX_FACES * 3];
			size_t newFaceCount = 0;
			for(size_t i = 0; i < uniqueEdgeCount; i += 2) {
				size_t nf = newFaceCount * 3;
				
				newFaces[nf]     = uniqueEdges[i];
				newFaces[nf + 1] = uniqueEdges[i + 1];
				newFaces[nf + 2] = p->vertexCount;
				
				newFaceCount++;
			}
			
			// add point to polytope
			p->vertices[p->vertexCount++] = (simplexPoint){
				aPoint, bPoint, mPoint
			};

			// recalculate normals
			size_t newMinFace;
			polytopeNormal newNormals[EPA_MAX_FACES];
			size_t newNormalCount = 0;
			getFaceNormals(p,
				newNormals, &newNormalCount,
				newFaces, newFaceCount,
				&newMinFace);

			float oldMinDistance = INFINITY;
			for(size_t i = 0; i < p->normalCount; i++) {
				if(p->normals[i].distance < oldMinDistance) {
					oldMinDistance = p->normals[i].distance;
					minFace = i;
				}
			}
 
			if(newNormals[newMinFace].distance < oldMinDistance) {
				minFace = newMinFace + p->normalCount;
			}

			// add faces
			for(size_t i = 0; i < newFaceCount; i++) {
				size_t pf = p->faceCount * 3;
				size_t nf = i * 3;
				
				p->faces[pf    ] = newFaces[nf];
				p->faces[pf + 1] = newFaces[nf + 1];
				p->faces[pf + 2] = newFaces[nf + 2];

				p->faceCount++;
			}

			// add normals
			for(size_t i = 0; i < newNormalCount; i++) {
				p->normals[p->normalCount++] = newNormals[i];
			}
		}
	}

	// sanitize 
	if(minDistance == INFINITY) minDistance = EPA_TOLERANCE;

	// get point in Minkowski space
	float3 mPoint = vecMul3(minNormal, minDistance);
	size_t f = minFace * 3;

	simplexPoint* v0 = &p->vertices[p->faces[f]];
	simplexPoint* v1 = &p->vertices[p->faces[f + 1]];
	simplexPoint* v2 = &p->vertices[p->faces[f + 2]];

	mat3 pointMat = (mat3){
		v0->m.x, v0->m.y, v0->m.z,
		v1->m.x, v1->m.y, v1->m.z,
		v2->m.x, v2->m.y, v2->m.z,
	};
	mat3 invPointMat = matInv3(pointMat);

	// get barycentric coordinates
	float3 bar = matVec3(invPointMat, mPoint);

	// now we can compute point in A and B 
	float3 aPoint = vecAdd3(vecAdd3(
			vecMul3(v0->a, bar.x),
			vecMul3(v1->a, bar.y)
		),
		vecMul3(v2->a, bar.z)
	);

	float3 bPoint = vecAdd3(vecAdd3(
			vecMul3(v0->b, bar.x),
			vecMul3(v1->b, bar.y)
		),
		vecMul3(v2->b, bar.z)
	);

	// interpolate
	*point = vecDiv3(vecAdd3(aPoint, bPoint), 2.0f);

	// return collision data
	*normal = minNormal;
	*penetration = minDistance + EPA_TOLERANCE;
}

// collision detection with GJK + EPA, returns collision hit
static int collideSupport(
	supportFunction aSupport, supportFunction bSupport,
	void* aCtx              , void* bCtx,
	collisionHit* hit
) {
	// the simplex (polytope for EPA) to use
	polytope p = {0};

	// use GJK to find collision
	if(!collideGJK(aSupport, bSupport, aCtx, bCtx, &p)) return 0;

	// use EPA to get collision point estimate
	float3 point = {0};
	float3 normal = {0};
	float penetration = 0.0f;
	collideEPA(aSupport, bSupport, aCtx, bCtx, &p,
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

	// TODO mesh bvh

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
	
	// TODO mesh bvh

	return 1;
}

int collideMeshMesh(void* av, void* bv, collisionHit* result) {
	meshCollider* a = av;
	meshCollider* b = bv;

	// TODO mesh bvh
	
	return 1;
}

// -- raycast

int raycastBox(ray* r, obb* box, rayHit* hit) {
	// TODO all of me
}

int raycastEllipsoid(ray* r, ellipsoid* ellipsoid, rayHit* hit) {
	// TODO all of me
}

int raycastMesh(ray* r, meshCollider* mesh, rayHit* hit) {
	// TODO all of me
}

// -- scene

void doEntityCollision(
    spatialIndex* index,
    collisionEventBuffer* buf,
    physicsEntity* ent
) {
    // query overlapping bounds
    spatialIter iter = spatialQuery(index, bvhQueryAABB, &ent->collider->global);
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
			? func(&ent->collider->local, &cur->collider->local, &hit)
			: func(&cur->collider->local, &ent->collider->local, &hit);

		// collided?
        if(!collided) continue;

        // append collision event
        if(neg) hit.normal = vecNeg3(hit.normal);
        addCollisionEvent(buf, ent, cur, hit);
    }
}

// helper for collider key comparison
static int colliderKeyEqual(colliderKey a, colliderKey b) {
    return a.submesh == b.submesh &&
           a.shape == b.shape &&
           a.skin == b.skin;
}

// helper for entity collision precomputation that updates transform
void updateEntityCollisionTransform(physicsEntity* pent) {
    collider* col = pent->collider;

    // apply center offset to entity transform
    mat4 transform = matMul4(
        translationToMat4(col->centerOffset),
        pent->transform
    );

    switch(col->shape) {
        case COLLIDER_BOX:
            col->local.box.transform = mat4ToMat3(transform);
            col->local.box.center = mat4ExPosition(&transform);
            break;

        case COLLIDER_ELLIPSOID:
            col->local.ellipsoid.transform = mat4ToMat3(transform);
            col->local.ellipsoid.center = mat4ExPosition(&transform);
            break;

        case COLLIDER_MESH:
            col->local.mesh.transform = pent->transform;
            break;

        default:
            break;
    }

    // compute global bounds
	col->global = aabbToWorld(col->localBounds, transform);
}

void precomputeEntityCollision(physicsEntity* pent, meshSubmesh* sm) {
	// consult cache, on miss recompute
	colliderKey newKey = (colliderKey){
		.submesh = sm,
		.skin = pent->collider->skin,
		.shape = pent->collider->shape
	};
	if(!colliderKeyEqual(pent->collider->key, newKey)) {
		pent->collider->key = newKey;

		// get mesh bounds
		aabb bounds = sm->bounds;

		// add collider skin
		float3 skin = {
			pent->collider->skin,
			pent->collider->skin,
			pent->collider->skin
		};
		bounds.lower = vecSub3(bounds.lower, skin);
		bounds.upper = vecAdd3(bounds.upper, skin);

		// get center / extent representation
		pent->collider->centerOffset = aabbCenter(bounds);
		float3 extent = aabbExtent(bounds);

		// distinguish collider types
		switch(pent->collider->shape) {
			case COLLIDER_BOX:
				pent->collider->local.box.extent = extent;
				break;

			case COLLIDER_ELLIPSOID:
				pent->collider->local.ellipsoid.radii = extent;
				break;

			case COLLIDER_MESH:
				pent->collider->local.mesh.submesh = sm;
				break;

			default:
				break;
		}

		// cache local bounds relative to collider center
		pent->collider->localBounds = (aabb) {
			vecSub3(bounds.lower, pent->collider->centerOffset),
			vecSub3(bounds.upper, pent->collider->centerOffset)
		};
	}

    // always update world transform
    updateEntityCollisionTransform(pent);
	
}
