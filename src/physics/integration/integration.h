#ifndef PHYSICS_INTEGRATION_H
#define PHYSICS_INTEGRATION_H

#include "data/mesh/mesh.h"              // mesh, meshSubmesh, meshSurface
#include "math/math.h"                   // float3, mat4, quat, transform
#include "physics/collision/collision.h" // collider, GJK/EPA, collision events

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

	// scale of object
	float3 scale;
} rigidBodyKey;

// rigid body simulation class
typedef enum {
	BODY_ANGULAR   = 0,  // linear and angular impulse response
	BODY_LINEAR    = 1,  // only linear impulse response 
	BODY_KINEMATIC = 2,  // no collision impulse response
	BODY_CLASSES
} rigidBodyClass;

// definition of rigid body
struct rigidBody {
	// rigid body simulation class
	rigidBodyClass class;	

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

// treshold of transform deltas to notice
#define PHS_DRAG_THRESHOLD 0.5f
#define PHS_SPIN_THRESHOLD 0.1f

// applies gravity to entity
void gravityApply(physicsEntity* ent);

// integrates forces into velocities
void velocityIntegrationDo(physicsEntity* ent);

// integrates velocities into positions 
void positionIntegrationDo(physicsEntity* ent);

// precomputes integration data of a physical entity 
void entityIntegrationPrecompute(
    physicsEntity* pent,
    meshSubmesh* sm,
    colliderShape shape
);

#endif
