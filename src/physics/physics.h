#ifndef PHYSICS_H
#define PHYSICS_H

#include "math/math.h"                       // float3, mat4, quat, transform
#include "physics/collision/collision.h"     // collider, GJK/EPA, collision events
#include "physics/integration/integration.h" // rigidBody & integration steps
#include "spatial/spatial.h"                 // aabb, spatialBvh, spatialIndex, dirt
#include <stdint.h>                          // uint32_t, uintptr_t

// forward declaration of scene 
typedef struct scene scene;

// -- constants

// physics transform name
#define PHS_TRANSFORM_NAME "Transform"

// physics mesh name
#define PHS_MESH_NAME "Mesh"

// physics rigid body name
#define PHS_RIGID_BODY_NAME "Rigid Body"

// physics collider name
#define PHS_COLLIDER_NAME "Collider"

// physics timestep, in seconds
#define PHYSICS_TIME_STEP 0.01 // 10 ms

// -- simulation

// simulates physics on a scene
void physics(scene* scn);

// physics buffer size
#define PHYSICS_SIZE_STEP 1024

// -- views 

// an entity, which can be physically simulated
struct physicsEntity {
    // entity id
    uint32_t id;

    // entity transform
    transform* transformField;

    // entity transformation
    mat4 transform;

    // rigidbody of entity
    rigidBody* rigidbody;

    // collider of entity
    collider* collider;
};

// a physics view of a scene
typedef struct {
    // physics spatial index
    spatialIndex index;

    // collision event buffer (contains new hit events)
    collisionEventBuffer collisionEvents;

    // collision map (contains old collisions)
    collisionMap* collisionMap;
} physicsScene;

// creates physics view of a scene
void physicsSceneNew(scene* scn);

// updates physics view of a scene
void physicsSceneUpdate(scene* scn);

// resets physics view of a scene
void physicsSceneReset(scene* scn);

// frees physics view of a scene
void physicsSceneFree(scene* scn);

// prints physics view of a scene
void physicsScenePrint(scene* scn);

#endif
