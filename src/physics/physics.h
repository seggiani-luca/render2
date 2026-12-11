#ifndef PHYSICS_H
#define PHYSICS_H

#include "../math/math.h"
#include "../spatial/spatial.h"

// forward declaration of scene 
typedef struct scene scene;

// -- constants

// physics transform name
#define PHS_TRANSFORM_NAME "Transform"

// -- simulation

// simulates physics on a scene
void physics(scene* scn);

// -- objects

// definition of rigidbody
// TODO implement

// definition of collider
// TODO implement

// -- views 

// an entity, which can be physically simulated
struct physicsEntity {
	// entity transformation
	mat4 transform;

	// rigidbody of entity
	// TODO

	// collider of entity
	// TODO
};
typedef struct physicsEntity physicsEntity;

// a physics view of a scene
typedef struct {
	// physics spatial index
	spatialIndex index;
} physicsScene;

// creates physics view of a scene
void newPhysicsScene(scene* scn);

// updates physics view of a scene
void updatePhysicsScene(scene* scn);

// resets physics view of a scene
void resetPhysicsScene(scene* scn);

// frees physics view of a scene
void freePhysicsScene(scene* scn);

// prints physics view of a scene
void printPhysicsScene(scene* scn);

#endif
