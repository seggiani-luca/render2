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

void centerWindows(window* a, window* b, window* c) {
    // get monitor dimensions
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    int screenX, screenY, screenW, screenH;
    glfwGetMonitorWorkarea(
        monitor,
        &screenX, &screenY,
        &screenW, &screenH
    );

    // calculate total width 
    int gap = 10;
    int totalW =
        a->fbWidth +
        b->fbWidth +
        c->fbWidth +
        gap * 2;

    // get all y coordinates
    int ya = screenY + (screenH - a->fbHeight) / 2;
    int yb = screenY + (screenH - b->fbHeight) / 2;
    int yc = screenY + (screenH - c->fbHeight) / 2;

    // get starting x coordinate
    int x = screenX + (screenW - totalW) / 2;

    // move windows
    winMove(a, x, ya);
    x += a->fbWidth + gap;
    winMove(b, x, yb);
    x += b->fbWidth + gap;
    winMove(c, x, yc);
}
