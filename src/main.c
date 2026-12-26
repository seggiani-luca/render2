#include "argument/argument.h"   // command line arguments 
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
#include <stdio.h>               // printf

// program version
#define VERSION "0.0"

// program build date and time
#ifndef BUILD_DATE
#define BUILD_DATE "//" 
#endif
#ifndef BUILD_TIME
#define BUILD_TIME "//" 
#endif

// -- windows

// main engine window
window* mainWin = NULL;

// entity hierarchy
window* hierarchyWin = NULL;

// entity inspector
window* inspectorWin = NULL;

// -- state

// main game scene
scene* mainScene;

// physics step 
static double physicsTime = 0.0;

// is this the editor?
static int editor = 0;

// is this static?
static int staticMode = 0;

// -- main

// main game loop
int mainLoop() {
        // run editor
    	if(editor) {
			if(!winUpdate(hierarchyWin)) return 0;
			if(!winUpdate(inspectorWin)) return 0;
		}   

        // rebirth scene if necessary
        if(mainScene->reborn) {
            sceneBirth(mainScene);
            scripts(mainScene, START_HOOK, 0.0f); // null delta
        }

        // script update
        if(mainScene->dirty == 1) scriptSceneUpdate(mainScene);
        scripts(mainScene, UPDATE_HOOK, deltaTime());

        // physics update, catch up at fixed time step
		if(!staticMode) {
			while(physicsTime < absTime()) {
				if(mainScene->dirty == 1) physicsSceneUpdate(mainScene);
				physics(mainScene);

				physicsTime += PHYSICS_TIME_STEP;
			}
		}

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

int main(int argc, char* argv[]) {
	// greet
	printf("Launching render2 version %s ...\n", VERSION);

	// get global arguments
	globalArgGet(argc, argv);

	// help requested, print possible command line arguments and quit
	if(globalArgPresent("help")) {
		globalArgPrint();

		return 0;
	}

	// GL test requested, open test window and close
	if(globalArgPresent("test_gl")) {
		mainWin = winNew(
			MAIN_WIDTH,
			MAIN_HEIGHT,
			"Test",
			renderCallbackMake(NULL),
			NULL,
			1
		);
    	winFree(mainWin);

		return 0;
	}

	// version requested, print it
	if(globalArgPresent("version")) {
		printf("Build date: %s\n", BUILD_DATE);
		printf("Build time: %s\n", BUILD_TIME);
		printf("2026 - Luca Seggiani\n");
		
		return 0;
	}

	// read argument flags 
	editor = globalArgPresent("editor");
	staticMode = globalArgPresent("static");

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
    	goto sceneCleanup;
    }

    // attach input listeners
    inputAttach(mainWin->gl);

    // create editor windows
   	if(editor) {
		editorWindowsCreate(mainScene);
		if(!hierarchyWin || !inspectorWin) {
			eventLog(ERROR, GUI, winError());
			eventLog(FATAL, GUI, "Couldn't create editor windows");
			goto windowCleanup;
		}
		centerWindows(hierarchyWin, mainWin, inspectorWin);
	}

	// get required scene
	if(globalArgPresent("scene") && *globalArgString("scene")) {
		// load scene if needed
        const char* path = scenePathGet(globalArgString("scene"));
		sceneFileDeserialize(mainScene, path);
	} else {	
		// otherwise init default scene
		defaultSceneInit(mainScene);
	}
    
    // enter main loop
    while(mainLoop());

windowCleanup:
	// free main scene
    sceneFree(mainScene);
	
	// free windows
    winFree(inspectorWin);
    winFree(hierarchyWin);
    winFree(mainWin);
	 
	// free data tables
    dataTablesFree();
    
	return 1;

sceneCleanup: 
    // free windows
    winFree(inspectorWin);
    winFree(hierarchyWin);
    winFree(mainWin);
	
	// free data tables
    dataTablesFree();
	
	return 1;
}
