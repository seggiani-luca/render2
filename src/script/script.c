#include "arena/arena.h"         // arena
#include "data/mesh/mesh.h"      // mesh, meshSubmesh, meshSubmeshGet
#include "data/script/script.h"  // script asset & scriptTable
#include "exception/exception.h" // EXEC, eventLog, ERROR, ...
#include "input/input.h"         // KEY_DOWN_ALIAS, KEY_PRESS_ALIAS
#include "math/math.h"           // nativeEulerToQuat, nativeMatDet
#include "physics/physics.h"     // PHS_COLLIDER_NAME, PHS_TRANSFORM_NAME
#include "render/render.h"       // REN_MESH_NAME
#include "scene/entity/entity.h" // entityFromId, fieldGet, field, ...
#include "scene/scene.h"         // scene, SELF_NAME, scIterGet, ...
#include "script/lisp/execute.h" // nilMake, ARG_NEXT, ARG_END, ...
#include "script/lisp/lisp.h"    // value, environment, VAL_STRING, ...
#include "script/script.h"       // scriptScene, scriptEntity, scripts
#include "spatial/spatial.h"     // aabb, DIRT_MODIFY, aabbToWorld, ...
#include <stdint.h>              // uint32_t
#include <stdio.h>               // printf
#include <stdlib.h>              // free
#include <string.h>              // strcmp

// -- natives

// current entity
entity* curEnt = NULL;

// checks that a value is an entity
#define ARG_CHECK_ENTITY(val, err)                                    \
    if((val)->type != VAL_OTHER || (val)->other.type != VAL_ENTITY) { \
        eventLog(ERROR, EXEC, "%s", (err));                           \
        throw;                                                        \
    }

value* nativeLog(arena* a, environment* env, value* args) {
    // go through arguments
    while(args->type != VAL_NIL) {
        value* val = valueEvaluate(a, env, args->cons.car);
        valuePrint(val);
        
        // advance
        args = args->cons.cdr;
        if(args->type != VAL_NIL) printf(" ");
    }
    printf("\n");
    
    return nilMake();
}

value* nativeWarn(arena* a, environment* env, value* args) {
    ARG_NEXT(val, "Warn requires an argument");
    ARG_CHECK(val, VAL_STRING, "Warn takes a string argument");
    ARG_END("Warn takes exactly one argument");

    // warn
    eventLog(WARN, EXEC, "%s", val->string);

    return nilMake();
}

value* nativeError(arena* a, environment* env, value* args) {
    ARG_NEXT(val, "Error requires an argument");
    ARG_CHECK(val, VAL_STRING, "Error takes a string argument");
    ARG_END("Error takes exactly one argument");

    // error
    eventLog(ERROR, EXEC, "%s", val->string);
    throw;

    return nilMake();
}

value* nativeGetKey(arena* a, environment* env, value* args) {
    ARG_NEXT(neededState, "Get-key requires an argument");
    ARG_CHECK(neededState, VAL_STRING, "Get-key takes a string argument");

    ARG_NEXT(neededKey, "Get-key requires an argument");
    ARG_CHECK(neededKey, VAL_STRING, "Get-key takes a string argument");

    ARG_END("Get-key takes exactly two arguments");

    if(strcmp(neededState->string, KEY_PRESS_ALIAS) != 0
    && strcmp(neededState->string, KEY_RELES_ALIAS) != 0
    && strcmp(neededState->string, KEY_DOWN_ALIAS)  != 0) {
        eventLog(WARN, EXEC, "Unknown state in get-key");
        return boolMake(a, 0);
    }

    // get input
    inputState* local = inputGet();

    // query key
    int i = 0;
    int j = 0;
    for(;;) {
        inputKeyName name;
        if(j == NUM_MOUSE_BUTTONS) break;
        if(i == NUM_KEYS) name = mouseButtonNames[j++];
        else name = keyNames[i++];

        if(strcmp(neededKey->string, name.name) == 0) {
            keyState keyState = (i == NUM_KEYS) ?
                local->mouse.buttons[name.code] :
                local->keys[name.code];

            if(strcmp(neededState->string, KEY_PRESS_ALIAS) == 0) 
                return boolMake(a, keyState.press);
            if(strcmp(neededState->string, KEY_RELES_ALIAS) == 0)
                return boolMake(a, keyState.reles);
            if(strcmp(neededState->string, KEY_DOWN_ALIAS) == 0)
                return boolMake(a, keyState.down);

            break;
        }
    }

    eventLog(WARN, EXEC, "Unknown key in get-key");
    return boolMake(a, 0);
}

value* nativeGetAxis(arena* a, environment* env, value* args) {
    ARG_NEXT(neededAxis, "Get-axis requires an argument");
    ARG_CHECK(neededAxis, VAL_STRING, "Get-axis takes a string argument");
    ARG_END("Get-axis takes exactly one argument");

    // get input
    inputState* local = inputGet();

    // query axis
    if(strcmp(neededAxis->string, MOUSE_X_ALIAS) == 0)
        return numberMake(a, local->mouse.x);
    if(strcmp(neededAxis->string, MOUSE_Y_ALIAS) == 0)
        return numberMake(a, local->mouse.y);
    if(strcmp(neededAxis->string, MOUSE_SCROLL_ALIAS) == 0)
        return numberMake(a, local->mouse.scroll);

    eventLog(WARN, EXEC, "Unknown axis in get-axis");
    return nilMake();
}

// converts entity ID to float
float entToFloat(uint32_t id) {
    return *(float*) &id;
}

// converts float to entity ID
uint32_t floatToEnt(float fl) {
    return *(uint32_t*) &fl;
}

value* nativeFindEntity(arena* a, environment* env, value* args) {
    ARG_NEXT(name, "Find-entity requires an argument");
    ARG_CHECK(name, VAL_STRING, "Find-entity takes a string argument");
    ARG_END("Find-entity takes exactly one argument");

    // find entity
    if(strcmp(name->string, SELF_NAME) == 0) {
        return customMake(a, VAL_ENTITY, entToFloat(curEnt->id));
    }
    
    // owner scene
    scene* scn = ownerScene(curEnt);

    // go through all entities
    sceneIter iter = scIterGet(scn);
    do {
        if(strcmp(iter.cur->name, name->string) == 0)
        return customMake(a, VAL_ENTITY, entToFloat(iter.cur->id));
    } while(scIterNext(&iter));

    return nilMake();
}

value* nativeGetEntityName(arena* a, environment* env, value* args) {
    ARG_NEXT(id, "Get-entity-name requires an argument");
    ARG_CHECK_ENTITY(id, "Get-entity-name takes an entity argument");
    ARG_END("Get-entity-name takes exactly one argument");

    // get entity
    entity* ent = entityFromId(floatToEnt(id->other.value));
    if(ent) {
        return stringMake(a, ent->name);
    }

    return nilMake();
}

value* nativeGetEntityChild(arena* a, environment* env, value* args) {
    ARG_NEXT(id, "Get-entity-child requires an argument");
    ARG_CHECK_ENTITY(id, "Get-entity-child takes an entity first argument");

    ARG_NEXT(name, "Get-entity-child requires a second argument");
    ARG_CHECK(name, VAL_STRING, "Get-entity-child takes a string second argument");

    ARG_END("Get-entity-child takes exactly two arguments");

    // get entity
    entity* ent = entityFromId(floatToEnt(id->other.value));
    if(!ent) return nilMake();

    entity* child = ent->child;
    while(child) {
        if(strcmp(child->name, name->string) == 0)
            return customMake(a, VAL_ENTITY, entToFloat(child->id));

        child = child->peer;
    }

    return nilMake();
}

value* nativeGetEntityChildren(arena* a, environment* env, value* args) {
    ARG_NEXT(id, "Get-entity-children requires an argument");
    ARG_CHECK_ENTITY(id, "Get-entity-children takes an entity argument");
    ARG_END("Get-entity-children takes exactly one argument");

    // get entity
    entity* ent = entityFromId(floatToEnt(id->other.value));
    if(!ent) return nilMake();

    // build children list
    value* list = nilMake();
    entity* child = ent->child;
    while(child) {
        list = consMake(a, customMake(a, VAL_ENTITY, entToFloat(child->id)), list);
        child = child->peer;
    }

    return list;
}

value* nativeGetEntityParent(arena* a, environment* env, value* args) {
    ARG_NEXT(id, "Get-entity-parent requires an argument");
    ARG_CHECK_ENTITY(id, "Get-entity-parent takes an entity argument");
    ARG_END("Get-entity-parent takes exactly one argument");

    // get entity
    entity* ent = entityFromId(floatToEnt(id->other.value));
    if(ent && ent->parent) {
        return customMake(a, VAL_ENTITY, entToFloat(ent->parent->id));
    }

    return nilMake();
}

value* nativeGetField(arena* a, environment* env, value* args) {
    ARG_NEXT(name, "Get-field requires an argument");
    ARG_CHECK(name, VAL_STRING, "Get-field takes a string argument");
    ARG_END("Get-field takes exactly one argument");

    // get current entity
    if(!curEnt) return nilMake();

    // get field
    field* fld = fieldGet(curEnt, name->string);
    if(!fld) return nilMake();

    return fieldValueGet(a, fld);
}

value* nativeSetField(arena* a, environment* env, value* args) {
    ARG_NEXT(name, "Set-field requires an argument");
    ARG_CHECK(name, VAL_STRING, "Set-field takes a string first argument");

    ARG_NEXT(val, "Set-field requires a second argument");
    ARG_END("Set-field takes exactly two arguments");

    // get current entity
    if(!curEnt) return nilMake();

    // get field
    field* fld = fieldGet(curEnt, name->string);
    if(!fld) return nilMake();

    fieldValueSet(fld, val);

    // flag dirty
    sceneDirt(curEnt->id, DIRT_MODIFY);

    return nilMake();
}

value* nativeRequireField(arena* a, environment* env, value* args) {
    ARG_NEXT(typ, "Require-field requires an argument");
    ARG_CHECK(typ, VAL_STRING, "Require-field takes a string first argument");

    ARG_NEXT(name, "Require-field requires an argument");
    ARG_CHECK(name, VAL_STRING, "Require-field takes a string second argument");

    ARG_END("Require-field takes exactly two arguments");

    // get constructor
    fieldCtor ctor = NULL;
    for(size_t i = 0; i < FIELD_CTOR_TABLE_SIZ; i++) {
        ctorTableElement* cur = &fieldCtorTable[i];
        if(strcmp(cur->tag, typ->string) == 0) ctor = cur->ctor;
    }
    if(!ctor) {
        eventLog(WARN, EXEC, "Required field type unknown");
        return nilMake();
    } 

    // create field 
    fieldAppend(curEnt, ctor(name->string));

    return nilMake();
}

// custom native environment entries helper
nativeEnvEntry customNativeEntriesHelper[NUM_CUSTOM_NATIVE_ENTRIES] = {
    // arithmetic overrides 
    { .key = "+", .fn = nativeVecAdd },
    { .key = "-", .fn = nativeVecSub },
    { .key = "*", .fn = nativeVecMul },
    { .key = "/", .fn = nativeVecDiv },
    
    // vector aritmhetic
    { .key = "dot",         .fn = nativeVecDot        },
    { .key = "cross",       .fn = nativeVecCross      },
    { .key = "hadamard",    .fn = nativeVecHadamard   },
    { .key = "norm-square", .fn = nativeVecNormSqr    },
    { .key = "norm",        .fn = nativeVecNorm       },
    { .key = "normalize",   .fn = nativeVecNormalized },

    // matrix arithmetic
    { .key = "transpose", .fn = nativeMatTran },
    { .key = "det",       .fn = nativeMatDet },
    { .key = "invert",    .fn = nativeMatInv },

    // quaternion arithmetic
    { .key = "quat+",            .fn = nativeQuatAdd        },
    { .key = "quat-",            .fn = nativeQuatSub        },
    { .key = "quat*",            .fn = nativeQuatMul        },
    { .key = "quat/",            .fn = nativeQuatDivSca     },
    { .key = "quat-conjugate",   .fn = nativeQuatConj       },
    { .key = "quat-invert",      .fn = nativeQuatInv        },
    { .key = "quat-norm-square", .fn = nativeQuatNormSqr    },
    { .key = "quat-norm",        .fn = nativeQuatNorm       },
    { .key = "quat-normalize",   .fn = nativeQuatNormalized },
    { .key = "quat-angle-axis",  .fn = nativeQuatAngleAxis  },
    { .key = "quat-rotate",      .fn = nativeQuatRotate     },
    { .key = "quat-to-euler",    .fn = nativeQuatToEuler    },
    { .key = "euler-to-quat",    .fn = nativeEulerToQuat    },

    // logging
    { .key = "log",      .fn = nativeLog   },
    { .key = "warn",     .fn = nativeWarn  },
    { .key = "error",    .fn = nativeError },

    // input
    { .key = "get-key",  .fn = nativeGetKey  },
    { .key = "get-axis", .fn = nativeGetAxis },

    // entity handling
    { .key = "find-entity",      .fn = nativeFindEntity        },
    { .key = "entity-name",      .fn = nativeGetEntityName     },
    { .key = "entity-child",     .fn = nativeGetEntityChild    },
    { .key = "entity-children",  .fn = nativeGetEntityChildren },
    { .key = "entity-parent",    .fn = nativeGetEntityParent   },

    // field handling // TODO (low priority) move to standard interface 
    { .key = "get-field",            .fn = nativeGetField },
    { .key = "set-field",            .fn = nativeSetField },
    { .key = "require-field",        .fn = nativeRequireField },

	// TODO (low priority) add scene handling
};

// -- execution 

// populate script environment
void populateEnvironment(float deltaTime, script* scr) {
    value* deltaTimeVal = numberMake(&scr->ctx->execArena, deltaTime);
    frameAdd(scr->ctx->env->scriptFrame, DELTA_TIME_KEY, deltaTimeVal);

    value* selfEntity = numberMake(&scr->ctx->execArena, entToFloat(curEnt->id));
    frameAdd(scr->ctx->env->scriptFrame, SELF_NAME, selfEntity);
}

void scripts(scene* scn, const char* hook, float deltaTime) {
    if(!scn) return;

    // go through executables 
    spatialIter iter = spatialAll(&scn->script.index);
    scriptEntity* sent = NULL;
    while(spatialNext(&iter, (void**)&sent)) {
        // recover source entity
        curEnt = entityFromId(sent->id);
        if(!curEnt) continue;

        // execute attached scripts
        for(size_t i = 0; i < sent->capacity; i++) {
            script* scr = sent->scripts[i];
            if(!scr) break;

            INIT_JUMPS;

            // prepare script for execution
            scriptRewind(scr->ctx);
            populateEnvironment(deltaTime, scr);

            // execute requested hook
            if(!scriptEvaluateFunc(scr->ctx, hook))
                eventLog(ERROR, EXEC,
                    "Couldn't execute hook \"%s\" on entity \"%s\"",
                    hook, curEnt->name);
        }
    }

    curEnt = NULL;
}

void scriptForceStart(entity* ent, scriptField* field) {
    if(!field->ref) return;
    script* scr = field->ref->data; 

    curEnt = ent;

    // run it   
    INIT_JUMPS;

    // prepare script for execution
    scriptRewind(scr->ctx);
    populateEnvironment(0.0f, scr); // null delta

    // execute requested hook
    if(!scriptEvaluateFunc(scr->ctx, START_HOOK))
        eventLog(ERROR, EXEC,
            "Couldn't bootstrap start on entity \"%s\"",
            curEnt->name);

    curEnt = NULL;
}

// -- views 

// insert script in script entity
void insertScript(scriptEntity* ent, script* scr) {
    // full?
    if(ent->count == ent->capacity) {
        // reallocate 
        size_t oldCap = ent->capacity;
        size_t newCap = oldCap ? oldCap * 2 : ENT_SCRIPTS_SIZE_STEP;
        ent->scripts = xrealloc(ent->scripts, newCap * sizeof(script*));
        ent->capacity = newCap;

        // zero out
        for(size_t i = oldCap; i < newCap; i++) ent->scripts[i] = NULL;
    }

    // insert
    for(size_t i = 0 ; i < ent->capacity; i++) {
        if(!ent->scripts[i]) {
            ent->scripts[i] = scr;
            ent->count++;

            return;
        }
    }
}

void* scriptFilter(
    scene* scn __attribute__((unused)),
    entity* ent,
    void* ctx __attribute__((unused))
) {
    // get transform
    field* transformF = fieldGet(ent, PHS_TRANSFORM_NAME);

    // get world position, default if no transform
    mat4 transform = transformF ? worldPosition(ent, 1) : matEye4();

    // get collider and mesh
    colliderField* colF = (colliderField*)fieldGet(ent, PHS_COLLIDER_NAME);
    meshField* meshF = (meshField*)fieldGet(ent, REN_MESH_NAME);

    // check mesh
    mesh* msh = meshF && meshF->ref ? meshF->ref->data : NULL;
    
    // get submesh
    meshSubmesh* sm = msh ? meshSubmeshGet(msh, meshF->submesh) : NULL;

    // note that collider, mesh and transform are allowed to be NULL

    // allocate entity
    scriptEntity* sent = xmalloc(sizeof(scriptEntity));
    sent->id = ent->id;
    sent->transform = transform;
    sent->col = colF ? &colF->val : NULL;
    sent->sm = sm;
    
    // setup script table
    sent->count = 0;
    sent->capacity = 0;
    sent->scripts = NULL;

    // look for scripts
    field* cur = ent->root;
    while(cur) {
        if(cur->vtable == &scriptFieldVtable) {
            scriptField* sf = (scriptField*)cur;

            // found one
            if(sf->ref) insertScript(sent, sf->ref->data);
        }

        cur = cur->next;
    }

    // don't index entities without scripts
    if(sent->count == 0) {
        free(sent);
        return NULL;
    }

    return sent;
}

void scriptFreeC(
    void* ent,
    void* ctx __attribute__((unused)) 
) {
    scriptEntity* sent = ent;
    
    free(sent->scripts);
    free(sent);
}

void scriptPrintC(
    scene* scn __attribute__((unused)),
    void* ent,
    void* ctx __attribute__((unused))
) {
    scriptEntity* sent = ent;

    printf("Entity ID: %u\n", sent->id);
    for(size_t i = 0; i < sent->capacity; i++) {
        if(!sent->scripts[i]) break;
        printf("Script: %p\n", (void*)sent->scripts[i]);
    }
}

aabb scriptBounds(
    scene* scn __attribute__((unused)),
    void* ent,
    void* ctx __attribute__((unused))
) {
    scriptEntity* sent = ent;

    // only if collider and submesh are defined
    if(!sent->col || !sent->sm) return boundsEmpty;

    // get mesh bounds
    aabb meshBounds = sent->sm->bounds;

    // add collider skin
    float skin = sent->col->skin;
    meshBounds.lower = vecSub3(meshBounds.lower,
        (float3){ skin, skin, skin }
    );
    meshBounds.upper = vecAdd3(meshBounds.upper,
        (float3){ skin, skin, skin }
    );

    // convert to world bounds
    aabb worldBounds = aabbToWorld(meshBounds, sent->transform);

    return worldBounds; 
}

// script spatial callbacks
spatialCallbacks scriptSpatialCbacks = {
    .filter = scriptFilter,
    .free = scriptFreeC,
    .print = scriptPrintC,
    .bounds = scriptBounds,
    .ctx = NULL
};

void scriptSceneNew(scene* scn) {
    // work on script scene
    if(!scn) return;
    scriptScene* scr = &scn->script;
    
    // create spatial indices
    scr->index = spatialIndexNew(&scriptSpatialCbacks);
}

void scriptSceneUpdate(scene* scn) {
    // work on script scene
    if(!scn) return;
    scriptScene* scr = &scn->script;
    
    // update spatial indices
    spatialIndexUpdate(scn, &scr->index);
}

void scriptSceneReset(scene* scn) {
    // work on script scene
    if(!scn) return;
    scriptScene* scr = &scn->script;
    
    // reset spatial indices
    spatialIndexReset(&scr->index);
}

void scriptSceneFree(scene* scn) {
    // work on script scene
    if(!scn) return;
    scriptScene* scr = &scn->script;

    // free spatial indices
    spatialIndexFree(&scr->index);
}

void scriptScenePrint(scene* scn) {
    // work on script scene
    if(!scn) return;
    scriptScene* scr = &scn->script;

    // print spatial indices
    spatialIndexPrint(&scr->index);
}

