#ifndef PHYSICS_SOLVER_H
#define PHYSICS_SOLVER_H

#include "physics/collision/collision.h" // collisionMap

// forward declaration for physics events
typedef struct physicsEntity physicsEntity;

// -- solver

// restitution coefficient and velocity threshold for velocity solving
#define PHYSICS_RESTITUTION 0.05f
#define RESTITUTION_THRESHOLD 0.5f

// friction coefficient for velocity solving
#define PHYSICS_FRICTION 0.3f

// collision slop and correction for position solving
#define POSITION_SLOP 0.002f
#define POSITION_CORRECTION 0.8f

// max collision solver iterations
#define SOLVER_MAX_ITERS 4

// resolves collisions on bodies from map
void collisionsResolve(collisionMap* map, spatialIndex* idx);

#endif
