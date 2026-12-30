import bpy


# prints a message everywhere that may be needed
def message(text, level="INFO"):
    print(f"[render2] {text}")

    if bpy.context.workspace:
        bpy.context.workspace.status_text_set(text)

    # optional operator report
    if bpy.context.active_operator:
        bpy.context.active_operator.report({level}, text)
