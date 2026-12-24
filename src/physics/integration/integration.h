#ifndef PHYSICS_INTEGRATION_H
#define PHYSICS_INTEGRATION_H

#include "../collision/collision.h"

// forward declaration for physics events
typedef struct physicsEntity physicsEntity;

// -- rigid body 

// key for rigid body, associates a rigid body to an entity 
typedef struct {
    // submesh the rigid body is based on
    meshSubmesh* submesh;

    // mass of rigid body
    float mass;

	// shape of rigid body inertia tensor
	colliderShape shape;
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

	// cached center offset of local bounds
    float3 centerOffset;

    // key for this rigid body 
    rigidBodyKey key;   
};
typedef struct rigidBody rigidBody;

// -- integration helpers

// computes inertia tensor of rigid body
mat3 computeInertiaTensor(
	meshSubmesh* sm,
	float mass,
	colliderShape shape,
	float3* centerOffset
);

// transforms inertia tensor to world space
mat3 inertiaTensorToWorld(mat3 inertiaTensor, quat orientation);

// computes center of mass of rigid body
float3 rigidBodyOrigin(rigidBody* rb);

// integrates acceleration into velocity
void accelerationIntegral(
	float3 acceleration,
	float3* velocity,
	float deltaTime
);

// integrates velocity into position 
void velocityIntegral(
	float3 velocity,
	float3* position,
	float deltaTime
);

// integrates angular acceleration into angular velocity
void angularAccelerationIntegral(
	float3 angularAcceleration,
	float3* angularVelocity,
	float deltaTime
);

// integrates angular velocity into orientation
void angularVelocityIntegral(
	float3 angularVelocity,
	quat* orientation,
	float deltaTime
);

// -- scene

// physics delta
#define PHYSICS_DELTA (1.0f / 60.0f)

// value of gravity
#define GRAVITY 9.81f

// applies gravity to entity
void applyGravity(physicsEntity* ent);

// integrates forces into velocities
void doVelocityIntegration(physicsEntity* ent);

// restitution coefficient for velocity solving
#define PHYSICS_RESTITUTION 0.1f

// friction coefficient for velocity solving
#define PHYSICS_FRICTION 0.2f

// collision slop and correction for position solving
#define POSITION_SLOP 0.005f
#define POSITION_CORRECTION 0.8f

// max collision solver iterations
#define SOLVER_MAX_ITERS 4

// resolves collisions on bodies from map
void doResolveCollisions(collisionMap* map);

// integrates velocities into positions 
void doPositionIntegration(physicsEntity* ent);

// precomputes integration data of a physical entity 
void precomputeEntityIntegration(
	physicsEntity* pent,
	meshSubmesh* sm,
	colliderShape shape
);

#endif
