#include "editor/editor.h"              // editor window management
#include "editor/hierarchy/hierarchy.h" // hierarchy editor panel
#include "editor/inspector/inspector.h" // inspector editor panel & field GUIs
#include "exception/exception.h"        // eventLog, throw, xmalloc
#include "scene/scene.h"                // scene, sceneIter, sceneBirth
#include "window/window.h"              // window, winRenderCallback, winUpdate
#include <stddef.h>                     // size_t, NULL, offsetof

// -- windows

// hook into entity hierarchy
extern window* hierarchyWin;

// hook into entity inspector
extern window* inspectorWin;

void editorWindowsCreate(scene* scn) {
    // create hierarchy
    hierarchyWin = winNew(
        HIERARCHY_WIDTH,
        HIERARCHY_HEIGHT,
        "Hierarchy",
        sceneCallbackMake(scn),
        NULL,
        WIN_DEPTH_OFF
    );
    if(!hierarchyWin) eventLog(ERROR, GUI, "Couldn't create hierarchy window");

    // create inspector
    inspectorWin = winNew(
        INSPECTOR_WIDTH,
        INSPECTOR_HEIGHT,
        "Inspector",
        entityCallbackMake(NULL),
        NULL,
        WIN_DEPTH_OFF
    );
    if(!inspectorWin) eventLog(ERROR, GUI, "Couldn't create inspector window");
}
