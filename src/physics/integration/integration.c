#include "data/mesh/mesh.h"                  // meshSubmesh
#include "math/math.h"                       // float3, mat3, quat, ...
#include "physics/collision/collision.h"     // colliderShape, COLLIDER_BOX
#include "physics/integration/integration.h" // rigidBody & integration steps
#include "physics/physics.h"                 // physicsEntity, physicsScene, physics
#include "spatial/spatial.h"                 // aabb, aabbCenter, aabbExtent

// -- integration helpers

// computes inertia tensor of rigid body
mat3 computeInertiaTensor(
    meshSubmesh* sm,
    float mass,
    colliderShape shape,
    float3* centerOffset,
	float3 scale
) {
    // get mesh bounds
    aabb bounds = sm->bounds;
        
    // get center / extent representation
    *centerOffset = aabbCenter(bounds);
    float3 extent = vecHad3(aabbExtent(bounds), scale);

    mat3 res = {0};

    // distinguish collider types
    switch(shape) {
        case COLLIDER_MESH: // approximate as box
        case COLLIDER_BOX:
            res.a = extent.y * extent.y + extent.z * extent.z;
            res.e = extent.x * extent.x + extent.z * extent.z;
            res.i = extent.x * extent.x + extent.y * extent.y;
            res = matMulSca3(res, mass / 3.0f);
            break;

        case COLLIDER_ELLIPSOID:
            res.a = extent.y * extent.y + extent.z * extent.z;
            res.e = extent.x * extent.x + extent.z * extent.z;
            res.i = extent.x * extent.x + extent.y * extent.y;
            res = matMulSca3(res, mass / 5.0f);
            break;

        default:
            break;
    }

    return res;
}

mat3 inertiaTensorToWorld(mat3 inertiaTensor, quat orientation) {
    mat3 rotation = quatToMat3(orientation);
    return matMul3(
        matMul3(rotation, inertiaTensor),
        matTran3(rotation)
    );
}

float3 rigidBodyOrigin(rigidBody* rb) {
    return vecSub3(
        rb->position,
        quatRotate(
			rb->orientation, 
			vecHad3(
				rb->centerOffset,
				rb->key.scale
			)
		)
    );
}

void accelerationIntegral(
    float3 acceleration,
    float3* velocity,
    float deltaTime
) {
    *velocity = vecAdd3(
        *velocity,
        vecMul3(acceleration, deltaTime)
    );
}

void velocityIntegral(
    float3 velocity,
    float3* position,
    float deltaTime
) {
    *position = vecAdd3(
        *position,
        vecMul3(velocity, deltaTime)
    );
}

void angularAccelerationIntegral(
    float3 angularAcceleration,
    float3* angularVelocity,
    float deltaTime
) {
    *angularVelocity = vecAdd3(
        *angularVelocity,
        vecMul3(angularAcceleration, deltaTime)
    );
}

void angularVelocityIntegral(
    float3 angularVelocity,
    quat* orientation,
    float deltaTime
) {
    // compute orientation derivative in quaternion space 
    quat omega = {
        .w = 0,
        .x = angularVelocity.x,
        .y = angularVelocity.y,
        .z = angularVelocity.z
    };
    quat dq = quatMul(omega, *orientation);

    // integrate orientation quaternion
    *orientation = quatNormalized(quatAdd(
        *orientation,
        quatMulSca(dq, 0.5f * deltaTime)
    ));
}


// -- scene

void gravityApply(physicsEntity* ent) {
    // only for dynamics
    if(!ent->rigidbody) return;

    // Newton says gravity pulls down
    ent->rigidbody->accumulatedForce.y -=
        ent->rigidbody->mass * GRAVITY;
}

void velocityIntegrationDo(physicsEntity* ent) {
    // only for dynamics
    if(!ent->rigidbody) return;

    // compute acceleration
    float3 acceleration = vecDiv3(
        ent->rigidbody->accumulatedForce,
        ent->rigidbody->mass
    );
    
    // consume forces
    ent->rigidbody->accumulatedForce = (float3){0};

    // integrate acceleration
    accelerationIntegral(
        acceleration,
        &ent->rigidbody->velocity,
        PHYSICS_DELTA
    );

    // transform inertia tensor in world space
    mat3 inverseInertiaWorld = inertiaTensorToWorld(
        ent->rigidbody->inverseInertiaTensor,
        ent->rigidbody->orientation
    );
    
    // compute angular acceleration
    float3 angularAcceleration = matVec3(
        inverseInertiaWorld,
        ent->rigidbody->accumulatedTorque
    );
    
    // consume torques 
    ent->rigidbody->accumulatedTorque = (float3){0};

    // integrate angular acceleration
    angularAccelerationIntegral(
        angularAcceleration,
        &ent->rigidbody->angularVelocity,
        PHYSICS_DELTA
    );
}

void positionIntegrationDo(physicsEntity* ent) {
    // only for dynamics
    if(!ent->rigidbody) return;

    // integrate velocity
    velocityIntegral(
        ent->rigidbody->velocity,
        &ent->rigidbody->position,
        PHYSICS_DELTA
    );

    // integrate angular velocity
    angularVelocityIntegral(
        ent->rigidbody->angularVelocity,
        &ent->rigidbody->orientation,
        PHYSICS_DELTA
    );
}

// -- scene

// helper for rigid body key comparison
static int rigidBodyKeyEqual(rigidBodyKey a, rigidBodyKey b) {
    return a.submesh == b.submesh &&
           a.mass == b.mass &&
           a.shape == b.shape &&
		   vecCompare3(&a.scale, &b.scale);
}

void entityIntegrationPrecompute(
    physicsEntity* pent,
    meshSubmesh* sm,
    colliderShape shape
) {
    // statics have little information 
    if(!pent->rigidbody) return; 

	// allow for editor dragging up to a delta, force if uninitialized
	int uninitialized = pent->rigidbody->orientation.w == 0;
	float positionDelta = vecNorm3(vecSub3(
		pent->transformField->position,
		rigidBodyOrigin(pent->rigidbody)
	));
	float rotationDelta = 1.0f - fabsf(vecDot4(
		*(float4*)&pent->transformField->rotation,
		*(float4*)&pent->rigidbody->orientation
	));

	if(uninitialized
	|| positionDelta > PHS_DRAG_THRESHOLD
	|| rotationDelta > PHS_SPIN_THRESHOLD
	) {
		// synchronize position and orientation
		pent->rigidbody->position = vecAdd3(
			pent->transformField->position,
			quatRotate(
				pent->transformField->rotation,
				vecHad3(
					pent->rigidbody->centerOffset,
					pent->transformField->scale
				)
			)
		);

		pent->rigidbody->orientation = pent->transformField->rotation;
	}

    // consult cache, on miss recompute
    rigidBodyKey newKey = (rigidBodyKey){
        .submesh = sm,
        .mass = pent->rigidbody->mass,
        .shape = shape
    };
    if(rigidBodyKeyEqual(pent->rigidbody->key, newKey)) return;
    pent->rigidbody->key = newKey;

    // setup inertia tensor
    mat3 inertiaTensor = computeInertiaTensor(
        sm,
        pent->rigidbody->mass,
        shape,
        &pent->rigidbody->centerOffset,
		pent->transformField->scale
    );

    pent->rigidbody->inertiaTensor = inertiaTensor;
    pent->rigidbody->inverseInertiaTensor = matInv3(inertiaTensor);
}

