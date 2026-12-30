import bpy
from pathlib import Path

from . import material
from . import scene
from . import message

# addon information
bl_info = {
    "name": "brender2",
    "author": "Luca Seggiani",
    "version": (0, 1, 0),
    "blender": (4, 0, 0),
    "location": "View3D > Sidebar > render2",
    "description": "Integration tools for the render2 engine",
    "category": "3D View",
}

# reconstruct render2 path
RENDER2_DIR = Path(__file__).resolve().parents[2]


# main addon panel
class BRENDER2_PT_main(bpy.types.Panel):
    bl_label = "brender2"
    bl_idname = "BRENDER2_PT_main"
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "brender2"

    def draw(self, context):
        layout = self.layout

        layout.label(text="Materials")
        layout.operator("brender2.import_materials")

        layout.label(text="Scenes")
        layout.operator("brender2.load_scene")
        layout.operator("brender2.save_scene")


# material selector area
class BRENDER2_OT_import_materials(bpy.types.Operator):
    bl_idname = "brender2.import_materials"
    bl_label = "Import materials"
    bl_description = "Generate Blender material assets from render2 materials"

    def execute(self, context):
        message.message("Importing render2 materials ...")
        material.import_materials(RENDER2_DIR)
        return {"FINISHED"}


# load scene
class BRENDER2_OT_load_scene(bpy.types.Operator):
    bl_idname = "brender2.load_scene"
    bl_label = "Load scene"
    bl_description = "Load render2 scene"

    directory: bpy.props.StringProperty(
        name="Directory",
        subtype="DIR_PATH",
    )

    def execute(self, context):
        message.message("Loading render2 scene ...")
        scene.load_scene(self.directory)
        return {"FINISHED"}

    def invoke(self, context, event):
        context.window_manager.fileselect_add(self)
        return {"RUNNING_MODAL"}


# save scene
class BRENDER2_OT_save_scene(bpy.types.Operator):
    bl_idname = "brender2.save_scene"
    bl_label = "Save scene"
    bl_description = "Save render2 scene"

    directory: bpy.props.StringProperty(
        name="Directory",
        subtype="DIR_PATH",
    )

    def execute(self, context):
        message.message("Saving render2 scene ...")
        scene.save_scene(self.directory, RENDER2_DIR)
        return {"FINISHED"}

    def invoke(self, context, event):
        context.window_manager.fileselect_add(self)
        return {"RUNNING_MODAL"}


classes = (
    BRENDER2_PT_main,
    BRENDER2_OT_import_materials,
    BRENDER2_OT_load_scene,
    BRENDER2_OT_save_scene,
)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)


def unregister():
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)


if __name__ == "__main__":
    register()
