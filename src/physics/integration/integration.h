#ifndef PHYSICS_INTEGRATION_H
#define PHYSICS_INTEGRATION_H

#include "../collision/collision.h"

// forward declaration for physics events
typedef struct physicsEntity physicsEntity;

// -- objects

// key for rigid body, associates a rigid body to an entity 
typedef struct {
	// submesh the rigid body is based on
    meshSubmesh* submesh;

	// mass of rigid body
	float mass;
} rigidBodyKey;

// definition of rigid body
struct rigidBody {
    // object properties
    float mass;                     // body mass
    mat3 inertiaTensor;             // inertia tensor (local)
    mat3 inverseInertiaTensor;      // inverse inertia tensor

    // linear parameters
    float3 position;                // center of mass position (m)
    float3 velocity;                // linear velocity (m/s)
    float3 accumulatedForce;        // sum of forces to be applied 

    // angular parameters
    quat orientation;               // orientation
    float3 angularVelocity;         // angular velocity (rad/s)
    float3 accumulatedTorque;       // sum of torques to be applied 

	// key for this rigid body 
	rigidBodyKey key;
};
typedef struct rigidBody rigidBody;

// -- scene

// integrates forces into velocities
void doVelocityIntegration(physicsEntity* ent);

// resolves collisions on bodies
void doResolveCollisions(collisionEventBuffer* buf);

// integrates velocities into positions 
void doPositionIntegration(physicsEntity* ent);

// precomputes integration data of a physical entity 
void precomputeEntityIntegration(physicsEntity* pent, meshSubmesh* sm);

#endif
