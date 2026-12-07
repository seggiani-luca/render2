#ifndef SCRIPT_H
#define SCRIPT_H

// setup for the Scheme execution engine
#define USE_CUSTOM_NATIVE_ENTRIES
#define USE_CUSTOM_TYPES

// custom special forms 
#define NUM_CUSTOM_NATIVE_ENTRIES 39

// custom value types
typedef enum {
	VAL_ENTITY
} customValueType;

#include "lisp/lisp.h"

// forward declaration of scene and entity 
typedef struct scene scene;
typedef struct entity entity;

// -- constants

// start hook
#define START_HOOK "start"

// update hook
#define UPDATE_HOOK "update"

// script hook keys
#define DELTA_TIME_KEY "delta-time"

// -- execution

// starts a script in scene
void scriptStart(entity* ent);

// starts all scripts in scene
void scriptsStart(entity* ent);

// updates a script 
void scriptUpdate(entity* ent, float deltaTime);

// updates all scripts in scene
void scriptsUpdate(entity* ent, float deltaTime);

#endif
