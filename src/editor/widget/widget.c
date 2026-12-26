#include "editor/editor.h"                   // editor window management
#include "editor/selector/selector.h"        // data, shader & path selector GUIs
#include "editor/widget/widget.h"            // editor widget GUIs
#include "math/math.h"                       // float3, mat4, quat, transform
#include "physics/collision/collision.h"     // collider, GJK/EPA, collision events
#include "physics/integration/integration.h" // rigidBody & integration steps
#include "render/render.h"                   // renderScene, camera, atmosphere
#include "scene/entity/entity.h"             // entity, field, fieldVtable, hierarchy
#include "gui/src/backend/backend.h"         // guiContext, guiLayerId, guiRect
#include "gui/src/widget/widget.h"           // GUI widget primitives
#include <stdint.h>                          // uint32_t, uintptr_t
#include <stdio.h>                           // FILE, printf, fprintf, fopen
#include <stdlib.h>                          // malloc, calloc, realloc, free, exit

// float GUI with untits
int floatUnitGui(
    guiContext* ctx,
    guiLayerId layId,
    guiRect rect,
    void* val,
    const char* prefix, 
    const char* suffix 
) {
    // int to string
    char str[GUI_OUT_BUF_SIZ];
    snprintf(str, GUI_OUT_BUF_SIZ, "%s%.2g%s", prefix, *(float*)val, suffix);

    // update actual value on submit
    char* in = guiEditBox(ctx, layId, rect, str, (uint64_t)val + 1);
    if(in && val) {
        *(float*)val = atof(in);
        return 1;
    }

    return 0;
}

// pushes a vector edit box 
int vectorGui(
    guiContext* ctx,
    guiLayerId layId,
    guiRect rect,
    void* val,
    int n
) {
    // calculate float edit box span
    float span = (rect.w - (n - 1) * 1 GUI_PAD) / n;
    rect.w = span;

    // make float edit boxes
    int ret = 0;
    for(int i = 0; i < n; i++) {
        if(floatGui(ctx, layId, rect, val + i * sizeof(float))) ret = 1; 
        rect.x += span + 1 GUI_PAD;
    }

    return ret;
}

// macro for vector edit boxes
#define VEC_FIELD_GUI(n)                                                            \
    int float##n##Gui(guiContext* ctx, guiLayerId layId, guiRect rect, void* val) { \
        return vectorGui(ctx, layId, rect, val, n);                                 \
    }

// 2D vector edit box
VEC_FIELD_GUI(2)

// 3D vector edit box
VEC_FIELD_GUI(3)

// 3D vector edit box with units
int float3UnitGui(
    guiContext *ctx,
    guiLayerId layId,
    guiRect rect,
    void *val,
    const char* unit
) {
    int n = 3;

    // calculate float edit box span
    float span = (rect.w - (n - 1) * 1 GUI_PAD) / n;
    rect.w = span;

    // make float edit boxes
    int ret = 0;
    for(int i = 0; i < n; i++) {
        if(floatUnitGui(ctx, layId, rect, val + i * sizeof(float), "", unit)) ret = 1; 
        rect.x += span + 1 GUI_PAD;
    }

    return ret;
}

// 4D vector edit box
VEC_FIELD_GUI(4)

// pushes a matrix row edit box 
int matrixRowGui(
    guiContext* ctx,
    guiLayerId layId,
    guiRect rect,
    void* val,
    int n
) {
    // calculate float edit box span
    float span = (rect.w - (n - 1) * 1 GUI_PAD) / n;
    rect.w = span;

    // make float edit boxes
    int ret = 0;
    for(int i = 0; i < n; i++) {
        if(floatGui(ctx, layId, rect, val + n * i * sizeof(float))) ret = 1;
        rect.x += span + 1 GUI_PAD;
    }

    return ret;
}

// macro for matrix edit boxes
#define MAT_FIELD_GUI(n)                                                          \
    int mat##n##Gui(guiContext* ctx, guiLayerId layId, guiRect rect, void* val) { \
        int ret = 0;                                                              \
        for(int i = 0; i < n; i++) {                                              \
            if(matrixRowGui(ctx, layId, rect, ((float*)val) + i, n)) ret = 1;     \
            guiDown(ctx, layId, rect.h + 1 GUI_PAD);                              \
        }                                                                         \
                                                                                  \
        return ret;                                                               \
    }                                                                             \

// 2x2 matrix edit box
MAT_FIELD_GUI(2)

// 3x3 matrix edit box
MAT_FIELD_GUI(3)

// 4x4 matrix edit box
MAT_FIELD_GUI(4)

int transformGui(guiContext* ctx, 
    guiLayerId layId,
    guiRect rect,
    void* val
) {
    rect.x += NAME_OFF;
    rect.w -= NAME_OFF;

    // modify return
    int ret = 0;

    // position
    if(float3UnitGui(ctx, layId, rect, ((float3*)val), " m")) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Position");

    // rotation
    if(float3UnitGui(ctx, layId, rect, ((float3*)val) + 1, "\x9F")) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD 
    }, "Rotation");

    // scale
    if(float3Gui(ctx, layId, rect, ((float3*)val) + 2)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD 
    }, "Scale");

    return ret;
}

int cameraGui(guiContext* ctx, guiLayerId layId, guiRect rect, void* val) {
    rect.x += NAME_OFF;
    rect.w -= NAME_OFF;

    camera* c = (camera*)val;

    // modify return
    int ret = 0;

    guiDown(ctx, SCROLL, GUI_TXT_HEIGHT + 2 GUI_PAD);
    guiSeparator(ctx, SCROLL, (guiRect){
        2 GUI_PAD, 3 GUI_PAD,
        WIN_WIDTH - 4 GUI_PAD, GUI_TXT_HEIGHT
    }, "Optics");

    // focal length
    if(floatUnitGui(ctx, layId, rect, &c->focalLength, "", " mm")) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "F. Length");

    // ISO
    if(floatGui(ctx, layId, rect, &c->iso)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "ISO");

    // shutter speed
    if(floatUnitGui(ctx, layId, rect, &c->shutterSpeed, "", " ms")) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "S. Speed");

    // aperture
    if(floatUnitGui(ctx, layId, rect, &c->aperture, "f/", "")) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Aperture");

    guiDown(ctx, SCROLL, GUI_TXT_HEIGHT + 2 GUI_PAD);
    guiSeparator(ctx, SCROLL, (guiRect){
        2 GUI_PAD, 3 GUI_PAD,
        WIN_WIDTH - 4 GUI_PAD, GUI_TXT_HEIGHT
    }, "Clipping");

    // near
    if(floatGui(ctx, layId, rect, &c->nearPlane)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Near");

    // far
    if(floatGui(ctx, layId, rect, &c->farPlane)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Far");

    return ret;
}

// pushes an atmosphere edit box
int atmosphereGui(
    guiContext* ctx,
    guiLayerId layId,
    guiRect rect,
    void* val
) {
    rect.x += NAME_OFF;
    rect.w -= NAME_OFF;

    atmosphere* a = (atmosphere*)val;
    
    // modify return
    int ret = 0;

    // sun 
    if(float3Gui(ctx, layId, rect, &a->sun)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Sun Color");

    // ambient
    guiDown(ctx, SCROLL, GUI_TXT_HEIGHT + 2 GUI_PAD);
    guiSeparator(ctx, SCROLL, (guiRect){
        2 GUI_PAD, 3 GUI_PAD,
        WIN_WIDTH - 4 GUI_PAD, GUI_TXT_HEIGHT
    }, "Ambient");

    if(float3Gui(ctx, layId, rect, &a->ambient)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Color");
    
    if(textureGui(ctx, layId, rect, &a->ambientMap)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Cubemap");
        
    // background
    guiDown(ctx, SCROLL, GUI_TXT_HEIGHT + 2 GUI_PAD);
    guiSeparator(ctx, SCROLL, (guiRect){
        2 GUI_PAD, 3 GUI_PAD,
        WIN_WIDTH - 4 GUI_PAD, GUI_TXT_HEIGHT
    }, "Sky");
    
    if(float3Gui(ctx, layId, rect, &a->background)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Color");
    
    if(textureGui(ctx, layId, rect, &a->backgroundMap)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Cubemap");

    guiDown(ctx, SCROLL, GUI_TXT_HEIGHT + 2 GUI_PAD);
    guiSeparator(ctx, SCROLL, (guiRect){
        2 GUI_PAD, 3 GUI_PAD,
        WIN_WIDTH - 4 GUI_PAD, GUI_TXT_HEIGHT
    }, "Fog");
    
    if(float3Gui(ctx, layId, rect, &a->fogColor)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Color");
    
    if(floatGui(ctx, layId, rect, &a->fogDensity)) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Density");

    return ret;
}

int meshFieldEditGui(
    guiContext* ctx,
    guiLayerId id,
    guiRect rect,
    void* val
) {
    meshField* mf = (meshField*)val;

    int ret = meshGui(ctx, id, rect, &mf->ref);
    guiDown(ctx, id, rect.h + 1 GUI_PAD);

    rect.x += NAME_OFF;
    rect.w -= NAME_OFF;

    // draw submesh index below mesh selector
    if(intGui(ctx, id, rect, &mf->submesh)) ret = 1;
    guiDown(ctx, id, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 4 GUI_PAD
    }, "Submesh");

    return ret;
}

int materialBlockGui(
    guiContext* ctx,
    guiLayerId id,
    guiRect rect,
    void* val
) {
    materialBlock* block = (materialBlock*)val;

    int ret = 0;

    // so i guess guiUp?
    guiDown(ctx, id, - 1 GUI_PAD);
    
    for(size_t i = 0; i < block->count; i++) {
        // entry label
        char label[32];
        snprintf(label, sizeof(label), "Slot %zu", i);

        guiDown(ctx, id, rect.h);
        guiText(ctx, SCROLL, (guiPos){
            2 GUI_PAD, 4 GUI_PAD
        }, label);

        // material selector
        if(materialGui(ctx, id, rect, &block->refs[i])) ret = 1;
        guiDown(ctx, id, rect.h + 2 GUI_PAD);
    }
    
    guiDown(ctx, id, GUI_TXT_HEIGHT + 4 GUI_PAD);

    // new slot button
    if(guiButton(ctx, SCROLL, (guiRect){
        2 GUI_PAD, 1 GUI_PAD,
        rect.w / 2 - 1 GUI_PAD, GUI_TXT_HEIGHT + 2 GUI_PAD
    }, ICO_NEW, "New Slot")) {
        materialBlockAdd(block);
    }
    
    // remove slot button
    if(guiButton(ctx, SCROLL, (guiRect){
        2 GUI_PAD + rect.w / 2 + 1 GUI_PAD, 1 GUI_PAD,
        rect.w / 2 - 1 GUI_PAD, GUI_TXT_HEIGHT + 2 GUI_PAD
    }, ICO_DELETE, "Remove Slot")) {
        materialBlockRemove(block);
    }

    return ret;
}

int rigidBodyGui(guiContext* ctx, 
    guiLayerId layId,
    guiRect rect,
    void* val
) {
    rect.x += NAME_OFF;
    rect.w -= NAME_OFF;

    rigidBody* rb = (rigidBody*)val;

    // modify return
    int ret = 0;

	guiDown(ctx, SCROLL, GUI_TXT_HEIGHT + 2 GUI_PAD);
    guiSeparator(ctx, SCROLL, (guiRect){
        2 GUI_PAD, 3 GUI_PAD,
        WIN_WIDTH - 4 GUI_PAD, GUI_TXT_HEIGHT
    }, "Constraints");

    // setup type drop-down
    static const guiDropDownElem classElems[] = {
        {
            .name = "Full",
            .val = BODY_FULL 
        },
        {
            .name = "Position Only",
            .val = BODY_POSITION 
        },
        {
            .name = "Kinematic",
            .val = BODY_KINEMATIC 
        }
    };

    // type
    if(guiDropDown(ctx, layId, rect, 
        classElems, BODY_CLASSES, (int*)&rb->class,
        (uint64_t)&rb->class + 1)) {
        ret = 1;
    }
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Class");

    guiDown(ctx, SCROLL, GUI_TXT_HEIGHT + 2 GUI_PAD);
    guiSeparator(ctx, SCROLL, (guiRect){
        2 GUI_PAD, 3 GUI_PAD,
        WIN_WIDTH - 4 GUI_PAD, GUI_TXT_HEIGHT
    }, "Physical");

    // mass 
    if(floatUnitGui(ctx, layId, rect, &rb->mass, "", " kg")) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Mass");

    // correct mass
    if(rb->mass < 0.01f) rb->mass = 0.01f;

    return ret;
}

int colliderGui(guiContext* ctx, 
    guiLayerId layId,
    guiRect rect,
    void* val
) {
    rect.x += NAME_OFF;
    rect.w -= NAME_OFF;

    collider* col = (collider*)val;

    // modify return
    int ret = 0;

    guiDown(ctx, SCROLL, GUI_TXT_HEIGHT + 2 GUI_PAD);
    guiSeparator(ctx, SCROLL, (guiRect){
        2 GUI_PAD, 3 GUI_PAD,
        WIN_WIDTH - 4 GUI_PAD, GUI_TXT_HEIGHT
    }, "Geometrical");
   
    // setup type drop-down
    static const guiDropDownElem colliderElems[] = {
        {
            .name = "Box",
            .val = COLLIDER_BOX
        },
        {
            .name = "Ellipsoid",
            .val = COLLIDER_ELLIPSOID 
        },
        {
            .name = "Mesh",
            .val = COLLIDER_MESH 
        }
    };

    // type
    if(guiDropDown(ctx, layId, rect, 
        colliderElems, COLLIDER_SHAPES, (int*)&col->shape,
        (uint64_t)&col->shape + 1)) {
        ret = 1;
    }
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Shape");

    // skin 
    if(floatUnitGui(ctx, layId, rect, &col->skin, "", " m")) ret = 1;
    guiDown(ctx, layId, rect.h + 1 GUI_PAD);
    guiText(ctx, SCROLL, (guiPos){
        2 GUI_PAD, 3 GUI_PAD
    }, "Skin");

    return ret;
}
