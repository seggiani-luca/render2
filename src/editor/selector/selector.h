#ifndef EDITOR_SELECTOR_H
#define EDITOR_SELECTOR_H

#include "data/data.h"               // dataRef, dataTable, dataImport
#include "data/material/material.h"  // material, blendMode, materialTable
#include "data/mesh/mesh.h"          // mesh, meshSubmesh, meshSurface
#include "data/script/script.h"      // script asset & scriptTable
#include "data/texture/texture.h"    // texture, textureTable, textureFilter
#include "gui/src/backend/backend.h" // guiContext, guiLayerId, guiRect
#include "window/window.h"           // window, winRenderCallback, winUpdate

// -- constants

// data and shader selector size
#define DATASEL_WIDTH 600
#define DATASEL_HEIGHT 400

// path selector size
#define PATHSEL_WIDTH 500
#define PATHSEL_HEIGHT 500

// offset for import button
#define IMPORT_OFF 520.0f

// offset for path button
#define PATH_OFF 50.0f 

// -- selectors

// selects data for arbitrary table
int dataGui(
    guiContext* ctx,
    guiLayerId layId,
    guiRect rect,
    dataRef** ref,
    dataTable* tab
);

// specializes dataGui for a certain data table
#define SELECTOR_GUI(data)                                              \
    static inline int data##Gui(                                        \
        guiContext* ctx,                                                \
        guiLayerId layId,                                               \
        guiRect rect,                                                   \
        void* val                                                       \
    ) {                                                                 \
        return dataGui(ctx, layId, rect, (dataRef**)val, &data##Table); \
    }

// specializations of dataGui
SELECTOR_GUI(texture)
SELECTOR_GUI(mesh)
SELECTOR_GUI(material)
SELECTOR_GUI(script)

// selects shader data
int shaderGui(guiContext* ctx, guiLayerId layId, guiRect rect, void* val);

// selects a path 
int pathGui(guiContext* ctx, guiLayerId layId, guiRect rect, void* val);

// -- callbacks

// makes data selector callback
winRenderCallback dataselCallbackMake(
    dataRef** ref,
    dataTable* tab,
    guiContext* orig
);

// makes shader selector callback
winRenderCallback shaderselCallbackMake(dataRef** ref, guiContext* orig);

// makes path selector callback
winRenderCallback pathselCallbackMake(
    char* path,
    guiContext* orig,
    char* curPath
);

#endif
