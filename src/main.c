#include "data/data.h"           // dataRef, dataTable, dataImport
#include "editor/editor.h"       // editor window management
#include "exception/exception.h" // eventLog, throw, xmalloc
#include "input/input.h"         // inputAttach, inputGet, inputReset
#include "physics/physics.h"     // physicsEntity, physicsScene, physics
#include "render/render.h"       // renderScene, camera, atmosphere
#include "scene/scene.h"         // scene, sceneIter, sceneBirth
#include "script/script.h"       // scriptScene, scriptEntity, scripts
#include "time/time.h"           // absTime, deltaTime
#include "window/window.h"       // window, winRenderCallback, winUpdate
#include <stddef.h>              // size_t, NULL, offsetof

// -- windows

// main engine window
window* mainWin = NULL;

// entity hierarchy
window* hierarchyWin = NULL;

// entity inspector
window* inspectorWin = NULL;

// -- utils

// cleans up after termination
void cleanup() {
    // free data tables
    dataTablesFree();

    // free windows
    winFree(inspectorWin);
    winFree(hierarchyWin);
    winFree(mainWin);
}

// centers the editor windows on the screen (only on X11)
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

// -- main

// main game scene
scene* mainScene;

// main game loop
int mainLoop() {
        // run editor
        if(!winUpdate(hierarchyWin)) return 0;
        if(!winUpdate(inspectorWin)) return 0;
        
        // rebirth scene if necessary
        if(mainScene->reborn) {
            sceneBirth(mainScene);
            scripts(mainScene, START_HOOK, 0.0f); // null delta
        }

        // script update
        if(mainScene->dirty == 1) scriptSceneUpdate(mainScene);
        scripts(mainScene, UPDATE_HOOK, deltaTime());

        // physics update
        if(mainScene->dirty == 1) physicsSceneUpdate(mainScene);
        physics(mainScene);

        // render update
        if(mainScene->dirty == 1) renderSceneUpdate(mainScene);
        // render() call done in winUpdate() callback

        // reset input
        inputReset();

        // reset dirt state
        sceneClean(mainScene);

        // render main window 
        if(!winUpdate(mainWin)) return 0;

        return 1;
}

int main() {
    // create main scene
    mainScene = sceneNew("Main Scene");
    
    // create main window
    mainWin = winNew(
        MAIN_WIDTH,
        MAIN_HEIGHT,
        "Main",
        renderCallbackMake(mainScene),
        NULL,
        1
    );
    if(!mainWin) {
        eventLog(ERROR, GUI, winError());
        eventLog(FATAL, GUI, "Couldn't create main window");
        sceneFree(mainScene);
        return 1;
    }

    // attach input listeners
    inputAttach(mainWin->gl);

    // create editor windows
    editorWindowsCreate(mainScene);
    if(!hierarchyWin || !inspectorWin) {
        eventLog(ERROR, GUI, winError());
        eventLog(FATAL, GUI, "Couldn't create editor windows"); 
        sceneFree(mainScene);
        cleanup();
        return 1;
    }
    centerWindows(hierarchyWin, mainWin, inspectorWin);
    
    // init default scene
    defaultSceneInit(mainScene);
    
    // enter main loop
    while(mainLoop());

    // free main scene
    sceneFree(mainScene);

    // free all data
    cleanup();
}
