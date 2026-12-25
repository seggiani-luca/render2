#ifndef PHYSICS_INTEGRATION_H
#define PHYSICS_INTEGRATION_H

#include "../collision/collision.h"

// forward declaration for physics events
typedef struct physicsEntity physicsEntity;

// -- solver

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
void collisionsResolve(collisionMap* map);

#endif
