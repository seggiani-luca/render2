#include "arena/arena.h"         // arena allocator
#include "exception/exception.h" // eventLog, throw, xmalloc
#include "scene/entity/entity.h" // entity, field, fieldVtable, hierarchy
#include "script/field/field.h"  // Lisp field getters & setters
#include "script/lisp/execute.h" // Lisp AST constructors & evaluators
#include "script/lisp/lisp.h"    // value, environment, scriptContext
#include <string.h>              // memcpy, memset, strcmp, strncpy

// macro for numeric field get / set
#define NUM_FIELD_IMPL(type, errName)                               \
    value* type##FieldGet(arena* a, const field* f) {               \
        return numberMake(a, ((type##Field*)f)->val);               \
    }                                                               \
    void type##FieldSet(field* f, const value* val) {               \
        ARG_CHECK(val, VAL_NUMBER, errName " conversion requires number"); \
        ((type##Field*)f)->val = val->number;                       \
    }

NUM_FIELD_IMPL(int, "Integer")
NUM_FIELD_IMPL(float, "Float")

value* stringFieldGet(arena* a, const field* f) {
    return stringMake(a, ((stringField*)f)->str);
}

void stringFieldSet(field* f, const value* val) {
    ARG_CHECK(val, VAL_STRING, "String conversion requires string");

    // copy over
    stringField* sf = (stringField*)f;
    strncpy(sf->str, val->string, ENT_STR_SIZ);
    sf->str[ENT_STR_SIZ - 1] = '\0';
}

// gets a vector
value* vectorGet(arena* a, void* vec, int n) {
    value* list = NULL;
    value** tail = &list;

    // add each component
    float* values = vec;

    for(int i = 0; i < n; i++) {
        CONS_APPEND(a, tail, numberMake(a, values[i]));
    }

    return list;
}

// sets a vector
void vectorSet(void* vec, int n, const value* val) {
    ARG_CHECK(val, VAL_CONS, "Vector must be list");

    // get each component
    float* values = vec;

    for(int i = 0; i < n; i++) {
        if(val->type != VAL_CONS) {
            eventLog(ERROR, EXEC, "Vector requires %d elements", n);
            throw;
        }

        value* elem = val->cons.car;
        ARG_CHECK(elem, VAL_NUMBER, "Vector element must be number");

        values[i] = elem->number;
        val = val->cons.cdr;
    }

    if(val->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Vector must contain exactly %d elements", n);
        throw;
    }
}

// macro for vector field serialization / deserialization
#define VEC_VALUE_IMPL(n)                                    \
    value* float##n##FieldGet(arena* a, const field* f) {    \
        return vectorGet(a, &((float##n##Field*)f)->val, n); \
    }                                                        \
    void float##n##FieldSet(field* f, const value* val) {    \
        vectorSet(&((float##n##Field*)f)->val, n, val);      \
    }

// 2D vector field serialization / deserialization
VEC_VALUE_IMPL(2)

// 3D vector field serialization / deserialization
VEC_VALUE_IMPL(3)

// 4D vector field serialization / deserialization
VEC_VALUE_IMPL(4)

// serializes a matrix
value* matrixGet(arena* a, void* vec, int n) {
    value* list = NULL;
    value** rowTail = &list;

    // add each row
    float* values = vec;

    for(int r = 0; r < n; r++) {
        value* row = NULL;
        value** colTail = &row;

        for(int c = 0; c < n; c++) {
            CONS_APPEND(a, colTail, numberMake(a, values[r + c * n]));
        }

        CONS_APPEND(a, rowTail, row);
    }

    return list;
}

// deserializes a matrix
void matrixSet(void* vec, int n, const value* val) {
    ARG_CHECK(val, VAL_CONS, "Matrix must be list");

    // get each entry
    float* values = vec;

    // go through rows
    for(int r = 0; r < n; r++) {
        if(val->type != VAL_CONS) {
            eventLog(ERROR, EXEC, "Matrix requires %d rows", n);
            throw;
        }

        value* row = val->cons.car;

        // go through columns (of row)
        for(int c = 0; c < n; c++) {
            if(row->type != VAL_CONS) {
                eventLog(ERROR, EXEC, "Matrix requires %d columns", n);
                throw;
            }

            value* ent = row->cons.car;
            ARG_CHECK(ent, VAL_NUMBER, "Matrix entry must be number");

            values[r + c * n] = ent->number;
            row = row->cons.cdr;
        }

        if(row->type != VAL_NIL) {
            eventLog(ERROR, EXEC, "Matrix must contain exactly %d columns", n);
            throw;
        }

        val = val->cons.cdr;
    }

    if(val->type != VAL_NIL) {
        eventLog(ERROR, EXEC, "Matrix must contain exactly %d rows", n);
        throw;
    }
}

// macro for matrix field serialization / deserialization
#define MAT_SERIAL_IMPL(n)                                 \
    value* mat##n##FieldGet(arena* a, const field* f) {    \
        return matrixGet(a, &((mat##n##Field*)f)->val, n); \
    }                                                      \
    void mat##n##FieldSet(field* f, const value* val) {    \
        matrixSet(&((mat##n##Field*)f)->val, n, val);      \
    }

// 2D matrix field serialization / deserialization
MAT_SERIAL_IMPL(2)

// 3D matrix field serialization / deserialization
MAT_SERIAL_IMPL(3)

// 4D matrix field serialization / deserialization
MAT_SERIAL_IMPL(4)

value* quatFieldGet(arena* a, const field* f) {
    return float4FieldGet(a, f);
}

void quatFieldSet(field* f, const value* val) {
    float4FieldSet(f, val);
}

value* transformFieldGet(arena* a, const field* f) {
    transformField* tf = (transformField*)f;
    
    value* pos = vectorGet(a, &tf->val.position, 3);
    value* rot = vectorGet(a, &tf->val.rotation, 4);
    value* scale = vectorGet(a, &tf->val.scale, 3);

    return consMake(a, pos,
        consMake(a,    rot,
        consMake(a,    scale,
        nilMake())));
}

// helper macro to pop and set a vector member from val
#define FIELD_SET_VEC(target, dim, err) \
    {                                   \
        CONS_NEXT(val, _elem, err);     \
        vectorSet((target), (dim), _elem); \
    }

// helper macro to pop and set a numeric member from val
#define FIELD_SET_NUM(target, reqErr, typeErr) \
    {                                          \
        CONS_NEXT(val, _elem, reqErr);         \
        ARG_CHECK(_elem, VAL_NUMBER, typeErr); \
        (target) = _elem->number;              \
    }

void transformFieldSet(field* f, const value* val) {
    transformField* tf = (transformField*)f;

    FIELD_SET_VEC(&tf->val.position, 3, "Transform requires position");
    FIELD_SET_VEC(&tf->val.rotation, 4, "Transform requires rotation");
    FIELD_SET_VEC(&tf->val.scale,    3, "Transform requires scale");

    CONS_END(val, "Transform must contain exactly 3 elements");
}

value* cameraFieldGet(arena* a, const field* f) {
    const cameraField* cf = (const cameraField*)f;

    value* focalLength  = numberMake(a, cf->val.focalLength);
    value* iso          = numberMake(a, cf->val.iso);
    value* shutterSpeed = numberMake(a, cf->val.shutterSpeed);
    value* aperture     = numberMake(a, cf->val.aperture);
    value* near         = numberMake(a, cf->val.nearPlane);
    value* far          = numberMake(a, cf->val.farPlane);

    return consMake(a, focalLength,
        consMake(a, iso,
        consMake(a, shutterSpeed,
        consMake(a, aperture,
        consMake(a, near,
        consMake(a, far,
        nilMake()))))));
}

#define CAMERA_SET(member, label) \
    FIELD_SET_NUM(cf->val.member, "Camera requires " label, "Camera " label " must be number")

void cameraFieldSet(field* f, const value* val) {
    cameraField* cf = (cameraField*)f;

    CAMERA_SET(focalLength,  "focal length");
    CAMERA_SET(iso,          "ISO");
    CAMERA_SET(shutterSpeed, "shutter speed");
    CAMERA_SET(aperture,     "aperture");
    CAMERA_SET(nearPlane,    "near plane");
    CAMERA_SET(farPlane,     "far plane");

    CONS_END(val, "Camera must contain exactly 6 elements");
}

value* atmosphereFieldGet(arena* a, const field* f) {
    atmosphereField* af = (atmosphereField*)f;

    value* amb = vectorGet(a, &af->val.ambient, 3);
    value* sun = vectorGet(a, &af->val.sun, 3);
    value* bg = vectorGet(a, &af->val.background, 3);

    // TODO (low priority) handle references

    return consMake(a, amb,
        consMake(a,    sun,
        consMake(a,    bg,
        nilMake())));
}

void atmosphereFieldSet(field* f, const value* val) {
    atmosphereField* af = (atmosphereField*)f;

    FIELD_SET_VEC(&af->val.ambient,    3, "Atmosphere requires ambient");
    FIELD_SET_VEC(&af->val.sun,        3, "Atmosphere requires sun");
    FIELD_SET_VEC(&af->val.background, 3, "Atmosphere requires background");

    // TODO (low priority) handle references

    CONS_END(val, "Atmosphere must contain exactly 3 elements");
}

value* textureFieldGet(arena* a, const field* f) {
    (void)a;
    (void)f;

    // TODO (low priority) handle references
    return nilMake();
}

void textureFieldSet(field* f, const value* val) {
    (void)f;
    (void)val;
    
    // TODO (low priority) handle references
}

value* meshFieldGet(arena* a, const field* f) {
    (void)a;
    (void)f;
    
    // TODO (low priority) handle references AND submesh index
    return nilMake();
}

void meshFieldSet(field* f, const value* val) {
    (void)f;
    (void)val;
    
    // TODO (low priority) handle references AND submesh index
}

value* materialFieldGet(arena* a, const field* f) {
    (void)a;
    (void)f;
    
    // TODO (low priority) handle blocks 
    return nilMake();
}

void materialFieldSet(field* f, const value* val) {
    (void)f;
    (void)val;
    
    // TODO (low priority) handle blocks 
}

value* scriptFieldGet(arena* a, const field* f) {
    (void)a;
    (void)f;
    
    // TODO (low priority) handle references
    return nilMake();
}

void scriptFieldSet(field* f, const value* val) {
    (void)f;
    (void)val;
    
    // TODO (low priority) handle references
}

value* shaderFieldGet(arena* a, const field* f) {
    (void)a;
    (void)f;
    
    // TODO (low priority) handle references
    return nilMake();
}

void shaderFieldSet(field* f, const value* val) {
    (void)f;
    (void)val;
    
    // TODO (low priority) handle references
}

value* rigidBodyFieldGet(arena* a, const field* f) {
    const rigidBodyField* rbf = (const rigidBodyField*)f;

    value* mass  = numberMake(a, rbf->val.mass);

    return consMake(a, mass, nilMake());
}

void rigidBodyFieldSet(field* f, const value* val) {
    rigidBodyField* rbf = (rigidBodyField*)f;

    FIELD_SET_NUM(rbf->val.mass, "Rigid Body requires mass", "Rigid Body mass must be number");

    CONS_END(val, "Rigid Body must contain exactly 1 element");
}

value* colliderFieldGet(arena* a, const field* f) {
    const colliderField* colf = (const colliderField*)f;

    value* shape  = numberMake(a, colf->val.shape);
    value* skin   = numberMake(a, colf->val.skin);

    return consMake(a, shape, consMake(
        a, skin, nilMake()));
}

void colliderFieldSet(field* f, const value* val) {
    colliderField* colf = (colliderField*)f;

    FIELD_SET_NUM(colf->val.shape, "Collider requires shape", "Collider shape must be number");
    FIELD_SET_NUM(colf->val.skin, "Collider requires skin", "Collider skin must be number");

    CONS_END(val, "Collier must contain exactly 2 elements");
}
