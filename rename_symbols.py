#!/usr/bin/env python3
"""Rename C symbols in src/ to follow the `itemJob` (camelCase) convention.

Usage:
    python3 rename_symbols.py           # dry-run: show summary of changes
    python3 rename_symbols.py --diff    # dry-run: show unified diff
    python3 rename_symbols.py --apply   # apply changes in-place to src/
"""

import argparse
import difflib
import glob
import re
import sys
from pathlib import Path

# Mapping of old_name -> new_name (single-pass replacement, so no chaining).
RENAMES = {
    # arena
    "newArena": "arenaNew",
    "resetArena": "arenaReset",
    "freeArena": "arenaFree",

    # data
    "printTable": "dataTablePrint",
    "importData": "dataImport",
    "freeData": "dataFree",
    "freeTable": "dataTableFree",
    "freeTables": "dataTablesFree",

    # mesh
    "getMeshSubmesh": "meshSubmeshGet",
    "getMeshSurface": "meshSurfaceGet",

    # shader
    "resetTexUnit": "texUnitReset",
    "sendUniform": "uniformSend",
    "splitShaderPath": "shaderPathSplit",

    # editor
    "createEditorWindows": "editorWindowsCreate",
    "makeSceneCallback": "sceneCallbackMake",
    "makeEntityCallback": "entityCallbackMake",
    "changeEntityCallback": "entityCallbackChange",
    "getEntityCallback": "entityCallbackGet",
    "makeDataselCallback": "dataselCallbackMake",
    "makeShaderselCallback": "shaderselCallbackMake",
    "makePathselCallback": "pathselCallbackMake",

    # exception
    "setVerbose": "verboseSet",
    "logEvent": "eventLog",

    # gizmo
    "drawGizmos": "gizmosDraw",
    "freeGizmo": "gizmoFree",
    "newGizmo": "gizmoNew",
    "drawCubeGizmo": "cubeGizmoDraw",

    # input
    "attachInput": "inputAttach",

    # math
    "makeMat2": "matMake2",
    "makeMat3": "matMake3",
    "makeMat4": "matMake4",
    "makeMat": "matMake",

    # parse
    "slurpBuffer": "bufferSlurp",
    "slurpBufferPreprocess": "bufferSlurpPreprocess",
    "eatWhitespace": "whitespaceEat",
    "readString": "stringRead",

    # collision
    "addCollisionEvent": "collisionEventAdd",
    "pollCollisionEvent": "collisionEventPoll",
    "resetCollisionEvents": "collisionEventsReset",
    "freeCollisionEvents": "collisionEventsFree",
    "updateCollisionManifolds": "collisionManifoldsUpdate",
    "doEntityCollision": "entityCollisionDo",
    "precomputeEntityCollision": "entityCollisionPrecompute",

    # integration
    "computeInertiaTensor": "inertiaTensorCompute",
    "applyGravity": "gravityApply",
    "doVelocityIntegration": "velocityIntegrationDo",
    "doResolveCollisions": "collisionsResolve",
    "doPositionIntegration": "positionIntegrationDo",
    "precomputeEntityIntegration": "entityIntegrationPrecompute",

    # physics
    "newPhysicsScene": "physicsSceneNew",
    "updatePhysicsScene": "physicsSceneUpdate",
    "resetPhysicsScene": "physicsSceneReset",
    "freePhysicsScene": "physicsSceneFree",
    "printPhysicsScene": "physicsScenePrint",

    # render
    "makeRenderCallback": "renderCallbackMake",
    "getCameraFov": "cameraFovGet",
    "getCameraExposure": "cameraExposureGet",
    "newRenderScene": "renderSceneNew",
    "updateRenderScene": "renderSceneUpdate",
    "resetRenderScene": "renderSceneReset",
    "freeRenderScene": "renderSceneFree",
    "printRenderScene": "renderScenePrint",

    # entity & fields
    "readField": "fieldRead",
    "writeField": "fieldWrite",
    "printField": "fieldPrint",
    "fieldGui": "fieldRowGui",
    "guiField": "fieldGui",
    "getFieldValue": "fieldValueGet",
    "setFieldValue": "fieldValueSet",
    "printEntity": "entityPrint",
    "newEntity": "entityNew",
    "newGeneralEntity": "generalEntityNew",
    "newRenderableEntity": "renderableEntityNew",
    "newPhysicalEntity": "physicalEntityNew",
    "newSunEntity": "sunEntityNew",
    "newCameraEntity": "cameraEntityNew",
    "importObjEntity": "objEntityImport",
    "freeEntity": "entityFree",
    "freeEntityChildren": "entityChildrenFree",
    "appendField": "fieldAppend",
    "removeField": "fieldRemove",
    "getField": "fieldGet",
    "appendChild": "childAppend",
    "removeChild": "childRemove",
    "moveChild": "childMove",

    # scene
    "newScene": "sceneNew",
    "dirtScene": "sceneDirt",
    "cleanScene": "sceneClean",
    "initDefaultScene": "defaultSceneInit",
    "resetScene": "sceneReset",
    "birthScene": "sceneBirth",
    "freeScene": "sceneFree",
    "getScIter": "scIterGet",

    # script
    "newScriptScene": "scriptSceneNew",
    "updateScriptScene": "scriptSceneUpdate",
    "resetScriptScene": "scriptSceneReset",
    "freeScriptScene": "scriptSceneFree",
    "printScriptScene": "scriptScenePrint",

    # lisp
    "newFrame": "frameNew",
    "freeFrame": "frameFree",
    "queryFrame": "frameQuery",
    "addToFrame": "frameAdd",
    "pushFrame": "framePush",
    "popFrame": "framePop",
    "queryEnvironment": "environmentQuery",
    "initEnvironment": "environmentInit",
    "freeEnvironment": "environmentFree",
    "getScriptContext": "scriptContextGet",
    "freeScriptContext": "scriptContextFree",
    "printValue": "valuePrint",
    "prettyPrintValue": "valuePrettyPrint",
    "printEnvironment": "environmentPrint",
    "rewindScript": "scriptRewind",
    "evaluateScript": "scriptEvaluate",
    "evaluateFuncFromScript": "scriptEvaluateFunc",
    "makeSymbol": "symbolMake",
    "makeSymbolN": "symbolMakeN",
    "makeNumber": "numberMake",
    "makeBool": "boolMake",
    "makeString": "stringMake",
    "makeCons": "consMake",
    "makeFunction": "functionMake",
    "makeNative": "nativeMake",
    "makeNil": "nilMake",
    "makeCustom": "customMake",
    "makeBegin": "beginMake",
    "applyFunction": "functionApply",
    "evaluateSymbol": "symbolEvaluate",
    "evaluateNumber": "numberEvaluate",
    "evaluateBool": "boolEvaluate",
    "evaluateString": "stringEvaluate",
    "evaluateList": "listEvaluate",
    "evaluateFunction": "functionEvaluate",
    "evaluateNative": "nativeEvaluate",
    "evaluateNil": "nilEvaluate",
    "evaluateValue": "valueEvaluate",

    # serial
    "serializeEntityFile": "entityFileSerialize",
    "deserializeEntityFile": "entityFileDeserialize",
    "serializeSceneFile": "sceneFileSerialize",
    "deserializeSceneFile": "sceneFileDeserialize",
    "getEntityPath": "entityPathGet",
    "getScenePath": "scenePathGet",

    # spatial
    "emptyBounds": "boundsEmpty",
    "areEmptyBounds": "boundsAreEmpty",
    "addDirtEvent": "dirtEventAdd",
    "pollDirtEvent": "dirtEventPoll",
    "swapDirtEvents": "dirtEventsSwap",
    "resetDirtEvents": "dirtEventsReset",
    "freeDirtEvents": "dirtEventsFree",
    "newSpatialIndex": "spatialIndexNew",
    "updateSpatialIndex": "spatialIndexUpdate",
    "resetSpatialIndex": "spatialIndexReset",
    "freeSpatialIndex": "spatialIndexFree",
    "printSpatialIndex": "spatialIndexPrint",
}

# Match C comments, string/char literals, or identifiers (including macro ## joins).
TOKEN_RE = re.compile(
    r"//[^\n]*"
    r"|/\*[\s\S]*?\*/"
    r'|"(?:\\.|[^"\\])*"'
    r"|'(?:\\.|[^'\\])*'"
    r"|\b(" + "|".join(re.escape(k) for k in sorted(RENAMES, key=len, reverse=True)) + r")\b"
)


def transform_source(text: str) -> tuple[str, int]:
    count = 0

    def repl(match: re.Match) -> str:
        nonlocal count
        ident = match.group(1)
        if ident is None:
            return match.group(0)
        count += 1
        return RENAMES[ident]

    return TOKEN_RE.sub(repl, text), count


def main() -> int:
    parser = argparse.ArgumentParser(description="Rename C symbols in src/ to itemJob convention.")
    parser.add_argument("--apply", action="store_true", help="Write changes to disk.")
    parser.add_argument("--diff", action="store_true", help="Print unified diff (dry-run).")
    args = parser.parse_args()

    files = sorted(glob.glob("src/**/*.[ch]", recursive=True))
    total_replacements = 0
    changed_files = 0

    for path_str in files:
        path = Path(path_str)
        original = path.read_text(encoding="utf-8")
        updated, n = transform_source(original)
        if n == 0 or updated == original:
            continue

        changed_files += 1
        total_replacements += n

        if args.diff:
            diff = difflib.unified_diff(
                original.splitlines(keepends=True),
                updated.splitlines(keepends=True),
                fromfile=path_str,
                tofile=path_str,
            )
            sys.stdout.writelines(diff)
        else:
            print(f"{path_str}: {n} replacement(s)")

        if args.apply:
            path.write_text(updated, encoding="utf-8")

    mode = "Applied" if args.apply else "Dry-run"
    print(f"\n{mode}: {total_replacements} replacement(s) across {changed_files} file(s).")
    if not args.apply:
        print("Run with --diff to inspect changes or --apply to write them.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
