#include "exception/exception.h"
#include "data/data.h"
#include "input/input.h"
#include "physics/physics.h"
#include "render/render.h"
#include "script/script.h"
#include "scene/scene.h"
#include "editor/editor.h"
#include "../lib/window/window.h"
#include "time/time.h"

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
    freeTables();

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
            birthScene(mainScene);
            scripts(mainScene, START_HOOK, 0.0f); // null delta
        }

        // script update
        if(mainScene->dirty == 1) updateScriptScene(mainScene);
        scripts(mainScene, UPDATE_HOOK, deltaTime());

        // physics update
        if(mainScene->dirty == 1) updatePhysicsScene(mainScene);
        physics(mainScene);

        // render update
        if(mainScene->dirty == 1) updateRenderScene(mainScene);
        // render() call done in winUpdate() callback

        // reset input
        inputReset();

        // reset dirt state
        cleanScene(mainScene);

        // render main window 
        if(!winUpdate(mainWin)) return 0;

        return 1;
}

int main() {
    // create main scene
    mainScene = newScene("Main Scene");
    
    // create main window
    mainWin = winNew(
        MAIN_WIDTH,
        MAIN_HEIGHT,
        "Main",
        makeRenderCallback(mainScene),
        NULL,
        1
    );
    if(!mainWin) {
        logEvent(ERROR, GUI, winError());
        logEvent(FATAL, GUI, "Couldn't create main window");
        freeScene(mainScene);
        return 1;
    }

    // attach input listeners
    attachInput(mainWin->gl);

    // create editor windows
    createEditorWindows(mainScene);
    if(!hierarchyWin || !inspectorWin) {
        logEvent(ERROR, GUI, winError());
        logEvent(FATAL, GUI, "Couldn't create editor windows"); 
        freeScene(mainScene);
        cleanup();
        return 1;
    }
    centerWindows(hierarchyWin, mainWin, inspectorWin);
    
    // init default scene
    initDefaultScene(mainScene);
    
    // enter main loop
    while(mainLoop());

    // free main scene
    freeScene(mainScene);

    // free all data
    cleanup();
}
