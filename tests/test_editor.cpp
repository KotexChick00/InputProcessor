// Headless test program for the logic of the Editor (Editor/): the parts that don't need a window or OpenGL.
//
// Covers: HistoryStack, ComponentRecorders, ControllerRecord, SceneHistory, AnimationEditing, TrackTargets, AnimatorGraphLayout, AnimatorSelection, MeshPrimitives, NodePresets, NodeBounds, ModelImport (File > Open Model), FrameStatistics, ViewportPicker, TransformGizmo (hover and drag math), SelectionBoundsGizmo,
// LightGizmo, TextureLibrary, the textures a model import reports, ModelExport (File > Export Scene), and the editor tools working on a model imported as a Node tree.
// The panels and the window (wx) are checked by running the Editor.
//
// Usage:
//   test_editor            run every test
//   test_editor <filter>   run only tests whose name contains <filter> (e.g. "Gizmo")
//
// The tests are in tests/editor/, one file per subject; this file only runs them.

#include "ExitOnFailure.hpp"
#include "editor/EditorTests.hpp"

int main(int argc, char** argv)
{
    ExitOnFailure();
    return RunTests(
        {GetHistoryStackTests,
         GetComponentRecordersTests,
         GetControllerRecordTests,
         GetSceneHistoryTests,
         GetSceneHistoryAnimationTests,
         GetScenePrimitivesTests,
         GetAnimationTests,
         GetViewportTests,
         GetGizmoTests,
         GetTextureTests,
         GetModelImportTests,
         GetModelExportTests,
         GetModelExportSkinTests},
        argc,
        argv
    );
}
