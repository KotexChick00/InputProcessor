// Headless test program for the logic of the Editor (Editor/): the parts that don't need a window or OpenGL.
//
// Covers: HistoryStack, ComponentRecorders, ControllerRecord, SceneHistory, AnimationEditing, TrackTargets, AnimatorGraphLayout, AnimatorSelection, MeshPrimitives, NodePresets, NodeBounds, ModelImport (File > Open Model), FrameStatistics, ViewportPicker, TransformGizmo (hover and drag math), SelectionBoundsGizmo,
// LightGizmo, TextureLibrary, the textures a model import reports, ModelExport (File > Export Scene), and the editor tools working on a model imported as a Node tree.
// The panels and the window (wx) are checked by running the Editor.
//
// Usage:
//   test_editor            run every test
//   test_editor <filter>   run only tests whose name contains <filter> (e.g. "Gizmo")

#ifdef NDEBUG
    #undef NDEBUG
#endif

#include "ExitOnFailure.hpp"
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/Animation/AnimatorGraphLayout.hpp>
#include <Editor/Animation/AnimatorSelection.hpp>
#include <Editor/Animation/TrackTargets.hpp>
#include <Systems/Animation/AnimationSystem.hpp>
#include <Systems/Animation/StateMachine/AnimatorTransition.hpp>
#include <Editor/Assets/TextureLibrary.hpp>
#include <Editor/Gizmo/LightGizmo.hpp>
#include <Editor/Gizmo/SelectionBoundsGizmo.hpp>
#include <Editor/Gizmo/TransformGizmo.hpp>
#include <Editor/History/ComponentRecorders.hpp>
#include <Editor/History/ControllerRecord.hpp>
#include <Editor/History/HistoryStack.hpp>
#include <Editor/History/SceneHistory.hpp>
#include <Editor/Inspectors/DisplayColor.hpp>
#include <Editor/Scene/MeshPrimitives.hpp>
#include <Editor/Scene/ModelExport.hpp>
#include <Editor/Scene/ModelImport.hpp>
#include <Editor/Scene/NodeBounds.hpp>
#include <Editor/Scene/NodePresets.hpp>
#include <Editor/Viewport/FrameStatistics.hpp>
#include <Editor/Viewport/ViewportPicker.hpp>
#include <ECS/ComponentManager.hpp>
#include <ECS/ECS.hpp>
#include <ECS/EntityManager.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSceneImporter.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <string_view>
#include <thread>
#include <vector>

using namespace CoreEngine;
using namespace Editor;

#ifndef TEST_ASSET_DIR
#define TEST_ASSET_DIR "tests/assets"
#endif

// -----------------------------------------------------------------------------
// Minimal test harness
// -----------------------------------------------------------------------------

static int sChecks = 0;
static int sFailures = 0;

#define CHECK(expr)                                                                         \
    do                                                                                      \
    {                                                                                       \
        ++sChecks;                                                                          \
        if (!(expr))                                                                        \
        {                                                                                   \
            ++sFailures;                                                                    \
            std::cerr << "    FAILED: " #expr " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
        }                                                                                   \
    } while (0)

static bool NearlyEqual(float a, float b, float epsilon = 1e-3f)
{
    return std::fabs(a - b) <= epsilon;
}

static bool NearlyEqual(const glm::vec3& a, const glm::vec3& b, float epsilon = 1e-3f)
{
    return glm::length(a - b) <= epsilon;
}

// Same rotation, component by component (a quaternion and its negative are the same rotation). Not by the dot product,
// which is all but flat for close rotations: above 0.9999 are rotations up to 1.6 degrees apart.
static bool SameRotation(const glm::quat& a, const glm::quat& b)
{
    const float sign = glm::dot(a, b) < 0.0f ? -1.0f : 1.0f;
    const glm::vec4 difference(a.x - sign * b.x, a.y - sign * b.y, a.z - sign * b.z, a.w - sign * b.w);
    return glm::all(glm::lessThan(glm::abs(difference), glm::vec4(1e-4f)));
}

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

// A camera node looking from position at target.
static Node* MakeCamera(Node& root, const glm::vec3& position, const glm::vec3& target, float aspectRatio)
{
    Node* node = root.CreateChild("Camera");
    TransformComponent* transform = node->AddComponent<TransformComponent>();
    transform->SetPosition(position);
    transform->LookAt(target);
    CameraComponent* camera = node->AddComponent<CameraComponent>();
    camera->SetPerspective(glm::radians(60.0f), 0.1f, 200.0f);
    camera->SetAspectRatio(aspectRatio);
    return node;
}

static Node* MakeCube(Node& parent, const std::string& name, const glm::vec3& position)
{
    Node* node = parent.CreateChild(name);
    NodePresets::Apply(*node, NodePreset::Cube);
    node->GetComponent<TransformComponent>()->SetPosition(position);
    return node;
}

// The MeshComponents of the editor's own actors (gizmos): the ones that don't belong to a Node.
static std::vector<MeshComponent*> GetEditorMeshes()
{
    std::vector<MeshComponent*> result;
    for (MeshComponent& mesh : ECS::ComponentManager::GetInstance().GetAllComponents<MeshComponent>())
    {
        if (Node::FromEntity(mesh.GetOwner()) == nullptr)
        {
            result.push_back(&mesh);
        }
    }
    return result;
}

static size_t CountEnabledEditorMeshes()
{
    size_t count = 0;
    for (const MeshComponent* mesh : GetEditorMeshes())
    {
        count += mesh->IsEnabled() ? 1 : 0;
    }
    return count;
}

static glm::vec2 ToScreen(const CameraComponent& camera, const glm::vec3& point, const glm::vec2& viewport)
{
    glm::vec2 screen(-1.0f);
    CHECK(ViewportPicker::WorldToScreen(camera, point, viewport, screen));
    return screen;
}

// World positions of the mesh of a node.
static std::vector<glm::vec3> GetWorldPositions(const Node& node)
{
    std::vector<glm::vec3> result;
    const MeshComponent* mesh = node.GetComponent<MeshComponent>();
    const TransformComponent* transform = node.GetComponent<TransformComponent>();
    if (mesh == nullptr || transform == nullptr)
    {
        return result;
    }
    for (const glm::vec3& position : mesh->GetMeshData().Positions)
    {
        result.push_back(glm::vec3(transform->GetModelMatrix() * glm::vec4(position, 1.0f)));
    }
    return result;
}

// -----------------------------------------------------------------------------
// MeshPrimitives
// -----------------------------------------------------------------------------

static void CheckPrimitive(PrimitiveShape shape, const glm::vec3& expectedMin, const glm::vec3& expectedMax, bool closedSolid)
{
    const MeshData mesh = MeshPrimitives::Make(shape);
    const size_t vertexCount = mesh.GetVertexCount();
    CHECK(GetPrimitiveShapeName(shape) != nullptr && std::string_view(GetPrimitiveShapeName(shape)) != "Unknown");
    CHECK(mesh.IsValid() && vertexCount > 0);
    CHECK(mesh.Normals.size() == vertexCount && mesh.TextureCoordinates.size() == vertexCount && mesh.Colors.size() == vertexCount);
    CHECK(!mesh.Indices.empty() && mesh.Indices.size() % 3 == 0);

    glm::vec3 minimum(std::numeric_limits<float>::max());
    glm::vec3 maximum(std::numeric_limits<float>::lowest());
    for (const glm::vec3& position : mesh.Positions)
    {
        minimum = glm::min(minimum, position);
        maximum = glm::max(maximum, position);
    }
    CHECK(NearlyEqual(minimum, expectedMin) && NearlyEqual(maximum, expectedMax));

    int badNormals = 0;
    for (const glm::vec3& normal : mesh.Normals)
    {
        badNormals += NearlyEqual(glm::length(normal), 1.0f) ? 0 : 1;
    }
    CHECK(badNormals == 0);

    // Counter-clockwise seen from outside: the face normal points away from the center (solids) or up (plane),
    // and agrees with the vertex normals.
    int wrongWinding = 0;
    int wrongNormals = 0;
    for (size_t i = 0; i + 2 < mesh.Indices.size(); i += 3)
    {
        const unsigned int ia = mesh.Indices[i];
        const unsigned int ib = mesh.Indices[i + 1];
        const unsigned int ic = mesh.Indices[i + 2];
        const glm::vec3 faceNormal = glm::cross(mesh.Positions[ib] - mesh.Positions[ia], mesh.Positions[ic] - mesh.Positions[ia]);
        if (glm::length(faceNormal) < 1e-6f)
        {
            // Degenerate triangle at a pole of the sphere: its area is float noise (sin(pi) isn't exactly 0), so its
            // direction means nothing. The smallest real triangle is about 1e-3.
            continue;
        }
        const glm::vec3 centroid = (mesh.Positions[ia] + mesh.Positions[ib] + mesh.Positions[ic]) / 3.0f;
        if (closedSolid ? glm::dot(faceNormal, centroid) < -1e-6f : glm::dot(glm::normalize(faceNormal), glm::vec3(0, 1, 0)) < 0.99f)
        {
            ++wrongWinding;
        }
        for (unsigned int index : {ia, ib, ic})
        {
            wrongNormals += glm::dot(glm::normalize(faceNormal), mesh.Normals[index]) > 0.0f ? 0 : 1;
        }
    }
    CHECK(wrongWinding == 0);
    CHECK(wrongNormals == 0);
}

// Writes down what it is asked.
class LoggedStep : public Editor::IHistoryStep
{
public:
    LoggedStep(std::string name, std::vector<std::string>& log)
        : mName(std::move(name))
        , mLog(&log)
    { }

    void Undo() override { mLog->push_back("undo " + mName); }
    void Redo() override { mLog->push_back("redo " + mName); }

private:
    std::string mName;
    std::vector<std::string>* mLog;
};

// A stack whose steps write into Log.
struct LoggedHistory
{
    HistoryStack Stack;
    std::vector<std::string> Log;

    void Push(const std::string& name, const std::string& mergeKey = "", float time = 0.0f)
    {
        Stack.Push(std::make_unique<LoggedStep>(name, Log), {name, mergeKey, time});
    }

    // What the steps were asked since the last call.
    std::vector<std::string> TakeLog() { return std::exchange(Log, {}); }
};

static void TestHistoryStackOrder()
{
    using Log = std::vector<std::string>;
    LoggedHistory history;
    CHECK(!history.Stack.Undo() && !history.Stack.Redo());
    CHECK(history.Stack.GetUndoName().empty() && history.Stack.GetRedoName().empty());

    history.Push("A");
    history.Push("B");
    CHECK(history.TakeLog().empty()); // Both are done already
    CHECK(history.Stack.GetUndoName() == "B" && history.Stack.GetRedoName().empty());
    CHECK(history.Stack.Undo() && history.Stack.GetUndoName() == "A" && history.Stack.GetRedoName() == "B");
    CHECK(history.Stack.Undo() && history.Stack.GetUndoName().empty() && history.Stack.GetRedoName() == "A");
    CHECK(!history.Stack.Undo());
    CHECK(history.TakeLog() == Log({"undo B", "undo A"}));
    CHECK(history.Stack.Redo() && history.Stack.Redo() && !history.Stack.Redo());
    CHECK(history.TakeLog() == Log({"redo A", "redo B"}));

    history.Stack.Clear();
    CHECK(!history.Stack.Undo() && !history.Stack.Redo() && history.TakeLog().empty());
}

static void TestHistoryStackNewEditDropsRedo()
{
    LoggedHistory history;
    history.Push("A");
    history.Push("B");
    CHECK(history.Stack.Undo() && history.Stack.Undo());
    history.Push("C");
    CHECK(history.Stack.GetRedoName().empty() && !history.Stack.Redo());
    history.TakeLog();
    CHECK(history.Stack.Undo() && !history.Stack.Undo());
    CHECK(history.TakeLog() == std::vector<std::string>({"undo C"}));
}

// Holding the arrow of a number field is one step, not fifty.
static void TestHistoryStackMerge()
{
    using Log = std::vector<std::string>;
    {
        // The window counts from the last push, not from the first one
        LoggedHistory history;
        history.Push("1", "length", 0.0f);
        history.Push("2", "length", 0.9f);
        history.Push("3", "length", 1.8f);
        CHECK(history.Stack.GetUndoName() == "1");
        CHECK(history.Stack.Undo() && !history.Stack.Undo());
        CHECK(history.TakeLog() == Log({"undo 3", "undo 2", "undo 1"}));
        CHECK(history.Stack.Redo() && !history.Stack.Redo());
        CHECK(history.TakeLog() == Log({"redo 1", "redo 2", "redo 3"}));

        // Undone and made again it is over: what follows is another edit
        history.Push("4", "length", 1.9f);
        CHECK(history.Stack.Undo() && history.TakeLog() == Log({"undo 4"}));
    }
    // Too late, another field, no key
    const auto countSteps = [](const std::string& firstKey, const std::string& secondKey, float secondTime) {
        LoggedHistory history;
        history.Push("1", firstKey, 5.0f);
        history.Push("2", secondKey, secondTime);
        size_t steps = 0;
        while (history.Stack.Undo())
        {
            ++steps;
        }
        return steps;
    };
    CHECK(countSteps("length", "length", 5.5f) == 1);
    CHECK(countSteps("length", "length", 6.1f) == 2);
    CHECK(countSteps("length", "speed", 5.5f) == 2);
    CHECK(countSteps("", "", 5.0f) == 2);
}

// Merged into the exported state, the later edit could not be undone without leaving it.
static void TestHistoryStackMergeKeepsSavedState()
{
    LoggedHistory history;
    history.Push("1", "length", 0.0f);
    history.Stack.MarkSaved();
    history.Push("2", "length", 0.1f);
    CHECK(!history.Stack.IsClean());
    CHECK(history.Stack.Undo() && history.Stack.IsClean());
    CHECK(history.TakeLog() == std::vector<std::string>({"undo 2"}));
}

static void TestHistoryStackClean()
{
    {
        LoggedHistory history;
        CHECK(history.Stack.IsClean());
        history.Push("A");
        CHECK(!history.Stack.IsClean());
        CHECK(history.Stack.Undo() && history.Stack.IsClean());
        CHECK(history.Stack.Redo() && !history.Stack.IsClean());
    }
    {
        // Exported after A: the state before it is in no file any more
        LoggedHistory history;
        history.Push("A");
        history.Stack.MarkSaved();
        CHECK(history.Stack.IsClean());
        history.Push("B");
        CHECK(!history.Stack.IsClean());
        CHECK(history.Stack.Undo() && history.Stack.IsClean());
        CHECK(history.Stack.Undo() && !history.Stack.IsClean());
        CHECK(history.Stack.Redo() && history.Stack.IsClean());

        // Another edit instead of A: the exported state can't be reached again
        CHECK(history.Stack.Undo());
        history.Push("C");
        CHECK(!history.Stack.IsClean());
        CHECK(history.Stack.Undo() && !history.Stack.IsClean() && !history.Stack.Undo());
        CHECK(history.Stack.Redo() && !history.Stack.IsClean() && !history.Stack.Redo());
    }
    {
        // A model opened in a new scene: both are clean
        LoggedHistory history;
        history.Push("Open");
        history.Stack.MarkClean();
        CHECK(history.Stack.IsClean());
        CHECK(history.Stack.Undo() && history.Stack.IsClean());
    }
    {
        LoggedHistory history;
        history.Push("A");
        history.Stack.Clear(); // A new scene
        CHECK(history.Stack.IsClean());
    }
    {
        // Something else was written over the file
        LoggedHistory history;
        history.Push("Open");
        history.Stack.MarkClean();
        history.Push("A");
        history.Stack.MarkUnsaved();
        CHECK(history.Stack.Undo() && !history.Stack.IsClean());
        CHECK(history.Stack.Undo() && !history.Stack.IsClean());
        history.Stack.MarkSaved();
        CHECK(history.Stack.IsClean());
    }
}

static void TestHistoryStackLimit()
{
    LoggedHistory history;
    for (size_t i = 0; i <= HistoryStack::MaxSteps; ++i)
    {
        history.Push(std::to_string(i));
    }
    size_t undone = 0;
    while (history.Stack.Undo())
    {
        ++undone;
    }
    CHECK(undone == HistoryStack::MaxSteps && history.Log.back() == "undo 1"); // The oldest one, 0, is gone
    CHECK(!history.Stack.IsClean());                                           // With it the way back to the new scene
    CHECK(history.Stack.GetRedoName() == "1");
}

// A borrowed pointer of a component (a texture, a shader...): the tests only compare it.
template <typename T>
static T* GetPlaceholder()
{
    static int sPlace = 0;
    return reinterpret_cast<T*>(&sPlace);
}

// Checks the recorder of T. Every edit sets one field to a value that neither a new component nor the start has, so a
// field the recorder doesn't read or doesn't write fails here.
template <typename T>
static void CheckRecorder(
    const char* name, const std::vector<std::function<void(T&)>>& edits, const std::function<void(T&)>& start = {}
)
{
    const int failuresBefore = sFailures;
    const IComponentRecorder* recorder = ComponentRecorders::Find(name);
    CHECK(recorder != nullptr);
    if (recorder == nullptr)
    {
        std::cerr << "    no recorder called " << name << "\n";
        return;
    }
    CHECK(std::string(recorder->GetName()) == name);

    const Unique<Node> node = Node::Create();
    CHECK(recorder->Capture(*node) == nullptr && recorder->Matches(*node, nullptr));
    T* component = node->AddComponent<T>();
    if (start)
    {
        start(*component);
    }
    const Shared<const IComponentRecord> before = recorder->Capture(*node);
    CHECK(before != nullptr && !recorder->Matches(*node, nullptr));
    for (const std::function<void(T&)>& edit : edits)
    {
        CHECK(recorder->Matches(*node, before.get()));
        edit(*component);
        CHECK(!recorder->Matches(*node, before.get()));
        recorder->Apply(*node, before.get());
        CHECK(node->GetComponent<T>() == component); // Not made anew
    }
    CHECK(recorder->Matches(*node, before.get()));

    for (const std::function<void(T&)>& edit : edits)
    {
        edit(*component);
    }
    component->Disable();
    const Shared<const IComponentRecord> after = recorder->Capture(*node);
    node->RemoveComponent<T>();
    CHECK(!recorder->Matches(*node, after.get()));
    recorder->Apply(*node, after.get());
    component = node->GetComponent<T>();
    CHECK(component != nullptr && !component->IsEnabled() && recorder->Matches(*node, after.get()));
    if (component != nullptr)
    {
        component->Enable();
        CHECK(!recorder->Matches(*node, after.get()));
    }

    if (sFailures != failuresBefore)
    {
        std::cerr << "    in the recorder of " << name << "\n";
    }
}

static MeshData MakeTriangle()
{
    MeshData data;
    data.Positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    return data;
}

static void TestComponentRecordersRoundTrip()
{
    const ColorRGBA color(0.1f, 0.2f, 0.3f, 0.4f);
    CheckRecorder<TransformComponent>(
        "Transform",
        {
            [](TransformComponent& transform) { transform.SetPosition({1, 2, 3}); },
            [](TransformComponent& transform) { transform.SetRotationEuler({0.1f, 0.2f, 0.3f}); },
            [](TransformComponent& transform) { transform.SetScale({2, 3, 4}); },
        }
    );
    CheckRecorder<MeshComponent>(
        "Mesh",
        {
            [](MeshComponent& mesh) { mesh.SetMeshData(MakeTriangle()); },
            [](MeshComponent& mesh) { mesh.SetSharedMeshData(mesh.ShareMeshData(), false); },
        }
    );
    CheckRecorder<MeshConfigComponent>(
        "Render States",
        {
            [](MeshConfigComponent& config) { config.DepthOptions.Operation = DepthOperation::ReadAndWrite; },
            [](MeshConfigComponent& config) { config.StencilOptions.ReferenceValue = 5; },
            [](MeshConfigComponent& config) { config.BlendOptions.Enabled = true; },
            [](MeshConfigComponent& config) { config.CullFaceOptions.CullFaceMode = CullFaceMode::Front; },
            [](MeshConfigComponent& config) { config.RenderOrder = -1; },
            [](MeshConfigComponent& config) { config.CastShadows = false; },
        }
    );
    CheckRecorder<DirectionalLightComponent>(
        "Directional Light",
        {
            [&](DirectionalLightComponent& light) { light.Color = color; },
            [](DirectionalLightComponent& light) { light.Intensity = 5; },
            [](DirectionalLightComponent& light) { light.CastShadows = true; },
            [](DirectionalLightComponent& light) { light.ShadowBias = 0.5f; },
        }
    );
    CheckRecorder<PointLightComponent>(
        "Point Light",
        {
            [&](PointLightComponent& light) { light.Color = color; },
            [](PointLightComponent& light) { light.Intensity = 5; },
            [](PointLightComponent& light) { light.Range = 6; },
            [](PointLightComponent& light) { light.CastShadows = true; },
            [](PointLightComponent& light) { light.ShadowBias = 0.5f; },
        }
    );
    CheckRecorder<SpotLightComponent>(
        "Spot Light",
        {
            [&](SpotLightComponent& light) { light.Color = color; },
            [](SpotLightComponent& light) { light.Intensity = 5; },
            [](SpotLightComponent& light) { light.Range = 6; },
            [](SpotLightComponent& light) { light.InnerConeAngle = 0.7f; },
            [](SpotLightComponent& light) { light.OuterConeAngle = 0.8f; },
            [](SpotLightComponent& light) { light.CastShadows = true; },
            [](SpotLightComponent& light) { light.ShadowBias = 0.5f; },
        }
    );
    CheckRecorder<CameraComponent>(
        "Camera",
        {
            [](CameraComponent& camera) { camera.SetPerspective(1, camera.GetNearClip(), camera.GetFarClip()); },
            [](CameraComponent& camera) { camera.SetPerspective(camera.GetFovY(), 0.5f, camera.GetFarClip()); },
            [](CameraComponent& camera) { camera.SetPerspective(camera.GetFovY(), camera.GetNearClip(), 50); },
            [](CameraComponent& camera) { camera.SetOrthographic(7, camera.GetNearClip(), camera.GetFarClip()); },
            [](CameraComponent& camera) { camera.SetExposure(2); },
            [](CameraComponent& camera) { camera.SetAspectRatioFromViewport(false); },
        }
    );
    CheckRecorder<SkyboxComponent>(
        "Skybox", {[](SkyboxComponent& skybox) { skybox.CubeMap = GetPlaceholder<ICubeMap>(); }}
    );
    CheckRecorder<AnimatorComponent>(
        "Animator",
        {
            [](AnimatorComponent& animator) { animator.SetController(std::make_shared<AnimatorController>()); },
            [](AnimatorComponent& animator) { animator.SetSpeed(3); },
            [](AnimatorComponent& animator) { animator.SetPlayOnStart(false); },
        }
    );
    CHECK(ComponentRecorders::GetAll().size() == 10); // These and the material
    CHECK(ComponentRecorders::Find("Transfor") == nullptr);
}

static void TestComponentRecordersMaterial()
{
    const ColorRGBA color(0.1f, 0.2f, 0.3f, 0.4f);
    using Edit = std::function<void(MeshMaterialComponent&)>;
    // Edits a field of the material when it is of that kind
    const auto phong = [](auto edit) {
        return Edit([edit](MeshMaterialComponent& material) {
            edit(*material.GetMaterialDataAs<PhongMaterialData>());
        });
    };
    const auto pbr = [](auto edit) {
        return Edit([edit](MeshMaterialComponent& material) { edit(*material.GetMaterialDataAs<PbrMaterialData>()); });
    };
    CheckRecorder<MeshMaterialComponent>(
        "Material",
        {
            [](MeshMaterialComponent& material) { material.SetShader(GetPlaceholder<IShader>()); },
            phong([&](PhongMaterialData& data) { data.Ambient = color; }),
            phong([&](PhongMaterialData& data) { data.Diffuse = color; }),
            phong([&](PhongMaterialData& data) { data.Specular = color; }),
            phong([](PhongMaterialData& data) { data.Shininess = 5; }),
            phong([](PhongMaterialData& data) { data.DiffuseTexture = GetPlaceholder<ITexture>(); }),
            phong([](PhongMaterialData& data) { data.SpecularTexture = GetPlaceholder<ITexture>(); }),
            phong([](PhongMaterialData& data) { data.AlphaCutoff = 0.5f; }),
            phong([](PhongMaterialData& data) { data.DoubleSided = true; }),
            phong([](PhongMaterialData& data) { data.UseVertexColor = true; }),
            phong([](PhongMaterialData& data) { data.NormalTexture = GetPlaceholder<ITexture>(); }),
            phong([](PhongMaterialData& data) { data.NormalScale = 0.5f; }),
        }
    );
    CheckRecorder<MeshMaterialComponent>(
        "Material",
        {
            pbr([&](PbrMaterialData& data) { data.BaseColor = color; }),
            pbr([](PbrMaterialData& data) { data.BaseColorTexture = GetPlaceholder<ITexture>(); }),
            pbr([](PbrMaterialData& data) { data.Metallic = 0.5f; }),
            pbr([](PbrMaterialData& data) { data.Roughness = 0.5f; }),
            pbr([](PbrMaterialData& data) { data.MetallicRoughnessTexture = GetPlaceholder<ITexture>(); }),
            pbr([&](PbrMaterialData& data) { data.Emissive = color; }),
            pbr([](PbrMaterialData& data) { data.EmissiveStrength = 0.5f; }),
            pbr([](PbrMaterialData& data) { data.EmissiveTexture = GetPlaceholder<ITexture>(); }),
            pbr([](PbrMaterialData& data) { data.OcclusionTexture = GetPlaceholder<ITexture>(); }),
            pbr([](PbrMaterialData& data) { data.OcclusionStrength = 0.5f; }),
            pbr([](PbrMaterialData& data) { data.Unlit = true; }),
            pbr([](PbrMaterialData& data) { data.AlphaCutoff = 0.5f; }),
        },
        [](MeshMaterialComponent& material) { material.EmplaceMaterialData<PbrMaterialData>(); }
    );
    // The other kind, and none
    CheckRecorder<MeshMaterialComponent>(
        "Material", {[](MeshMaterialComponent& material) { material.EmplaceMaterialData<PbrMaterialData>(); }}
    );
    CheckRecorder<MeshMaterialComponent>(
        "Material",
        {[](MeshMaterialComponent& material) { material.EmplaceMaterialData<PhongMaterialData>(); }},
        [](MeshMaterialComponent& material) { material.EmplaceMaterialData<PbrMaterialData>(); }
    );
    CheckRecorder<MeshMaterialComponent>(
        "Material", {[](MeshMaterialComponent& material) { material.SetMaterialData(nullptr); }}
    );

    // The record keeps its values, whoever edits the material: before it is given back and after
    const IComponentRecorder* recorder = ComponentRecorders::Find("Material");
    if (recorder == nullptr)
    {
        return;
    }
    const Unique<Node> node = Node::Create();
    auto* material = node->AddComponent<MeshMaterialComponent>();
    material->GetMaterialDataAs<PhongMaterialData>()->Shininess = 1;
    const Shared<const IComponentRecord> record = recorder->Capture(*node);
    for (int i = 0; i < 2; ++i)
    {
        material->GetMaterialDataAs<PhongMaterialData>()->Shininess = 2;
        recorder->Apply(*node, record.get());
        CHECK(material->GetMaterialDataAs<PhongMaterialData>()->Shininess == 1);
    }
}

static void TestComponentRecordersRemove()
{
    const Unique<Node> node = Node::Create();
    node->AddComponent<TransformComponent>();
    node->AddComponent<PointLightComponent>();
    const IComponentRecorder* recorder = ComponentRecorders::Find("Point Light");
    CHECK(recorder != nullptr);
    if (recorder != nullptr)
    {
        recorder->Apply(*node, nullptr);
        CHECK(!node->HasComponent<PointLightComponent>() && node->HasComponent<TransformComponent>());
        CHECK(recorder->Matches(*node, nullptr) && recorder->Capture(*node) == nullptr);
        recorder->Apply(*node, nullptr); // Nothing left to remove
        CHECK(recorder->Matches(*node, nullptr));
    }
}

// The vertices of a model are in memory once, however many steps know it.
static void TestComponentRecordersMesh()
{
    const Unique<Node> node = Node::Create();
    auto* mesh = node->AddComponent<MeshComponent>(MakeTriangle());
    const MeshData* own = &mesh->GetMeshData();
    mesh->EditMeshData([](MeshData& data) { data.Positions[1].x = 2; });
    CHECK(&mesh->GetMeshData() == own); // Nobody else has it: edited in place
    const Shared<const MeshData> shared = mesh->ShareMeshData();
    CHECK(shared.get() == own);

    const IComponentRecorder* recorder = ComponentRecorders::Find("Mesh");
    CHECK(recorder != nullptr);
    if (recorder == nullptr || shared == nullptr)
    {
        return;
    }
    const Shared<const IComponentRecord> record = recorder->Capture(*node);
    CHECK(mesh->ShareMeshData() == shared);
    mesh->EditMeshData([](MeshData& data) { data.Positions.emplace_back(0.0f, 0.0f, 8.0f); });
    CHECK(shared->Positions.size() == 3 && shared->Indices.size() == 3);
    CHECK(mesh->GetVertexCount() == 4 && mesh->GetIndexCount() == 4 && !recorder->Matches(*node, record.get()));
    CHECK(NearlyEqual(mesh->GetBoundsCenter(), {1, 0.5f, 4}));

    recorder->Apply(*node, record.get());
    CHECK(mesh->ShareMeshData() == shared && mesh->HasDefaultIndices() && mesh->IsDirty());
    CHECK(NearlyEqual(mesh->GetBoundsCenter(), {1, 0.5f, 0}) && NearlyEqual(mesh->GetBoundsHalfSize(), {1, 0.5f, 0}));

    node->RemoveComponent<MeshComponent>();
    recorder->Apply(*node, record.get());
    mesh = node->GetComponent<MeshComponent>();
    CHECK(mesh != nullptr && mesh->ShareMeshData() == shared && mesh->HasDefaultIndices());

    // Indices of the mesh's own stay as they are
    MeshData indexed = MakeTriangle();
    indexed.Indices = {2, 1, 0};
    mesh->SetMeshData(indexed);
    CHECK(shared->Indices == std::vector<unsigned int>({0, 1, 2}));
    const Shared<const IComponentRecord> indexedRecord = recorder->Capture(*node);
    node->RemoveComponent<MeshComponent>();
    recorder->Apply(*node, indexedRecord.get());
    mesh = node->GetComponent<MeshComponent>();
    CHECK(!mesh->HasDefaultIndices() && mesh->GetMeshData().Indices == indexed.Indices);
}

static void TestComponentRecordersCamera()
{
    const IComponentRecorder* recorder = ComponentRecorders::Find("Camera");
    CHECK(recorder != nullptr);
    if (recorder == nullptr)
    {
        return;
    }
    const Unique<Node> node = Node::Create();
    auto* camera = node->AddComponent<CameraComponent>();
    camera->SetOrthographic(7, 1, 20);
    camera->SetPerspective(1.2f, 1, 20);
    Shared<const IComponentRecord> record = recorder->Capture(*node);
    // The renderer writes this one, not the user
    camera->SetViewportSize(1920, 1080);
    CHECK(recorder->Matches(*node, record.get()));

    // The field that the projection doesn't use now is kept too
    for (const CameraProjection projection : {CameraProjection::Perspective, CameraProjection::Orthographic})
    {
        node->RemoveComponent<CameraComponent>();
        recorder->Apply(*node, record.get());
        camera = node->GetComponent<CameraComponent>();
        CHECK(camera->GetProjection() == projection);
        CHECK(camera->GetFovY() == 1.2f && camera->GetOrthographicHeight() == 7);
        CHECK(camera->GetNearClip() == 1 && camera->GetFarClip() == 20);
        camera->SetOrthographic(7, 1, 20);
        record = recorder->Capture(*node);
    }

    // An aspect ratio of the user's own is a value like the others
    camera->SetAspectRatioFromViewport(false);
    camera->SetAspectRatio(2);
    record = recorder->Capture(*node);
    camera->SetAspectRatio(3);
    CHECK(!recorder->Matches(*node, record.get()));
    recorder->Apply(*node, record.get());
    CHECK(camera->GetAspectRatio() == 2);
}

// An animation gives a rotation back through SetRotation, which normalizes it again: that isn't an edit.
static void TestComponentRecordersRotation()
{
    const IComponentRecorder* recorder = ComponentRecorders::Find("Transform");
    CHECK(recorder != nullptr);
    if (recorder == nullptr)
    {
        return;
    }
    const Unique<Node> node = Node::Create();
    auto* transform = node->AddComponent<TransformComponent>();
    transform->SetRotationEuler({0.3f, -1.1f, 2.0f});
    const glm::quat rotation = transform->GetRotation();
    const Shared<const IComponentRecord> record = recorder->Capture(*node);
    for (int i = 0; i < 100; ++i)
    {
        transform->SetRotation(transform->GetRotation());
    }
    CHECK(recorder->Matches(*node, record.get()));
    transform->SetRotation(-rotation);
    CHECK(recorder->Matches(*node, record.get()));
    transform->SetRotation(rotation);
    transform->Rotate(glm::radians(0.01f), {0, 1, 0});
    CHECK(!recorder->Matches(*node, record.get()));

    // The Inspector shows thousandths of a degree, so one more of them is an edit, whatever the rotation
    int missed = 0;
    for (int i = 0; i < 3000; ++i)
    {
        glm::vec3 degrees(
            static_cast<float>(i % 360) - 180, static_cast<float>(i % 179) - 89, static_cast<float>(i % 77)
        );
        transform->SetRotationEuler(glm::radians(degrees));
        const Shared<const IComponentRecord> shown = recorder->Capture(*node);
        degrees[i % 3] += 0.001f;
        transform->SetRotationEuler(glm::radians(degrees));
        missed += recorder->Matches(*node, shown.get()) ? 1 : 0;
    }
    CHECK(missed == 0);
}

// A full turn leaves the rotation as it was and is still an edit of the angles, which Undo gives back.
static void TestComponentRecordersEulerTurns()
{
    const IComponentRecorder* recorder = ComponentRecorders::Find("Transform");
    CHECK(recorder != nullptr);
    if (recorder == nullptr)
    {
        return;
    }
    const Unique<Node> node = Node::Create();
    auto* transform = node->AddComponent<TransformComponent>();
    const Shared<const IComponentRecord> before = recorder->Capture(*node);
    transform->SetRotationEuler({0.0f, glm::radians(360.0f), 0.0f});
    CHECK(!recorder->Matches(*node, before.get()));
    const Shared<const IComponentRecord> turned = recorder->Capture(*node);
    recorder->Apply(*node, before.get());
    CHECK(glm::length(transform->GetRotationEuler()) < 0.001f);
    recorder->Apply(*node, turned.get());
    CHECK(std::abs(glm::degrees(transform->GetRotationEuler().y) - 360.0f) < 0.01f);
    CHECK(recorder->Matches(*node, turned.get()));
}

static void TestMeshPrimitives()
{
    CheckPrimitive(PrimitiveShape::Cube, glm::vec3(-0.5f), glm::vec3(0.5f), true);
    CheckPrimitive(PrimitiveShape::Plane, glm::vec3(-0.5f, 0.0f, -0.5f), glm::vec3(0.5f, 0.0f, 0.5f), false);
    CheckPrimitive(PrimitiveShape::Sphere, glm::vec3(-0.5f), glm::vec3(0.5f), true);
    CheckPrimitive(PrimitiveShape::Cylinder, glm::vec3(-0.5f), glm::vec3(0.5f), true);

    // Make() dispatches to the shape, and every shape is a different mesh.
    CHECK(MeshPrimitives::Make(PrimitiveShape::Cube).GetVertexCount() == MeshPrimitives::MakeCube().GetVertexCount());
    CHECK(MeshPrimitives::Make(PrimitiveShape::Plane).GetVertexCount() == MeshPrimitives::MakePlane().GetVertexCount());
    CHECK(MeshPrimitives::MakeSphere(8, 4).GetVertexCount() < MeshPrimitives::MakeSphere(32, 16).GetVertexCount());
    CHECK(MeshPrimitives::MakeSphere(8, 4).IsValid() && MeshPrimitives::MakeCylinder(6).IsValid());
}

// A normal map picked in the Inspector works on the primitives: they have tangents along their texture coordinates.
static void TestMeshPrimitivesTangents()
{
    for (const PrimitiveShape shape : {PrimitiveShape::Cube, PrimitiveShape::Plane, PrimitiveShape::Sphere, PrimitiveShape::Cylinder})
    {
        const MeshData mesh = MeshPrimitives::Make(shape);
        CHECK(mesh.IsValid() && mesh.Tangents.size() == mesh.GetVertexCount());
        if (mesh.Tangents.size() != mesh.GetVertexCount())
        {
            continue;
        }

        int wrongTangents = 0;
        for (size_t i = 0; i + 2 < mesh.Indices.size(); i += 3)
        {
            const unsigned int corners[3] = {mesh.Indices[i], mesh.Indices[i + 1], mesh.Indices[i + 2]};
            const glm::vec3 edge1 = mesh.Positions[corners[1]] - mesh.Positions[corners[0]];
            const glm::vec3 edge2 = mesh.Positions[corners[2]] - mesh.Positions[corners[0]];
            const glm::vec2 uv1 = mesh.TextureCoordinates[corners[1]] - mesh.TextureCoordinates[corners[0]];
            const glm::vec2 uv2 = mesh.TextureCoordinates[corners[2]] - mesh.TextureCoordinates[corners[0]];
            const float area = uv1.x * uv2.y - uv2.x * uv1.y;
            if (glm::length(glm::cross(edge1, edge2)) < 1e-6f || std::fabs(area) < 1e-10f)
            {
                continue; // Degenerate triangle at a pole of the sphere
            }
            const glm::vec3 alongU = (edge1 * uv2.y - edge2 * uv1.y) / area;
            const glm::vec3 alongV = (edge2 * uv1.x - edge1 * uv2.x) / area;
            for (unsigned int index : corners)
            {
                const glm::vec3 tangent(mesh.Tangents[index]);
                const glm::vec3 bitangent = glm::cross(mesh.Normals[index], tangent) * mesh.Tangents[index].w;
                const bool correct = NearlyEqual(glm::length(tangent), 1.0f) && glm::dot(tangent, alongU) > 0.0f && glm::dot(bitangent, alongV) > 0.0f;
                wrongTangents += correct ? 0 : 1;
            }
        }
        CHECK(wrongTangents == 0);
    }
}

// -----------------------------------------------------------------------------
// NodePresets
// -----------------------------------------------------------------------------

static void TestNodePresets()
{
    {
        Unique<Node> root = Node::Create("Scene");
        std::set<std::string> names;
        for (int i = 0; i < static_cast<int>(NodePreset::Count); ++i)
        {
            const NodePreset preset = static_cast<NodePreset>(i);
            names.insert(GetNodePresetName(preset));

            Node* node = root->CreateChild(GetNodePresetName(preset));
            NodePresets::Apply(*node, preset);
            CHECK(node->HasComponent<TransformComponent>());

            const bool isPrimitive = preset == NodePreset::Cube || preset == NodePreset::Plane || preset == NodePreset::Sphere || preset == NodePreset::Cylinder;
            CHECK(node->HasComponent<MeshComponent>() == isPrimitive);
            CHECK(node->HasComponent<MeshMaterialComponent>() == isPrimitive);
            // The shape is known from the mesh: it is the one MeshPrimitives makes for the preset.
            if (isPrimitive)
            {
                const PrimitiveShape shape = preset == NodePreset::Cube ? PrimitiveShape::Cube : preset == NodePreset::Plane ? PrimitiveShape::Plane : preset == NodePreset::Sphere ? PrimitiveShape::Sphere : PrimitiveShape::Cylinder;
                const MeshData expected = MeshPrimitives::Make(shape);
                const MeshComponent* mesh = node->GetComponent<MeshComponent>();
                CHECK(mesh->GetVertexCount() == expected.GetVertexCount());
                CHECK(mesh->GetIndexCount() == expected.GetIndexCount());
            }
            CHECK(node->HasComponent<DirectionalLightComponent>() == (preset == NodePreset::DirectionalLight));
            CHECK(node->HasComponent<PointLightComponent>() == (preset == NodePreset::PointLight));
            CHECK(node->HasComponent<SpotLightComponent>() == (preset == NodePreset::SpotLight));
            CHECK(node->HasComponent<CameraComponent>() == (preset == NodePreset::Camera));
        }
        CHECK(names.size() == static_cast<size_t>(NodePreset::Count)); // Names are unique

        // A primitive: its own mesh and an opaque Phong material.
        Node* sphere = root->FindChild("Sphere");
        CHECK(sphere != nullptr);
        CHECK(sphere->GetComponent<MeshComponent>()->GetVertexCount() == MeshPrimitives::MakeSphere().GetVertexCount());
        const PhongMaterialData* material = sphere->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>();
        CHECK(material != nullptr && NearlyEqual(material->Diffuse.Alpha, 1.0f));

        // The plane is 5 m wide in its mesh, not in its scale: a scale would stretch every node placed under it.
        Node* plane = root->FindChild("Plane");
        CHECK(NearlyEqual(plane->GetComponent<TransformComponent>()->GetScale(), glm::vec3(1.0f)));
        glm::vec3 minimum;
        glm::vec3 maximum;
        CHECK(NodeBounds::GetWorldBounds(*plane, minimum, maximum));
        CHECK(NearlyEqual(minimum, glm::vec3(-2.5f, 0.0f, -2.5f)) && NearlyEqual(maximum, glm::vec3(2.5f, 0.0f, 2.5f)));
        const Node* cubeOnPlane = MakeCube(*plane, "Cube", glm::vec3(0.0f));
        CHECK(NodeBounds::GetWorldBounds(*cubeOnPlane, minimum, maximum));
        CHECK(NearlyEqual(maximum - minimum, glm::vec3(1.0f)));

        // Lights shine down; the camera looks at the middle of the scene.
        CHECK(root->FindChild("Directional Light")->GetComponent<TransformComponent>()->GetForward().y < -0.5f);
        CHECK(NearlyEqual(root->FindChild("Spot Light")->GetComponent<TransformComponent>()->GetForward(), glm::vec3(0.0f, -1.0f, 0.0f)));
        const Node* camera = root->FindChild("Camera");
        CHECK(NearlyEqual(camera->GetComponent<CameraComponent>()->GetFovY(), glm::radians(60.0f)));
        CHECK(NearlyEqual(camera->GetComponent<TransformComponent>()->GetForward(), glm::normalize(glm::vec3(0.0f, -1.0f, -5.0f))));

        // AddPrimitiveMesh with a color.
        Node* colored = root->CreateChild("Colored");
        colored->AddComponent<TransformComponent>();
        NodePresets::AddPrimitiveMesh(*colored, PrimitiveShape::Cylinder, ColorRGBA(0.1f, 0.2f, 0.3f));
        const PhongMaterialData* coloredMaterial = colored->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>();
        CHECK(coloredMaterial != nullptr && NearlyEqual(coloredMaterial->Diffuse.Green, 0.2f));
    }

    // The default scene: a ground, a cube, a sphere and a sun.
    {
        Unique<Node> root = Node::Create("Scene");
        NodePresets::CreateDefaultScene(*root);
        CHECK(root->GetChildCount() == 4);
        CHECK(root->GetChild(0)->GetName() == "Ground" && root->GetChild(1)->GetName() == "Cube");
        CHECK(root->GetChild(2)->GetName() == "Sphere" && root->GetChild(3)->GetName() == "Directional Light");
        CHECK(NearlyEqual(root->GetChild(0)->GetComponent<TransformComponent>()->GetScale(), glm::vec3(20.0f, 1.0f, 20.0f)));
        CHECK(NearlyEqual(root->GetChild(1)->GetComponent<TransformComponent>()->GetPosition(), glm::vec3(-1.0f, 0.5f, 0.0f)));
        CHECK(root->GetChild(3)->HasComponent<DirectionalLightComponent>());
    }
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------
// AnimationEditing (the wx-free helpers of the Animator and Animation panels)
// -----------------------------------------------------------------------------

static void TestAnimationEditing()
{
    {
        Unique<Node> root = Node::Create("Scene");
        Node* character = root->CreateChild("Character");
        Node* arm = character->CreateChild("Arm")->CreateChild("Hand");
        Node* other = root->CreateChild("Other");
        character->AddComponent<CoreEngine::AnimatorComponent>();

        // The node itself or its nearest ancestor with an animator
        CHECK(AnimationEditing::FindAnimatorNode(character) == character);
        CHECK(AnimationEditing::FindAnimatorNode(arm) == character);
        CHECK(AnimationEditing::FindAnimatorNode(other) == nullptr);
        CHECK(AnimationEditing::FindAnimatorNode(nullptr) == nullptr);

        // Track target paths: child names from the animator node, empty for itself or outside its subtree
        CHECK(AnimationEditing::MakeTargetPath(*character, *arm) == "Arm/Hand");
        CHECK(AnimationEditing::MakeTargetPath(*character, *character).empty());
        CHECK(AnimationEditing::MakeTargetPath(*character, *other).empty());
    }
    ECS::Shutdown();

    CHECK(AnimationEditing::MakeUniqueName("Idle", {}) == "Idle");
    CHECK(AnimationEditing::MakeUniqueName("Idle", {"Idle"}) == "Idle 1");
    CHECK(AnimationEditing::MakeUniqueName("Idle", {"Idle", "Idle 1", "Walk"}) == "Idle 2");

    // Which condition modes a parameter type offers (the first is the default of a new condition)
    using CoreEngine::AnimatorConditionSpec;
    using CoreEngine::AnimatorParameterSpec;
    const auto allowed = [](AnimatorParameterSpec type) { return AnimationEditing::GetAllowedConditionSpecs(type); };
    CHECK(allowed(AnimatorParameterSpec::Float) == std::vector<AnimatorConditionSpec>({AnimatorConditionSpec::Greater, AnimatorConditionSpec::Less}));
    CHECK(allowed(AnimatorParameterSpec::Int).size() == 4);
    CHECK(allowed(AnimatorParameterSpec::Bool) == std::vector<AnimatorConditionSpec>({AnimatorConditionSpec::If, AnimatorConditionSpec::IfNot}));
    CHECK(allowed(AnimatorParameterSpec::Trigger) == std::vector<AnimatorConditionSpec>({AnimatorConditionSpec::If}));
    CHECK(AnimationEditing::IsNumericParameter(AnimatorParameterSpec::Float) && AnimationEditing::IsNumericParameter(AnimatorParameterSpec::Int));
    CHECK(!AnimationEditing::IsNumericParameter(AnimatorParameterSpec::Bool) && !AnimationEditing::IsNumericParameter(AnimatorParameterSpec::Trigger));

    // Labels: a threshold only for the numeric modes
    CoreEngine::AnimatorTransition transition;
    const CoreEngine::IAnimatorCondition* greater = transition.AddCondition(AnimatorConditionSpec::Greater, "Speed", 0.5f);
    const CoreEngine::IAnimatorCondition* ifNot = transition.AddCondition(AnimatorConditionSpec::IfNot, "Grounded");
    CHECK(AnimationEditing::DescribeCondition(*greater) == "Speed Greater 0.5");
    CHECK(AnimationEditing::DescribeCondition(*ifNot) == "Grounded If Not");

    // Every enum value has a label
    CHECK(AnimationEditing::GetConditionSpecNames().size() == 6);
    CHECK(AnimationEditing::GetParameterSpecNames().size() == 4);
}

// Before an export: the file gets the scene, not the pose an animation is in.
static void TestAnimationEditingStopAnimators()
{
    {
        const Unique<Node> root = Node::Create("Scene");
        CHECK(!AnimationEditing::StopAnimators(*root));
        std::vector<Node*> nodes = {root->CreateChild("Body")};
        nodes.push_back(nodes.front()->CreateChild("Arm"));
        for (Node* node : nodes) // One animator below the other
        {
            node->AddComponent<TransformComponent>()->SetPosition(glm::vec3(100.0f, 0.0f, 0.0f));
            AnimatorComponent* animator = AnimationEditing::AddDefaultAnimator(*node);
            const Shared<AnimationClip>& clip = animator->GetController()->GetClips().front();
            clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.0f, glm::vec3(3.0f, 0.0f, 0.0f));
            animator->GetController()->AddParameter("Speed", AnimatorParameterSpec::Float);
            animator->SetFloat("Speed", 2.0f);
        }
        const auto getX = [&nodes](size_t i) {
            return nodes[i]->GetComponent<TransformComponent>()->GetPosition().x;
        };
        AnimatorComponent* body = nodes[0]->GetComponent<AnimatorComponent>();
        AnimatorComponent* arm = nodes[1]->GetComponent<AnimatorComponent>();

        // Nothing plays: the values tried in the Animator panel stay
        CHECK(!AnimationEditing::StopAnimators(*root));
        CHECK(NearlyEqual(body->GetFloat("Speed"), 2.0f));

        body->Play();
        arm->PreviewClip(*arm->GetController()->GetClips().front(), 0.0f);
        CHECK(NearlyEqual(getX(1), 3.0f));
        CHECK(AnimationEditing::StopAnimators(*root));
        CHECK(!body->IsPlaying() && !arm->IsPosing() && NearlyEqual(getX(1), 100.0f));
    }
    ECS::Shutdown();
}

// Hero (animator) with Head and Body/Arm, and a clip whose tracks move them.
struct AnimatedHero
{
    Unique<Node> Root = Node::Create("Scene");
    Node* Hero = Root->CreateChild("Hero");
    Node* Head = Hero->CreateChild("Head");
    Node* Body = Hero->CreateChild("Body");
    Node* Arm = Body->CreateChild("Arm");
    Shared<AnimationClip> Clip = AnimationEditing::AddDefaultAnimator(*Hero)->GetController()->GetClips().front();
    const CoreEngine::IAnimationTrack* ArmTrack = Clip->AddTrack("Body/Arm", "Transform.Position");

    // Whether the track is where the node is now.
    bool Finds(const CoreEngine::IAnimationTrack& track, const Node* node) const
    {
        return AnimationClip::ResolveTarget(*Hero, track.GetTargetPath()) == node;
    }
};

// A scene with its history. An edit is made on the nodes, then committed, as the commands of the Editor do.
struct RecordedScene
{
    Unique<Node> Root = Node::Create("Scene");
    std::vector<std::string> Removed; // The nodes Undo and Redo reported before destroying them
    SceneHistory History{[this](const Node& node) {
        // Still alive: the panels look at it to know whether they show it
        CHECK(node.GetActor().IsValid() && Node::FromEntity(node.GetEntityID()) == &node);
        Removed.push_back(node.GetName());
    }};

    RecordedScene() { History.Reset(*Root); }

    // A child of parent (the root when null) that is somewhere of its own.
    Node* Add(const std::string& name, const glm::vec3& position, Node* parent = nullptr) const
    {
        Node* node = (parent != nullptr ? parent : Root.get())->CreateChild(name);
        node->AddComponent<TransformComponent>()->SetPosition(position);
        return node;
    }

    bool Commit(const std::string& name = "Edit") { return History.Commit({name, "", 0.0f}); }
    bool Undo() { return History.Undo(0.0f); }
    bool Redo() { return History.Redo(0.0f); }

    // The names below the root: "A(B C) D".
    std::string GetTree() const { return GetTree(*Root); }

    static std::string GetTree(const Node& node)
    {
        std::string tree;
        for (const Unique<Node>& child : node.GetChildren())
        {
            tree += (tree.empty() ? "" : " ") + child->GetName();
            if (child->GetChildCount() > 0)
            {
                tree += "(" + GetTree(*child) + ")";
            }
        }
        return tree;
    }

    // The local position of the first node of that name. Not a number when there is none, which equals nothing.
    float GetX(const std::string& name) const
    {
        const Node* node = Root->FindChild(name, true);
        const TransformComponent* transform = node != nullptr ? node->GetComponent<TransformComponent>() : nullptr;
        return transform != nullptr ? transform->GetPosition().x : std::numeric_limits<float>::quiet_NaN();
    }
};

// The rotation came back: at most the last digit is another one (TransformComponent::SetRotation normalizes).
static bool IsSameTurn(const glm::quat& a, const glm::quat& b)
{
    const glm::vec4 difference(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w);
    return glm::all(glm::lessThan(glm::abs(difference), glm::vec4(1e-6f)));
}

static void TestSceneHistoryDelete()
{
    RecordedScene scene;
    scene.Add("First", {1, 0, 0});
    Node* middle = scene.Add("Middle", {2, 0, 0});
    middle->AddComponent<MeshComponent>(MakeTriangle());
    middle->AddComponent<MeshMaterialComponent>()->EmplaceMaterialData<PbrMaterialData>().Metallic = 0.25f;
    middle->AddComponent<PointLightComponent>()->Range = 6;
    middle->GetComponent<PointLightComponent>()->Disable();
    const Shared<const MeshData> vertices = middle->GetComponent<MeshComponent>()->ShareMeshData();
    Node* hand = scene.Add("Hand", {3, 0, 0}, middle);
    const Node* finger = scene.Add("Finger", {4, 0, 0}, hand);
    scene.Add("Last", {5, 0, 0});
    CHECK(scene.Commit("Create"));
    finger->GetComponent<TransformComponent>()->SetPosition({40, 0, 0});
    CHECK(scene.Commit("Move"));

    scene.Root->DestroyChild(middle);
    CHECK(scene.Commit("Delete"));
    for (int i = 0; i < 3; ++i)
    {
        scene.Removed.clear();
        CHECK(scene.Undo() && scene.GetTree() == "First Middle(Hand(Finger)) Last");
        CHECK(scene.GetX("Middle") == 2 && scene.GetX("Hand") == 3 && scene.GetX("Finger") == 40);
        CHECK(scene.Removed.empty());
        middle = scene.Root->FindChild("Middle");
        CHECK(scene.History.GetRestoredNode() == middle);
        if (middle == nullptr)
        {
            return;
        }
        const MeshComponent* mesh = middle->GetComponent<MeshComponent>();
        CHECK(mesh != nullptr && mesh->ShareMeshData() == vertices);
        const auto* material = middle->GetComponent<MeshMaterialComponent>();
        CHECK(material != nullptr && material->GetMaterialDataAs<PbrMaterialData>()->Metallic == 0.25f);
        const PointLightComponent* light = middle->GetComponent<PointLightComponent>();
        CHECK(light != nullptr && light->Range == 6 && !light->IsEnabled());

        CHECK(scene.Redo() && scene.GetTree() == "First Last" && scene.History.GetRestoredNode() == nullptr);
        std::ranges::sort(scene.Removed);
        CHECK(scene.Removed == std::vector<std::string>({"Finger", "Hand", "Middle"}));
    }

    // The steps from before know the nodes that came back
    CHECK(scene.Undo() && scene.Undo() && scene.GetX("Finger") == 4);
    CHECK(scene.Undo() && scene.GetTree().empty() && !scene.Undo());
    CHECK(scene.Redo() && scene.Redo() && scene.GetTree() == "First Middle(Hand(Finger)) Last");
    CHECK(scene.GetX("Finger") == 40);
}

// The id of a deleted node goes to the next one that is created: a step must not take one for the other.
static void TestSceneHistoryEntityIdReused()
{
    ECS::Shutdown(); // No other id waits to be used again
    {
        RecordedScene scene;
        Node* deleted = scene.Add("A", {1, 0, 0});
        CHECK(scene.Commit("Create A"));
        deleted->GetComponent<TransformComponent>()->SetPosition({2, 0, 0});
        CHECK(scene.Commit("Move A"));
        const ECS::EntityID id = deleted->GetEntityID();
        scene.Root->DestroyChild(deleted);
        CHECK(scene.Commit("Delete A"));
        const Node* created = scene.Add("B", {9, 0, 0});
        CHECK(created->GetEntityID() == id);
        CHECK(scene.Commit("Create B"));

        CHECK(scene.Undo() && scene.GetTree().empty());
        CHECK(scene.Undo() && scene.GetTree() == "A" && scene.GetX("A") == 2);
        CHECK(scene.Undo() && scene.GetX("A") == 1);
        CHECK(scene.Redo() && scene.Redo() && scene.Redo() && scene.GetTree() == "B" && scene.GetX("B") == 9);

        // In one step too: B is another node, not A with other values
        scene.Root->DestroyChildren();
        scene.Add("C", {7, 0, 0});
        CHECK(scene.Commit("Replace"));
        CHECK(scene.Undo() && scene.GetTree() == "B" && scene.GetX("B") == 9);
        CHECK(!scene.Removed.empty() && scene.Removed.back() == "C");
    }
    ECS::Shutdown();
}

static void TestSceneHistoryCreate()
{
    RecordedScene scene;
    const Node* cube = scene.Add("Cube", {1, 0, 0});
    CHECK(scene.Commit("Create Cube"));
    CHECK(scene.History.GetUndoName() == "Create Cube" && scene.History.IsChanged());
    cube->GetComponent<TransformComponent>()->SetPosition({2, 0, 0});
    CHECK(scene.Commit("Move Cube"));
    CHECK(scene.Undo() && scene.GetX("Cube") == 1 && scene.Root->FindChild("Cube") == cube);
    CHECK(scene.Undo() && scene.GetTree().empty() && !scene.History.IsChanged());
    CHECK(scene.Redo() && scene.GetX("Cube") == 1);
    CHECK(scene.Redo() && scene.GetX("Cube") == 2);
    CHECK(scene.Undo() && scene.GetX("Cube") == 1); // Finds the node that Redo made

    // Another scene: nothing of this one is left
    const Unique<Node> other = Node::Create("Other");
    other->CreateChild("Child");
    scene.History.Reset(*other);
    CHECK(!scene.Undo() && !scene.Redo() && !scene.History.IsChanged() && !scene.Commit());
    scene.History.Clear();
    CHECK(!scene.Undo() && !scene.Commit());
}

static void TestSceneHistoryRename()
{
    RecordedScene scene;
    Node* node = scene.Add("Old", {});
    CHECK(scene.Commit());
    node->SetName("New");
    CHECK(scene.Commit("Rename"));
    CHECK(scene.Undo() && scene.GetTree() == "Old" && scene.History.GetRestoredNode() == nullptr);
    CHECK(scene.Redo() && scene.GetTree() == "New" && scene.Root->GetChild(0) == node);
}

static void TestSceneHistoryComponent()
{
    RecordedScene scene;
    Node* node = scene.Add("Lamp", {});
    CHECK(scene.Commit());
    node->AddComponent<PointLightComponent>()->Range = 1;
    CHECK(scene.Commit("Add"));
    node->GetComponent<PointLightComponent>()->Range = 2;
    CHECK(scene.Commit("Change"));
    node->GetComponent<PointLightComponent>()->Disable();
    CHECK(scene.Commit("Disable"));
    node->RemoveComponent<PointLightComponent>();
    CHECK(scene.Commit("Remove"));

    const auto isLit = [node](float range, bool enabled) {
        const PointLightComponent* light = node->GetComponent<PointLightComponent>();
        return light != nullptr && light->Range == range && light->IsEnabled() == enabled;
    };
    CHECK(scene.Undo() && isLit(2, false));
    CHECK(scene.Undo() && isLit(2, true));
    CHECK(scene.Undo() && isLit(1, true));
    CHECK(scene.Undo() && !node->HasComponent<PointLightComponent>() && node->HasComponent<TransformComponent>());
    CHECK(scene.Redo() && isLit(1, true) && scene.Redo() && isLit(2, true) && scene.Redo() && isLit(2, false));
    CHECK(scene.Redo() && !node->HasComponent<PointLightComponent>());

    // One step for a field that is held down
    for (int i = 1; i <= 3; ++i)
    {
        node->GetComponent<TransformComponent>()->SetPosition({i, 0, 0});
        CHECK(scene.History.Commit({"Drag", "position", 0.1f * static_cast<float>(i)}));
    }
    CHECK(scene.Undo() && scene.GetX("Lamp") == 0 && scene.Redo() && scene.GetX("Lamp") == 3);
}

// The local values come back as they were, not out of a world matrix: a sheared one can't give them back.
static void TestSceneHistoryReparent()
{
    RecordedScene scene;
    scene.Add("First", {});
    Node* moved = scene.Add("Moved", {1, 2, 3});
    Node* parent = scene.Add("Parent", {4, 5, 6});
    auto* transform = moved->GetComponent<TransformComponent>();
    transform->SetRotationEuler({0, 0, glm::radians(45.0f)});
    transform->SetScale({1, 3, 1});
    parent->GetComponent<TransformComponent>()->SetScale({1, 2, 1});
    const glm::vec3 position = transform->GetPosition();
    const glm::quat rotation = transform->GetRotation();
    const glm::vec3 scale = transform->GetScale();
    CHECK(scene.Commit());

    CHECK(moved->SetParent(parent));
    const glm::vec3 movedPosition = transform->GetPosition();
    const glm::quat movedRotation = transform->GetRotation();
    CHECK(movedPosition != position && scene.Commit("Reparent"));
    for (int i = 0; i < 2; ++i)
    {
        CHECK(scene.Undo() && scene.GetTree() == "First Moved Parent" && scene.Root->GetChild(1) == moved);
        CHECK(transform->GetPosition() == position && IsSameTurn(transform->GetRotation(), rotation));
        CHECK(transform->GetScale() == scale);
        CHECK(scene.Redo() && scene.GetTree() == "First Parent(Moved)" && moved->GetParent() == parent);
        CHECK(transform->GetPosition() == movedPosition && IsSameTurn(transform->GetRotation(), movedRotation));
    }
}

static void TestSceneHistorySwapParentAndChild()
{
    RecordedScene scene;
    Node* a = scene.Add("A", {1, 0, 0});
    Node* b = scene.Add("B", {2, 0, 0}, a);
    scene.Add("C", {3, 0, 0}, b);
    CHECK(scene.Commit());
    CHECK(b->SetParent(scene.Root.get()) && a->SetParent(b));
    CHECK(scene.GetTree() == "B(C A)" && scene.Commit("Swap"));
    for (int i = 0; i < 2; ++i)
    {
        CHECK(scene.Undo() && scene.GetTree() == "A(B(C))" && scene.Root->GetChild(0) == a && a->GetChild(0) == b);
        CHECK(scene.GetX("A") == 1 && scene.GetX("B") == 2 && scene.GetX("C") == 3);
        CHECK(scene.Redo() && scene.GetTree() == "B(C A)" && scene.Root->GetChild(0) == b && a->GetParent() == b);
    }
    // A parent that goes while its child stays
    Node* c = scene.Root->FindChild("C", true);
    CHECK(c->SetParent(scene.Root.get()) && scene.Commit());
    scene.Root->DestroyChild(b);
    CHECK(scene.GetTree() == "C" && scene.Commit("Delete"));
    CHECK(scene.Undo() && scene.Undo() && scene.GetTree() == "B(C A)" && scene.Root->FindChild("C", true) == c);
    CHECK(scene.Removed.empty());
}

// The panels, the selection and a running drag hold nodes: those a step doesn't create or delete stay the same objects.
static void TestSceneHistoryKeepsLiveNodes()
{
    RecordedScene scene;
    const Node* first = scene.Add("First", {});
    Node* deleted = scene.Add("Deleted", {});
    Node* last = scene.Add("Last", {});
    const Node* child = scene.Add("Child", {}, last);
    const auto* transform = last->GetComponent<TransformComponent>();
    CHECK(scene.Commit());
    scene.Root->DestroyChild(deleted);
    CHECK(scene.Commit("Delete"));
    for (int i = 0; i < 2; ++i)
    {
        CHECK(scene.Undo() && scene.GetTree() == "First Deleted Last(Child)");
        CHECK(scene.Root->GetChild(0) == first && scene.Root->GetChild(2) == last && last->GetChild(0) == child);
        CHECK(last->GetComponent<TransformComponent>() == transform);
        CHECK(scene.Redo() && scene.Root->GetChild(0) == first && scene.Root->GetChild(1) == last);
    }
}

static void TestSceneHistoryNothingChanged()
{
    RecordedScene scene;
    CHECK(!scene.Commit() && !scene.History.IsChanged());
    Node* node = scene.Add("Node", {1, 0, 0});
    CHECK(scene.Commit("Create") && !scene.Commit("Nothing"));
    CHECK(scene.History.GetUndoName() == "Create" && scene.History.IsChanged());
    scene.History.MarkSaved();
    // Written over with the same values
    node->GetComponent<TransformComponent>()->SetPosition({1, 0, 0});
    node->SetName("Node");
    CHECK(!scene.Commit("Nothing") && !scene.History.IsChanged());
    // Undo and Redo leave nothing to commit either
    CHECK(scene.Undo() && !scene.Commit() && scene.Redo() && !scene.Commit() && !scene.History.IsChanged());
}

// Watching an animation isn't an edit, neither while it holds the nodes nor after it has given them back.
static void TestSceneHistoryPose()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    const Node* arm = scene.Add("Arm", {100, 0, 0}, hero);
    const Node* other = scene.Add("Other", {1, 0, 0});
    auto* transform = arm->GetComponent<TransformComponent>();
    transform->SetRotationEuler(glm::radians(glm::vec3(-150, -90, -30)));
    AnimatorComponent* animator = AnimationEditing::AddDefaultAnimator(*hero);
    AnimationClip& clip = *animator->GetController()->GetClips().front();
    clip.AddTrack<glm::vec3>("Arm", "Transform.Position")->AddKey(0, {3, 0, 0});
    clip.AddTrack<glm::vec3>("Arm", "Transform.RotationEuler")->AddKey(0, {0, 1, 0});
    CHECK(scene.Commit());

    animator->PreviewClip(clip, 0);
    const glm::quat posed = transform->GetRotation();
    CHECK(!scene.Commit("Preview"));
    CHECK(scene.GetX("Arm") == 3 && IsSameTurn(transform->GetRotation(), posed)); // The pose is still on
    transform->SetPosition({4, 0, 0}); // Stop takes this one back: no edit of the scene
    CHECK(!scene.Commit("Edit the pose") && scene.GetX("Arm") == 4);

    other->GetComponent<TransformComponent>()->SetPosition({2, 0, 0});
    CHECK(scene.Commit("Move Other") && scene.GetX("Arm") == 4);
    animator->Stop();
    CHECK(scene.GetX("Arm") == 100 && !scene.Commit("Stop"));
    CHECK(scene.Undo() && scene.GetX("Other") == 1 && scene.GetX("Arm") == 100 && !scene.Commit());
}

// The same with two animators on one property: the scene holds the value from before both.
static void TestSceneHistoryPoseOfTwoAnimators()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    Node* arm = scene.Add("Arm", {100, 0, 0}, hero);
    AnimatorComponent* outer = AnimationEditing::AddDefaultAnimator(*hero);
    AnimatorComponent* inner = AnimationEditing::AddDefaultAnimator(*arm);
    AnimationClip& outerClip = *outer->GetController()->GetClips().front();
    AnimationClip& innerClip = *inner->GetController()->GetClips().front();
    outerClip.AddTrack<glm::vec3>("Arm", "Transform.Position")->AddKey(0, {3, 0, 0});
    innerClip.AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0, {4, 0, 0});
    CHECK(scene.Commit());

    outer->PreviewClip(outerClip, 0);
    inner->PreviewClip(innerClip, 0);
    CHECK(!scene.Commit("Preview"));
    CHECK(scene.GetX("Arm") == 4); // The pose is still on
}

// An added animator waits for Play. Undo gives that one back, not one that starts by itself.
static void TestSceneHistoryRestoredAnimatorWaits()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {100, 0, 0});
    const auto waits = [&scene]() {
        auto* animator = scene.Root->FindChild("Hero")->GetComponent<AnimatorComponent>();
        if (animator == nullptr)
        {
            return false;
        }
        AnimationSystem().OnFixedUpdate(0.02f);
        return animator->IsPlayOnStart() && !animator->IsPlaying();
    };
    CHECK(scene.Commit("Create"));
    AnimationEditing::AddDefaultAnimator(*hero);
    CHECK(scene.Commit("Add Animator") && waits());
    CHECK(scene.Undo() && scene.Redo() && waits());

    hero->RemoveComponent<AnimatorComponent>();
    CHECK(scene.Commit("Remove Animator") && scene.Undo() && waits());

    scene.Root->DestroyChild(hero);
    CHECK(scene.Commit("Delete") && scene.GetTree().empty() && scene.Undo() && waits());
}

static void TestSceneHistoryUncommitted()
{
    RecordedScene scene;
    const Node* node = scene.Add("Node", {1, 0, 0});
    CHECK(scene.Commit("Create"));
    auto* transform = node->GetComponent<TransformComponent>();
    transform->SetPosition({2, 0, 0});
    CHECK(scene.Undo() && scene.GetX("Node") == 1);
    CHECK(scene.History.GetUndoName() == "Create" && !scene.History.GetRedoName().empty());
    CHECK(scene.Redo() && scene.GetX("Node") == 2);

    // Before a Redo it is a new edit: what was undone is gone
    CHECK(scene.Undo());
    transform->SetPosition({3, 0, 0});
    CHECK(!scene.Redo() && scene.GetX("Node") == 3 && scene.Undo() && scene.GetX("Node") == 1);
}

// An edit of one node costs one node, whatever the size of the scene.
static void TestSceneHistorySharesRecords()
{
    const Unique<Node> root = Node::Create("Scene");
    SceneRecord record;
    record.Reset(*root);
    for (int i = 0; i < 100; ++i)
    {
        Node* node = root->CreateChild("Node");
        node->AddComponent<TransformComponent>();
        node->AddComponent<MeshComponent>(MakeTriangle());
    }
    CHECK(record.Update().Nodes.size() == 101); // With the root, whose children changed
    CHECK(record.Update().IsEmpty());

    const Node* node = root->GetChild(40);
    const MeshData* vertices = &node->GetComponent<MeshComponent>()->GetMeshData();
    node->GetComponent<TransformComponent>()->SetPosition({1, 0, 0});
    const SceneChange change = record.Update();
    CHECK(change.Nodes.size() == 1);
    if (change.Nodes.size() == 1)
    {
        const NodeRecord& before = *change.Nodes.front().Before;
        const NodeRecord& after = *change.Nodes.front().After;
        size_t changed = 0;
        for (size_t i = 0; i < after.Components.size(); ++i)
        {
            changed += before.Components[i] != after.Components[i] ? 1 : 0;
        }
        CHECK(after.Components.size() == ComponentRecorders::GetAll().size() && changed == 1);
    }
    CHECK(&node->GetComponent<MeshComponent>()->GetMeshData() == vertices);
}

static void TestSceneHistoryRemoving()
{
    RecordedScene scene;
    Node* parent = scene.Add("Parent", {});
    scene.Add("Child", {}, parent);
    CHECK(scene.Commit());
    CHECK(scene.Undo());
    std::ranges::sort(scene.Removed);
    CHECK(scene.Removed == std::vector<std::string>({"Child", "Parent"}));
    scene.Removed.clear();
    CHECK(scene.Redo() && scene.Removed.empty());

    // Without anybody to tell
    SceneHistory quiet;
    const Unique<Node> root = Node::Create("Scene");
    quiet.Reset(*root);
    root->CreateChild("Node");
    CHECK(quiet.Commit({"Create", "", 0.0f}) && quiet.Undo(0.0f) && root->GetChildCount() == 0);
}

// Everything of a controller, to see any difference: the ids of the states and which object a clip is, too.
static std::string DescribeController(const AnimatorController& controller)
{
    std::ostringstream text;
    const auto describe = [&text](const std::vector<AnimatorTransition>& transitions) {
        for (const AnimatorTransition& transition : transitions)
        {
            text << "\n    to " << transition.TargetState << ", " << transition.Duration << " s, exit "
                 << transition.HasExitTime << " " << transition.ExitTime;
            for (const Unique<IAnimatorCondition>& condition : transition.GetConditions())
            {
                text << ", " << static_cast<int>(condition->GetSpec()) << " " << condition->GetParameter() << " "
                     << condition->GetThreshold();
            }
        }
    };
    text << controller.GetName() << ", default " << controller.GetDefaultState();
    for (const AnimatorParameter& parameter : controller.GetParameters())
    {
        const AnimatorParameterValue& value = parameter.DefaultValue;
        text << "\n  parameter " << parameter.Name << " " << static_cast<int>(value.Type) << " " << value.Float << " "
             << value.Int << " " << value.Bool;
    }
    for (const AnimatorState& state : controller.GetStates())
    {
        text << "\n  state " << state.Id << " " << state.Name << " x" << state.Speed << " " << state.Clip.get();
        describe(state.Transitions);
    }
    text << "\n  any state";
    describe(controller.GetAnyStateTransitions());
    for (const Shared<AnimationClip>& clip : controller.GetClips())
    {
        text << "\n  clip " << clip.get() << " " << clip->GetName() << " " << static_cast<int>(clip->GetWrapMode())
             << " " << clip->GetLength() << " s";
        for (const Unique<IAnimationTrack>& track : clip->GetTracks())
        {
            text << "\n    " << track->GetTargetPath() << ":" << track->GetProperty()->GetName();
            const auto* vectors = dynamic_cast<const AnimationTrack<glm::vec3>*>(track.get());
            for (size_t i = 0; i < track->GetKeyCount(); ++i)
            {
                text << " " << track->GetKeyTime(i) << "/" << static_cast<int>(track->GetKeyInterpolation(i));
                if (vectors != nullptr)
                {
                    text << "=" << vectors->GetKey(i).Value.x;
                }
            }
        }
    }
    return text.str();
}

// A controller with something of every kind, for a node with the children Arm and Leg.
static Shared<AnimatorController> MakeFullController()
{
    auto controller = std::make_shared<AnimatorController>("Hero");
    controller->AddParameter("Speed", AnimatorParameterValue::MakeFloat(0.5f));
    controller->AddParameter("Count", AnimatorParameterValue::MakeInt(3));
    controller->AddParameter("Grounded", AnimatorParameterValue::MakeBool(true));
    controller->AddParameter("Jump", AnimatorParameterValue::MakeTrigger());
    const Shared<AnimationClip> idle = controller->CreateClip("Idle", AnimationWrapMode::PingPong);
    idle->AddTrack<glm::vec3>("Arm", "Transform.Position")->AddKey(0.0f, {1, 0, 0});
    idle->AddTrack<glm::vec3>("Leg", "Transform.Position")->AddKey(0.5f, {2, 0, 0}, KeyInterpolationSpec::EaseIn);
    const Shared<AnimationClip> run = controller->CreateClip("Run");
    run->SetLength(2);
    AnimationTrack<glm::vec3>* arm = run->AddTrack<glm::vec3>("Arm", "Transform.Position");
    arm->AddKey(0.0f, {3, 0, 0});
    arm->AddKey(1.0f, {4, 0, 0}, KeyInterpolationSpec::Step);
    controller->AddState("Removed");
    controller->AddState("Idle", idle);
    controller->AddState("Run", run).Speed = 1.5f;
    controller->AddState("Wait");
    controller->RemoveState(0); // The ids aren't the indices
    controller->SetDefaultState(1);
    AnimatorTransition* start = controller->AddTransition(0, 1);
    start->Duration = 0.1f;
    start->AddCondition(AnimatorConditionSpec::Greater, "Speed", 0.25f);
    start->AddCondition(AnimatorConditionSpec::If, "Grounded");
    AnimatorTransition* stop = controller->AddTransition(1, 0);
    stop->HasExitTime = true;
    stop->ExitTime = 0.75f;
    controller->AddAnyStateTransition(2)->AddCondition(AnimatorConditionSpec::If, "Jump");
    return controller;
}

static void TestControllerRecordRoundTrip()
{
    const Shared<AnimatorController> controller = MakeFullController();
    const std::string before = DescribeController(*controller);
    const Shared<const ControllerRecord> record = ControllerRecord::Capture(*controller, nullptr);
    CHECK(record->Matches(*controller) && DescribeController(*controller) == before);
    const Shared<AnimationClip> idle = controller->FindClip("Idle");
    const Shared<AnimationClip> run = controller->FindClip("Run");
    const IAnimationTrack* untouched = run->GetTracks().front().get();

    // Everything goes or changes
    controller->SetName("Villain");
    controller->RemoveParameter("Speed");
    controller->RenameParameter(0, "Lives");
    controller->SetParameterDefault(1, AnimatorParameterValue::MakeFloat(9));
    controller->AddParameter("New", AnimatorParameterSpec::Bool);
    controller->RemoveState(0);
    controller->GetState(0)->Speed = 3;
    controller->GetState(0)->Name = "Walk";
    controller->AddTransition(0, 1);
    controller->RemoveTransition(AnimatorController::NoIndex, 0);
    controller->SetDefaultState(0);
    controller->RemoveClip(run.get());
    controller->CreateClip("New");
    idle->SetName("Stand");
    idle->SetWrapMode(AnimationWrapMode::Once);
    idle->SetLength(7);
    idle->RemoveTrack(idle->GetTracks().front().get());
    idle->GetTracks().front()->SetKeyTime(0, 0.6f);
    idle->AddTrack("Leg", "Transform.Scale");
    CHECK(!record->Matches(*controller));
    const std::string after = DescribeController(*controller);
    const Shared<const ControllerRecord> changed = ControllerRecord::Capture(*controller, record.get());

    const uint64_t version = controller->GetVersion();
    record->Apply(*controller);
    CHECK(DescribeController(*controller) == before && record->Matches(*controller) && !changed->Matches(*controller));
    CHECK(controller->GetVersion() != version); // The animators have to bind again
    CHECK(run->GetTracks().front().get() == untouched);
    changed->Apply(*controller);
    CHECK(DescribeController(*controller) == after && changed->Matches(*controller) && !record->Matches(*controller));
    // The record gives copies away: an edit doesn't reach it
    record->Apply(*controller);
    idle->GetTracks().front()->SetKeyTime(0, 5);
    record->Apply(*controller);
    CHECK(DescribeController(*controller) == before);
}

// Any one difference shows, or an edit would get no step.
static void TestControllerRecordMatches()
{
    using Edit = std::function<void(AnimatorController&)>;
    const std::vector<Edit> edits = {
        [](AnimatorController& c) { c.SetName("Other"); },
        [](AnimatorController& c) { c.SetDefaultState(0); },
        [](AnimatorController& c) { c.RenameParameter(0, "Other"); },
        [](AnimatorController& c) { c.SetParameterDefault(0, AnimatorParameterValue::MakeFloat(0.6f)); },
        [](AnimatorController& c) { c.SetParameterDefault(3, AnimatorParameterValue::MakeBool(false)); },
        [](AnimatorController& c) { c.AddParameter("Other", AnimatorParameterSpec::Float); },
        [](AnimatorController& c) { c.GetState(0)->Name = "Other"; },
        [](AnimatorController& c) { c.GetState(0)->Speed = 2; },
        [](AnimatorController& c) { c.GetState(0)->Clip = nullptr; },
        [](AnimatorController& c) { c.GetState(0)->Id = 100; },
        [](AnimatorController& c) { c.AddState("Other"); },
        [](AnimatorController& c) { c.AddTransition(2, 0); },
        [](AnimatorController& c) { c.GetTransitions(0)->front().TargetState = 2; },
        [](AnimatorController& c) { c.GetTransitions(0)->front().Duration = 0.2f; },
        [](AnimatorController& c) { c.GetTransitions(1)->front().HasExitTime = false; },
        [](AnimatorController& c) { c.GetTransitions(1)->front().ExitTime = 0.5f; },
        [](AnimatorController& c) { c.GetTransitions(0)->front().RemoveCondition(1); },
        [](AnimatorController& c) { c.GetTransitions(0)->front().GetConditions()[0]->SetThreshold(0.3f); },
        [](AnimatorController& c) { c.GetTransitions(0)->front().GetConditions()[0]->SetParameter("Count"); },
        [](AnimatorController& c) {
            c.GetTransitions(0)->front().SetCondition(
                0, AnimatorConditionFactory::Create(AnimatorConditionSpec::Less, "Speed", 0.25f)
            );
        },
        [](AnimatorController& c) { c.GetTransitions(AnimatorController::NoIndex)->front().Duration = 1; },
        [](AnimatorController& c) { c.CreateClip("Other"); },
        [](AnimatorController& c) { c.GetClips()[0]->SetName("Other"); },
        [](AnimatorController& c) { c.GetClips()[0]->SetWrapMode(AnimationWrapMode::Once); },
        [](AnimatorController& c) { c.GetClips()[0]->SetLength(3); },
        [](AnimatorController& c) { c.GetClips()[0]->AddTrack("Arm", "Transform.Scale"); },
        [](AnimatorController& c) { c.GetClips()[1]->GetTracks()[0]->RemoveKey(1); },
    };
    for (size_t i = 0; i < edits.size(); ++i)
    {
        const Shared<AnimatorController> controller = MakeFullController();
        const std::string before = DescribeController(*controller);
        const Shared<const ControllerRecord> record = ControllerRecord::Capture(*controller, nullptr);
        CHECK(record->Matches(*controller));
        edits[i](*controller);
        const bool isSeen = !record->Matches(*controller) && DescribeController(*controller) != before;
        record->Apply(*controller);
        const bool isUndone = record->Matches(*controller) && DescribeController(*controller) == before;
        if (!isSeen || !isUndone)
        {
            std::cerr << "    edit " << i << "\n";
        }
        CHECK(isSeen && isUndone);
    }
}

static void TestControllerRecordEmpty()
{
    AnimatorController controller("Empty");
    const Shared<const ControllerRecord> record = ControllerRecord::Capture(controller, nullptr);
    controller.AddState("Idle", controller.CreateClip("Idle"));
    controller.AddParameter("Speed", AnimatorParameterSpec::Float);
    const Shared<const ControllerRecord> filled = ControllerRecord::Capture(controller, record.get());
    record->Apply(controller);
    CHECK(controller.GetStates().empty() && controller.GetDefaultState() == AnimatorController::NoIndex);
    CHECK(controller.GetClips().empty() && controller.GetParameters().empty() && record->Matches(controller));
    filled->Apply(controller);
    CHECK(controller.GetDefaultState() == 0 && filled->Matches(controller));
}

// An id names one state for good: the graph layout keeps the place of its box by it.
static void TestControllerRecordNewStateId()
{
    AnimatorController controller("Hero");
    controller.AddState("Idle");
    const size_t removedId = controller.AddState("Run").Id;
    const Shared<const ControllerRecord> record = ControllerRecord::Capture(controller, nullptr);
    controller.RemoveState(1);
    const size_t laterId = controller.AddState("Later").Id;
    record->Apply(controller);
    CHECK(controller.GetStates().size() == 2 && controller.GetStates()[1].Id == removedId);
    const size_t newId = controller.AddState("New").Id;
    CHECK(newId != removedId && newId != laterId && newId != controller.GetStates()[0].Id);
}

static void TestControllerRecordSharesTracks()
{
    const Shared<AnimatorController> controller = MakeFullController();
    const Shared<const ControllerRecord> before = ControllerRecord::Capture(*controller, nullptr);
    controller->FindClip("Idle")->GetTracks()[0]->SetKeyTime(0, 0.1f);
    const Shared<const ControllerRecord> after = ControllerRecord::Capture(*controller, before.get());
    CHECK(before->GetClips().size() == 2 && after->GetClips().size() == 2);
    if (before->GetClips().size() == 2 && after->GetClips().size() == 2)
    {
        CHECK(before->GetClips()[0].Tracks[0] != after->GetClips()[0].Tracks[0]);
        CHECK(before->GetClips()[0].Tracks[1] == after->GetClips()[0].Tracks[1]);
        CHECK(before->GetClips()[1].Tracks == after->GetClips()[1].Tracks);
    }
    // One goes: the others are still the same, at another place
    controller->FindClip("Idle")->RemoveTrack(controller->FindClip("Idle")->GetTracks()[0].get());
    const Shared<const ControllerRecord> removed = ControllerRecord::Capture(*controller, after.get());
    CHECK(removed->GetClips().size() == 2 && removed->GetClips()[0].Tracks.size() == 1);
    CHECK(!removed->GetClips().empty() && removed->GetClips()[0].Tracks[0] == before->GetClips()[0].Tracks[1]);
}

// Every edit of the two animation panels is one step, there and back.
static void TestSceneHistoryAnimation()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    scene.Add("Arm", {1, 0, 0}, hero);
    scene.Add("Leg", {2, 0, 0}, hero);
    const Shared<AnimatorController> controller = MakeFullController();
    hero->AddComponent<AnimatorComponent>(controller);
    CHECK(scene.Commit("Open") && !scene.Commit("Nothing"));

    AnimatorController& c = *controller;
    const Shared<AnimationClip> run = c.FindClip("Run");
    const auto armKeys = [&run]() {
        return run->FindTrack("Arm", "Transform.Position");
    };
    const std::vector<std::function<void()>> edits = {
        [&] { c.CreateClip("New"); },
        [&] { run->SetName("Sprint"); },
        [&] { run->SetWrapMode(AnimationWrapMode::Once); },
        [&] { run->SetLength(4); },
        [&] { c.RemoveClip(c.FindClip("Idle").get()); }, // The state that played it plays nothing
        [&] { run->AddTrack("Leg", "Transform.Scale"); },
        [&] { armKeys()->RecordKey(*hero->FindChild("Arm"), 0.5f, KeyInterpolationSpec::Linear); },
        [&] { armKeys()->SetKeyInterpolation(1, KeyInterpolationSpec::EaseOut); },
        [&] { AnimationEditing::MoveKey(*armKeys(), 1, 1.7f); },
        [&] { armKeys()->RemoveKey(0); },
        [&] { run->RemoveTrack(armKeys()); },
        [&] { c.AddState("Fall", c.CreateClip("Fall")); },
        [&] { CHECK(AnimationEditing::RenameState(c, 0, "Stand")); },
        [&] { c.GetState(0)->Speed = 0.5f; },
        [&] { c.GetState(0)->Clip = run; },
        [&] { c.SetDefaultState(3); },
        [&] { c.AddTransition(3, 0); },
        [&] { c.GetTransitions(3)->front().Duration = 1; },
        [&] { c.GetTransitions(3)->front().AddCondition(AnimatorConditionSpec::If, "Grounded"); },
        [&] { c.GetTransitions(3)->front().RemoveCondition(0); },
        [&] { c.RemoveTransition(3, 0); },
        [&] { c.RemoveState(1); },
        [&] { c.AddParameter("Lives", AnimatorParameterSpec::Int); },
        [&] { CHECK(c.RenameParameter(0, "Pace")); }, // In the conditions too
        [&] { c.SetParameterDefault(0, AnimatorParameterValue::MakeFloat(8)); },
        [&] { c.RemoveParameter("Pace"); },
    };
    std::vector<std::string> states = {DescribeController(c)};
    for (const std::function<void()>& edit : edits)
    {
        edit();
        CHECK(scene.Commit("Edit") && !scene.Commit("Nothing"));
        states.push_back(DescribeController(c));
        CHECK(states.back() != states[states.size() - 2]);
        CHECK(scene.Undo() && DescribeController(c) == states[states.size() - 2]);
        CHECK(scene.Redo() && DescribeController(c) == states.back());
    }
    for (size_t i = states.size() - 1; i > 0; --i)
    {
        CHECK(scene.Undo() && DescribeController(c) == states[i - 1]);
    }
    for (size_t i = 1; i < states.size(); ++i)
    {
        CHECK(scene.Redo() && DescribeController(c) == states[i]);
    }
    CHECK(scene.Removed.empty() && hero->GetComponent<AnimatorComponent>()->GetController() == controller);
}

static void TestSceneHistoryDeleteAnimatedNode()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    scene.Add("Arm", {}, hero);
    hero->AddComponent<AnimatorComponent>(MakeFullController());
    CHECK(scene.Commit("Open"));
    const auto describe = [&scene]() {
        const Node* node = scene.Root->FindChild("Hero");
        const auto* animator = node != nullptr ? node->GetComponent<AnimatorComponent>() : nullptr;
        return animator != nullptr ? DescribeController(*animator->GetController()) : std::string();
    };
    const std::string opened = describe();
    hero->GetComponent<AnimatorComponent>()->GetController()->GetClips()[0]->SetLength(9);
    const std::string edited = describe();
    CHECK(scene.Commit("Change Length"));
    scene.Root->DestroyChild(hero);
    CHECK(scene.Commit("Delete Hero"));

    CHECK(scene.Undo() && describe() == edited);
    CHECK(scene.History.GetUndoName() == "Change Length");
    CHECK(scene.Undo() && describe() == opened);
    CHECK(scene.Redo() && describe() == edited && scene.Redo() && scene.GetTree().empty());

    // An edit right after the node came back is seen
    CHECK(scene.Undo());
    hero = scene.Root->FindChild("Hero");
    CHECK(hero != nullptr);
    if (hero != nullptr)
    {
        hero->GetComponent<AnimatorComponent>()->GetController()->GetClips()[0]->SetLength(10);
        CHECK(scene.Commit("Change Length again") && scene.Undo() && describe() == edited);

        // So is one that goes with the node in the same step
        hero->GetComponent<AnimatorComponent>()->GetController()->GetClips()[0]->SetLength(11);
        scene.Root->DestroyChild(hero);
        CHECK(scene.Commit("Edit and delete") && scene.Undo() && describe() == edited);
        CHECK(!scene.Commit("Nothing"));
    }
}

static void TestSceneHistoryRenameAnimatedNode()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    Node* arm = scene.Add("Arm", {}, hero);
    const Shared<AnimatorController> controller = MakeFullController();
    hero->AddComponent<AnimatorComponent>(controller);
    CHECK(scene.Commit());
    const auto getPath = [&controller]() {
        return controller->GetClips()[1]->GetTracks()[0]->GetTargetPath();
    };
    TrackTargets targets(*arm);
    arm->SetName("Wing");
    targets.Follow();
    CHECK(getPath() == "Wing" && scene.Commit("Rename"));
    CHECK(scene.Undo() && arm->GetName() == "Arm" && getPath() == "Arm" && scene.History.GetUndoName() == "Edit");
    CHECK(scene.Redo() && arm->GetName() == "Wing" && getPath() == "Wing");
}

// Add Key takes the value a node has while it is posed; the node itself isn't edited by it.
static void TestSceneHistoryAddKeyWhilePosing()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    const Node* arm = scene.Add("Arm", {100, 0, 0}, hero);
    AnimatorComponent* animator = AnimationEditing::AddDefaultAnimator(*hero);
    AnimationClip& clip = *animator->GetController()->GetClips().front();
    AnimationTrack<glm::vec3>* track = clip.AddTrack<glm::vec3>("Arm", "Transform.Position");
    track->AddKey(0, {3, 0, 0});
    CHECK(scene.Commit());

    animator->PreviewClip(clip, 0);
    arm->GetComponent<TransformComponent>()->SetPosition({4, 0, 0});
    CHECK(track->RecordKey(*arm, 1, KeyInterpolationSpec::Linear));
    CHECK(scene.Commit("Add Key"));
    animator->Stop(); // Undo comes after it
    CHECK(scene.GetX("Arm") == 100 && !scene.Commit("Stop"));
    CHECK(scene.Undo() && clip.GetTracks().front()->GetKeyCount() == 1 && scene.GetX("Arm") == 100);
    CHECK(scene.Redo() && clip.GetTracks().front()->GetKeyCount() == 2 && scene.GetX("Arm") == 100);
    animator->PreviewClip(clip, 1);
    CHECK(scene.GetX("Arm") == 4);
}

// The steps keep the controllers they need, and only those.
static void TestSceneHistoryFreesControllers()
{
    RecordedScene scene;
    Node* hero = scene.Add("Hero", {});
    hero->AddComponent<AnimatorComponent>(MakeFullController());
    CHECK(scene.Commit());
    const std::weak_ptr<AnimatorController> controller = hero->GetComponent<AnimatorComponent>()->GetController();
    const std::weak_ptr<AnimationClip> clip = controller.lock()->GetClips()[0];
    scene.Root->DestroyChild(hero);
    CHECK(scene.Commit("Delete") && !controller.expired());
    scene.History.Reset(*scene.Root);
    CHECK(controller.expired() && clip.expired());

    // The steps that were undone go when there is a new edit, and so does what only they knew
    hero = scene.Add("Hero", {});
    CHECK(scene.Commit("Create"));
    hero->AddComponent<AnimatorComponent>(MakeFullController());
    const std::weak_ptr<AnimatorController> undone = hero->GetComponent<AnimatorComponent>()->GetController();
    const std::weak_ptr<AnimationClip> undoneClip = undone.lock()->GetClips()[0];
    CHECK(scene.Commit("Add Animator") && scene.Undo() && !undone.expired());
    hero->SetName("Villain");
    CHECK(scene.Commit("Rename") && undone.expired());
    CHECK(!scene.Commit("Nothing") && undoneClip.expired());

    // Nothing is left when the program ends
    hero->AddComponent<AnimatorComponent>(MakeFullController());
    const std::weak_ptr<AnimationClip> last = hero->GetComponent<AnimatorComponent>()->GetController()->GetClips()[0];
    CHECK(scene.Commit("Add Animator"));
    scene.Root->DestroyChildren();
    scene.History.Clear();
    CHECK(last.expired());
}

// A track finds its node by name: it gets the new names, or the rename is refused.
static void TestTrackTargetsRename()
{
    const auto rename = [](Node& node, const char* name) {
        TrackTargets targets(node);
        node.SetName(name);
        const size_t lost = targets.GetLostCount();
        targets.Follow();
        return lost;
    };
    {
        const AnimatedHero hero;
        const CoreEngine::IAnimationTrack* headTrack = hero.Clip->AddTrack("Head", "Transform.Position");
        CHECK(rename(*hero.Body, "Torso") == 0);
        CHECK(hero.ArmTrack->GetTargetPath() == "Torso/Arm" && hero.Finds(*hero.ArmTrack, hero.Arm));
        CHECK(headTrack->GetTargetPath() == "Head");

        // The paths start at the animator: its own name isn't in them
        CHECK(rename(*hero.Hero, "Boss") == 0);
        CHECK(hero.ArmTrack->GetTargetPath() == "Torso/Arm" && hero.Finds(*hero.ArmTrack, hero.Arm));
    }
    {
        // An animator further up has tracks on the node too
        const AnimatedHero hero;
        const Shared<CoreEngine::AnimatorController> scene =
            AnimationEditing::AddDefaultAnimator(*hero.Root)->GetController();
        const CoreEngine::IAnimationTrack* far =
            scene->GetClips().front()->AddTrack("Hero/Body/Arm", "Transform.Scale");
        CHECK(rename(*hero.Arm, "Left Arm") == 0);
        CHECK(hero.ArmTrack->GetTargetPath() == "Body/Left Arm" && far->GetTargetPath() == "Hero/Body/Left Arm");
        CHECK(rename(*hero.Hero, "Boss") == 0);
        CHECK(hero.ArmTrack->GetTargetPath() == "Body/Left Arm" && far->GetTargetPath() == "Boss/Body/Left Arm");
    }
    ECS::Shutdown();
}

static void TestTrackTargetsRenameLosesTrack()
{
    const auto countLost = [](Node& node, const char* name) {
        const std::string before = node.GetName();
        TrackTargets targets(node);
        node.SetName(name);
        const size_t lost = targets.GetLostCount();
        targets.Follow(); // Changes nothing about the lost ones
        node.SetName(before);
        return lost;
    };
    {
        const AnimatedHero hero;
        Node* first = hero.Body->GetChild(0);
        Node* second = hero.Body->CreateChild("Hand");
        CHECK(first == hero.Arm);
        CHECK(countLost(*hero.Arm, "L/R") == 1); // '/' separates the names of a path
        CHECK(hero.ArmTrack->GetTargetPath() == "Body/Arm" && hero.Finds(*hero.ArmTrack, hero.Arm));

        // Of two siblings with one name the first is found: a later one may take the name, an earlier one may not
        const CoreEngine::IAnimationTrack* handTrack = hero.Clip->AddTrack("Body/Hand", "Transform.Position");
        CHECK(countLost(*second, "Arm") == 1); // Its own track would move the arm
        CHECK(countLost(*first, "Hand") == 1); // It would get the track of the hand
        CHECK(hero.Finds(*hero.ArmTrack, first) && hero.Finds(*handTrack, second));
        hero.Clip->RemoveTrack(handTrack);
        CHECK(countLost(*second, "Arm") == 0);
        CHECK(hero.Finds(*hero.ArmTrack, first));
    }
    {
        // The same with a node no track moves: it would take the arm's
        const AnimatedHero hero;
        CHECK(countLost(*hero.Head, "Body") == 1);
        CHECK(hero.ArmTrack->GetTargetPath() == "Body/Arm");
    }
    ECS::Shutdown();
}

// A name that gives a track without a node one is how such a clip is repaired.
static void TestTrackTargetsRepair()
{
    {
        const AnimatedHero hero;
        const CoreEngine::IAnimationTrack* legTrack = hero.Clip->AddTrack("Leg", "Transform.Position");
        {
            TrackTargets targets(*hero.Head);
            hero.Head->SetName("Leg");
            CHECK(targets.GetLostCount() == 0);
            targets.Follow();
        }
        CHECK(hero.Finds(*legTrack, hero.Head) && legTrack->GetTargetPath() == "Leg");
        hero.Head->SetName("Head");

        // Not when the node has a track for that property: the clip would have two
        const CoreEngine::IAnimationTrack* headTrack = hero.Clip->AddTrack("Head", "Transform.Position");
        TrackTargets targets(*hero.Head);
        hero.Head->SetName("Leg");
        CHECK(targets.GetLostCount() == 1);
        targets.Follow();
        CHECK(headTrack->GetTargetPath() == "Head" && legTrack->GetTargetPath() == "Leg");
    }
    ECS::Shutdown();
}

static void TestTrackTargetsReparent()
{
    {
        const AnimatedHero hero;
        const Node* hand = hero.Arm->CreateChild("Hand");
        const CoreEngine::IAnimationTrack* handTrack = hero.Clip->AddTrack("Body/Arm/Hand", "Transform.Position");

        TrackTargets inside(*hero.Arm, hero.Head);
        CHECK(hero.Arm->SetParent(hero.Head));
        CHECK(inside.GetLostCount() == 0);
        inside.Follow();
        CHECK(hero.ArmTrack->GetTargetPath() == "Head/Arm" && handTrack->GetTargetPath() == "Head/Arm/Hand");
        CHECK(hero.Finds(*hero.ArmTrack, hero.Arm) && hero.Finds(*handTrack, hand));

        // Out of the animator: the tracks keep their path, and find the node again when it comes back
        TrackTargets outside(*hero.Arm, hero.Root.get());
        CHECK(hero.Arm->SetParent(hero.Root.get()));
        CHECK(outside.GetLostCount() == 2);
        outside.Follow();
        CHECK(hero.ArmTrack->GetTargetPath() == "Head/Arm" && handTrack->GetTargetPath() == "Head/Arm/Hand");
    }
    {
        // The new parent stands under an animator of its own, which must not lose a track to the node that comes in
        const AnimatedHero hero;
        Node* stranger = hero.Root->CreateChild("Arm");
        TrackTargets targets(*stranger, hero.Body);
        CHECK(stranger->SetParent(hero.Body));
        CHECK(targets.GetLostCount() == 0);
        targets.Follow();
        CHECK(hero.Finds(*hero.ArmTrack, hero.Arm) && hero.ArmTrack->GetTargetPath() == "Body/Arm");
    }
    {
        // A node called like its new sibling: every track ends on its own node, whatever the order
        const AnimatedHero hero;
        Node* outer = hero.Hero->CreateChild("Bone");
        const Node* inner = outer->CreateChild("Bone");
        const CoreEngine::IAnimationTrack* outerTrack = hero.Clip->AddTrack("Bone", "Transform.Position");
        const CoreEngine::IAnimationTrack* innerTrack = hero.Clip->AddTrack("Bone/Bone", "Transform.Position");
        TrackTargets targets(*outer, hero.Body);
        CHECK(outer->SetParent(hero.Body));
        targets.Follow();
        CHECK(hero.Finds(*outerTrack, outer) && hero.Finds(*innerTrack, inner));
    }
    ECS::Shutdown();
}

// The rules behind the fields of a state and of a condition in the Animator panel.
static void TestAnimationEditingStates()
{
    AnimatorController controller("Hero");
    controller.AddState("Idle", controller.CreateClip("Idle"));
    controller.AddState("Run");

    CHECK(AnimationEditing::RenameState(controller, 0, "Stand") && controller.GetStates()[0].Name == "Stand");
    CHECK(AnimationEditing::RenameState(controller, 0, "Stand")); // Its own name isn't taken
    CHECK(!AnimationEditing::RenameState(controller, 0, "Run") && !AnimationEditing::RenameState(controller, 0, ""));
    CHECK(!AnimationEditing::RenameState(controller, 2, "Walk"));
    CHECK(controller.GetStates()[0].Name == "Stand");

    AnimationEditing::CreateStateClip(controller, 1);
    CHECK(controller.GetClips().size() == 2 && controller.GetStates()[1].Clip == controller.GetClips()[1]);
    CHECK(controller.GetClips()[1]->GetName() == "Run");
    AnimationEditing::CreateStateClip(controller, 1); // The name is taken now
    CHECK(controller.GetClips().size() == 3 && controller.GetStates()[1].Clip->GetName() == "Run 1");
    AnimationEditing::CreateStateClip(controller, 2);
    CHECK(controller.GetClips().size() == 3);
}

static void TestAnimationEditingConditions()
{
    AnimatorController controller("Hero");
    controller.AddParameter("Speed", AnimatorParameterSpec::Float);
    controller.AddParameter("Count", AnimatorParameterSpec::Int);
    controller.AddParameter("Grounded", AnimatorParameterSpec::Bool);
    controller.AddState("Idle");
    controller.AddState("Run");
    controller.AddTransition(0, 1);
    controller.AddAnyStateTransition(0);

    AnimatorTransition* transition = AnimationEditing::FindTransition(controller, 0, 0);
    CHECK(transition != nullptr && transition->TargetState == 1);
    if (transition == nullptr)
    {
        return;
    }
    const AnimatorTransition* any = AnimationEditing::FindTransition(controller, AnimatorController::NoIndex, 0);
    CHECK(any != nullptr && any->TargetState == 0);
    CHECK(AnimationEditing::FindTransition(controller, 0, 1) == nullptr);
    CHECK(AnimationEditing::FindTransition(controller, 1, 0) == nullptr);
    CHECK(AnimationEditing::FindTransition(controller, 2, 0) == nullptr);

    transition->AddCondition(AnimatorConditionSpec::Less, "Speed", 0.5f);
    const auto describe = [&] {
        return AnimationEditing::DescribeCondition(*transition->GetConditions()[0]);
    };
    AnimationEditing::SetConditionParameter(*transition, 0, controller.GetParameters()[1]);
    CHECK(describe() == "Count Less 0.5"); // The mode fits an Int too
    AnimationEditing::SetConditionParameter(*transition, 0, controller.GetParameters()[2]);
    CHECK(describe() == "Grounded If");                                                     // It doesn't fit a Bool
    AnimationEditing::SetConditionParameter(*transition, 1, controller.GetParameters()[0]); // No such condition
    CHECK(transition->GetConditions().size() == 1 && describe() == "Grounded If");
}

// Dragging a key on the timeline moves it a step at a time, over the keys in its way.
static void TestAnimationEditingMoveKey()
{
    using CoreEngine::IAnimationTrack;
    CoreEngine::AnimationClip clip("Move");
    auto* track = clip.AddTrack<glm::vec3>("", "Transform.Position");
    CHECK(track != nullptr);
    if (track == nullptr)
    {
        return;
    }
    const auto valueAt = [track](float time) {
        const size_t key = track->FindKey(time);
        return key != IAnimationTrack::NoKey ? track->GetKey(key).Value.x : -1.0f;
    };
    const auto reset = [track]() {
        while (track->GetKeyCount() > 0)
        {
            track->RemoveKey(0);
        }
        track->AddKey(0.0f, glm::vec3(1.0f), CoreEngine::KeyInterpolationSpec::EaseIn);
        track->AddKey(0.5f, glm::vec3(2.0f));
        track->AddKey(1.0f, glm::vec3(3.0f));
    };
    const auto drag = [track](size_t key, int from, int to) { // Hundredths of a second, as the timeline snaps
        for (int step = from; step != to; step += to > from ? 1 : -1)
        {
            key = AnimationEditing::MoveKey(*track, key, static_cast<float>(step + (to > from ? 1 : -1)) / 100.0f);
        }
        return key;
    };

    // Past the key at 0.5 s, which stays as it was; the moved one keeps its value and interpolation
    reset();
    CHECK(drag(0, 0, 60) == 1);
    CHECK(track->GetKeyCount() == 3 && valueAt(0.5f) == 2.0f && valueAt(0.6f) == 1.0f && valueAt(1.0f) == 3.0f);
    CHECK(track->GetKeyInterpolation(1) == CoreEngine::KeyInterpolationSpec::EaseIn);
    // And back again
    CHECK(drag(1, 60, 20) == 0);
    CHECK(track->GetKeyCount() == 3 && valueAt(0.5f) == 2.0f && valueAt(0.2f) == 1.0f);

    // Left on the time of another key: it stays beside it, on the side it came from
    reset();
    CHECK(drag(0, 0, 50) == 0);
    CHECK(track->GetKeyCount() == 3 && valueAt(0.49f) == 1.0f && valueAt(0.5f) == 2.0f);
    reset();
    CHECK(AnimationEditing::MoveKey(*track, 1, -0.3f) == 1); // Before the start is 0 s, where a key is
    CHECK(track->GetKeyCount() == 3 && valueAt(0.0f) == 1.0f && valueAt(0.5f) == 2.0f);
    CHECK(AnimationEditing::MoveKey(*track, 1, 0.5f) == 1); // Where it is already
    CHECK(track->GetKeyCount() == 3 && valueAt(0.5f) == 2.0f);
}

static void TestAnimatorGraphLayout()
{
    const auto controller = std::make_shared<AnimatorController>();
    for (const char* name : {"Idle", "Run", "Jump"})
    {
        controller->AddState(name);
    }
    AnimatorGraphLayout layout;
    const glm::vec2 defaultRun = layout.GetStatePosition(controller, 1);
    CHECK(layout.GetStatePosition(controller, 0) != defaultRun);

    layout.SetStatePosition(controller, 0, glm::vec2(1.0f, 2.0f));
    layout.SetStatePosition(controller, 2, glm::vec2(5.0f, 6.0f));
    layout.SetStatePosition(controller, 9, glm::vec2(7.0f, 8.0f)); // No such state: ignored
    CHECK(layout.GetStatePosition(controller, 0) == glm::vec2(1.0f, 2.0f));
    CHECK(layout.GetStatePosition(controller, 1) == defaultRun);

    // Jump becomes state 1 and keeps its place; a state added later doesn't inherit one
    CHECK(controller->RemoveState(0));
    CHECK(layout.GetStatePosition(controller, 1) == glm::vec2(5.0f, 6.0f));
    controller->AddState("Fall");
    CHECK(layout.GetStatePosition(controller, 2) != glm::vec2(5.0f, 6.0f));

    // Every controller has its own places
    const auto other = std::make_shared<AnimatorController>();
    other->AddState("Idle");
    CHECK(layout.GetStatePosition(other, 0) != glm::vec2(1.0f, 2.0f));
}

static void TestAnimatorSelection()
{
    {
        Unique<Node> root = Node::Create("Scene");
        Node* character = root->CreateChild("Character");
        Node* hand = character->CreateChild("Arm")->CreateChild("Hand");
        Node* other = root->CreateChild("Other");
        AnimationEditing::AddDefaultAnimator(*character);

        AnimatorSelection selection;
        CHECK(selection.GetNode() == nullptr && selection.GetAnimator() == nullptr && selection.GetController() == nullptr);

        // Selecting a child of the animated node follows its animator; the same selection again changes nothing
        CHECK(selection.Follow(hand));
        CHECK(selection.GetNode() == character);
        CHECK(selection.GetAnimator() != nullptr && selection.GetController() != nullptr);
        CHECK(!selection.Follow(character));
        CHECK(selection.Follow(other));
        CHECK(selection.GetNode() == nullptr);
        CHECK(selection.Follow(hand));

        // Removing an unrelated node keeps the selection; removing the animator node or an ancestor clears it
        CHECK(!selection.NodeRemoving(*other));
        CHECK(!selection.NodeRemoving(*hand));
        CHECK(selection.GetNode() == character);
        CHECK(selection.NodeRemoving(*character));
        CHECK(selection.GetNode() == nullptr && selection.GetController() == nullptr);

        CHECK(selection.Follow(hand));
        CHECK(selection.NodeRemoving(*root)); // The whole scene goes (File > New)
        CHECK(selection.GetAnimator() == nullptr);

        // The node can now be destroyed without the selection ever touching it
        root->DestroyChild(character);
        CHECK(!selection.Follow(nullptr));
    }
    ECS::Shutdown();
}


// -----------------------------------------------------------------------------
// NodeBounds / ModelImport (File > Open Model)
// -----------------------------------------------------------------------------

static void TestNodeBounds()
{
    {
        Unique<Node> root = Node::Create("Scene");
        glm::vec3 minimum(7.0f);
        glm::vec3 maximum(7.0f);

        // Nothing to bound: the outputs stay as they were.
        CHECK(!NodeBounds::GetWorldBounds(*root, minimum, maximum));
        CHECK(NearlyEqual(minimum, glm::vec3(7.0f)) && NearlyEqual(maximum, glm::vec3(7.0f)));

        // A moved and scaled cube.
        Node* cube = MakeCube(*root, "Cube", glm::vec3(1.0f, 2.0f, 3.0f));
        cube->GetComponent<TransformComponent>()->SetScale(2.0f);
        CHECK(NodeBounds::GetWorldBounds(*cube, minimum, maximum));
        CHECK(NearlyEqual(minimum, glm::vec3(0.0f, 1.0f, 2.0f)) && NearlyEqual(maximum, glm::vec3(2.0f, 3.0f, 4.0f)));

        // Turned 45 degrees around Y: every vertex is placed, so the box is the turned cube's box.
        cube->GetComponent<TransformComponent>()->SetScale(1.0f);
        cube->GetComponent<TransformComponent>()->SetRotationEuler(glm::vec3(0.0f, glm::radians(45.0f), 0.0f));
        CHECK(NodeBounds::GetWorldBounds(*cube, minimum, maximum));
        CHECK(NearlyEqual(minimum.x, 1.0f - 0.70711f) && NearlyEqual(maximum.z, 3.0f + 0.70711f) && NearlyEqual(maximum.y, 2.5f));

        // A group is bounded by the meshes below it (and its own transform), a disabled mesh doesn't count.
        Node* group = root->CreateChild("Group");
        group->AddComponent<TransformComponent>(glm::vec3(0.0f, 10.0f, 0.0f));
        MakeCube(*group, "A", glm::vec3(-2.0f, 0.0f, 0.0f));
        Node* hidden = MakeCube(*group, "B", glm::vec3(50.0f, 0.0f, 0.0f));
        hidden->GetComponent<MeshComponent>()->SetEnabled(false);
        MakeCube(*group, "C", glm::vec3(2.0f, 0.0f, 0.0f));
        CHECK(NodeBounds::GetWorldBounds(*group, minimum, maximum));
        CHECK(NearlyEqual(minimum, glm::vec3(-2.5f, 9.5f, -0.5f)) && NearlyEqual(maximum, glm::vec3(2.5f, 10.5f, 0.5f)));
        CHECK(!NodeBounds::GetWorldBounds(*root->CreateChild("Empty"), minimum, maximum));
    }
    ECS::Shutdown();
}

static void TestModelImport()
{
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/triangle.gltf").string();
    const std::string lights = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/lights.gltf").string();

    // The name of a model comes from its file name, also with non-ASCII characters.
    CHECK(ModelImport::GetModelName("D:/models/hero.glb") == "hero");
    CHECK(ModelImport::GetModelName("hero.final.fbx") == "hero.final");
    CHECK(ModelImport::GetModelName("D:/models/m\xC3\xB4 h\xC3\xACnh.obj") == "m\xC3\xB4 h\xC3\xACnh");
    CHECK(ModelImport::GetModelName("") == "Model");

    {
        Unique<Node> root = Node::Create("Scene");
        const size_t alive = ECS::EntityManager::GetInstance().GetAliveCount();

        // A model goes under the parent with the given name (or the file's name).
        const ModelImportResult first = ModelImport::Load(file, *root, "hero", nullptr, 1000);
        CHECK(first.Root != nullptr && first.Root->GetName() == "hero" && first.Root->GetParent() == root.get());
        CHECK(first.MeshCount == 1 && first.NodeCount >= 1 && !first.Flattened);
        CHECK(first.VertexCount == 3 && first.TriangleCount == 1); // triangle.gltf: one triangle
        CHECK(ECS::EntityManager::GetInstance().GetAliveCount() >= alive + first.NodeCount);
        const ModelImportResult second = ModelImport::Load(file, *root, "", nullptr, 1000);
        CHECK(second.Root != nullptr && second.Root->GetName() == "triangle");
        CHECK(second.VertexCount == 3 && second.TriangleCount == 1);
        CHECK(root->GetChildCount() == 2); // Models add up: a character plus what is around it

        // The imported meshes are in the scene: the editor can frame them.
        glm::vec3 minimum;
        glm::vec3 maximum;
        CHECK(NodeBounds::GetWorldBounds(*first.Root, minimum, maximum));
        CHECK(NearlyEqual(minimum, glm::vec3(2.0f, 3.0f, 4.0f)) && NearlyEqual(maximum, glm::vec3(4.0f, 5.0f, 4.0f)));

        // Too many entities for the limit: one merged node.
        const ModelImportResult merged = ModelImport::Load(lights, *root, "merged", nullptr, 2);
        CHECK(merged.Root != nullptr && merged.Flattened && merged.NodeCount == 1 + merged.Root->GetChildCount());
        CHECK(root->GetChildCount() == 3);

        // Files that can't be read leave the scene as it was.
        const size_t children = root->GetChildCount();
        const size_t entities = ECS::EntityManager::GetInstance().GetAliveCount();
        CHECK(ModelImport::Load((std::filesystem::path(TEST_ASSET_DIR) / "features/glb/missing.glb").string(), *root, "x", nullptr, 1000).Root == nullptr);
        CHECK(ModelImport::Load((std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/invalid.gltf").string(), *root, "x", nullptr, 1000).Root == nullptr);
        CHECK(ModelImport::Load("", *root, "x", nullptr, 1000).Root == nullptr);
        CHECK(root->GetChildCount() == children && ECS::EntityManager::GetInstance().GetAliveCount() == entities);

        // Deleting the model removes its whole tree.
        root->DestroyChild(first.Root);
        CHECK(root->GetChildCount() == 2);
    }
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------
// ModelImport: one sample file per format (tests/assets/models/<format>/)
// -----------------------------------------------------------------------------

static void TestModelImportFormats()
{
    struct Sample
    {
        const char* File;
        size_t Nodes;
        size_t Meshes;
        size_t Vertices;
        size_t Triangles;
    };

    // Counts of the node tree the importer builds for each file; a change here means the import of that format changed.
    const Sample samples[] = {
        {"glb/TestCharacter.glb", 18, 15, 384, 192},
        {"gltf/Fox.gltf", 27, 1, 1728, 576},
        {"fbx/Wolf_One_fbx7.4_binary.fbx", 71, 5, 23792, 11776}, // 23552 in the file: MeshTangentGenerator splits 240 on mirrored texture seams
        {"fbx/spider.fbx", 22, 19, 4104, 1368},
        {"fbx/cubes_with_mirroring_and_pivot.fbx", 12, 4, 840, 420},
        {"obj/spider.obj", 20, 19, 4104, 1368},
        {"dae/cube_with_2UVs.DAE", 3, 1, 36, 12},
        {"3ds/fels.3ds", 2, 1, 2304, 768},
        {"3ds/cube_with_diffuse_texture.3DS", 2, 1, 36, 12},
        {"stl/Spider_binary.stl", 2, 1, 4104, 1368},
        {"ply/cube_uv.ply", 1, 1, 24, 12},
    };

    Unique<Node> root = Node::Create("Scene");
    const size_t alive = ECS::EntityManager::GetInstance().GetAliveCount();
    for (const Sample& sample : samples)
    {
        const std::string path = (std::filesystem::path(TEST_ASSET_DIR) / "models" / sample.File).string();
        const ModelImportResult result = ModelImport::Load(path, *root, "", nullptr, 100000);
        CHECK(result.Root != nullptr);
        CHECK(!result.Flattened);
        CHECK(result.NodeCount == sample.Nodes);
        CHECK(result.MeshCount == sample.Meshes);
        CHECK(result.VertexCount == sample.Vertices);
        CHECK(result.TriangleCount == sample.Triangles);
        CHECK(result.LoadMilliseconds > 0.0);
    }

    // The same spider in three formats has the same geometry (OBJ and FBX keep its 19 meshes, STL has no materials).
    const auto spider = [&root](const char* file)
    {
        return ModelImport::Load((std::filesystem::path(TEST_ASSET_DIR) / "models" / file).string(), *root, "", nullptr, 100000);
    };
    const ModelImportResult fbx = spider("fbx/spider.fbx");
    const ModelImportResult obj = spider("obj/spider.obj");
    const ModelImportResult stl = spider("stl/Spider_binary.stl");
    CHECK(fbx.VertexCount == obj.VertexCount && obj.VertexCount == stl.VertexCount);
    CHECK(fbx.TriangleCount == obj.TriangleCount && obj.TriangleCount == stl.TriangleCount);
    CHECK(fbx.MeshCount == obj.MeshCount && stl.MeshCount == 1);

    CHECK(root->GetChildCount() == std::size(samples) + 3);
    CHECK(ECS::EntityManager::GetInstance().GetAliveCount() > alive);
    root.reset();
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------
// ViewportPicker
// -----------------------------------------------------------------------------

static void TestViewportPicker()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 0, 10), glm::vec3(0), viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();

        // The far cube is created first: the closest hit wins, not the first in the tree.
        Node* farCube = MakeCube(*root, "Far", glm::vec3(0, 0, -5));
        Node* nearCube = MakeCube(*root, "Near", glm::vec3(0));
        const glm::vec2 center = viewport * 0.5f;

        CHECK(NearlyEqual(ToScreen(camera, glm::vec3(0), viewport).x, center.x) && NearlyEqual(ToScreen(camera, glm::vec3(0), viewport).y, center.y));
        CHECK(ViewportPicker::Pick(*root, camera, center, viewport) == nearCube);
        CHECK(ViewportPicker::Pick(*root, camera, glm::vec2(5.0f, 5.0f), viewport) == nullptr);

        // A disabled mesh can't be picked, an empty viewport picks nothing.
        nearCube->GetComponent<MeshComponent>()->SetEnabled(false);
        CHECK(ViewportPicker::Pick(*root, camera, center, viewport) == farCube);
        nearCube->GetComponent<MeshComponent>()->SetEnabled(true);
        CHECK(ViewportPicker::Pick(*root, camera, center, glm::vec2(0.0f)) == nullptr);

        // The box follows the node's translation and scale (tested in the node's own space).
        const glm::vec2 right = ToScreen(camera, glm::vec3(1.5f, 0, 0), viewport);
        CHECK(ViewportPicker::Pick(*root, camera, right, viewport) == nullptr);
        nearCube->GetComponent<TransformComponent>()->SetScale(glm::vec3(4.0f, 1.0f, 1.0f));
        CHECK(ViewportPicker::Pick(*root, camera, right, viewport) == nearCube);
        // A mesh flattened by a scale of 0 is picked where it is drawn, not everywhere.
        nearCube->GetComponent<TransformComponent>()->SetScale(glm::vec3(1.0f, 1.0f, 0.0f));
        CHECK(ViewportPicker::Pick(*root, camera, center, viewport) == nearCube);
        CHECK(ViewportPicker::Pick(*root, camera, glm::vec2(5.0f, 5.0f), viewport) == nullptr);
        nearCube->GetComponent<TransformComponent>()->SetScale(1.0f);
        nearCube->GetComponent<TransformComponent>()->SetPosition(glm::vec3(3.0f, 0, 0));
        CHECK(ViewportPicker::Pick(*root, camera, ToScreen(camera, glm::vec3(3.0f, 0, 0), viewport), viewport) == nearCube);
        CHECK(ViewportPicker::Pick(*root, camera, center, viewport) == farCube);

        // A child follows its parent.
        Node* parent = root->CreateChild("Parent");
        parent->AddComponent<TransformComponent>(glm::vec3(0.0f, 2.0f, 0.0f));
        Node* child = MakeCube(*parent, "Child", glm::vec3(0.0f, 1.0f, 0.0f));
        CHECK(ViewportPicker::Pick(*root, camera, ToScreen(camera, glm::vec3(0.0f, 3.0f, 0.0f), viewport), viewport) == child);

        // Rays and projection.
        glm::vec3 origin;
        glm::vec3 direction;
        CHECK(!ViewportPicker::GetMouseRay(camera, center, glm::vec2(0.0f, 100.0f), origin, direction));
        CHECK(ViewportPicker::GetMouseRay(camera, center, viewport, origin, direction));
        CHECK(NearlyEqual(glm::length(direction), 1.0f) && NearlyEqual(direction, glm::vec3(0, 0, -1)));

        const glm::vec3 point(1.0f, 2.0f, -3.0f);
        CHECK(ViewportPicker::GetMouseRay(camera, ToScreen(camera, point, viewport), viewport, origin, direction));
        CHECK(glm::length(glm::cross(point - origin, direction)) < 1e-2f); // The ray passes through the point
        glm::vec2 screen;
        CHECK(!ViewportPicker::WorldToScreen(camera, glm::vec3(0, 0, 20), viewport, screen)); // Behind the camera
    }

    // A flat mesh (the ground plane) is hit seen from above; a mesh without a TransformComponent sits at the origin.
    {
        Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 5, 5), glm::vec3(0), viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        Node* ground = root->CreateChild("Ground");
        NodePresets::Apply(*ground, NodePreset::Plane);
        CHECK(ViewportPicker::Pick(*root, camera, viewport * 0.5f, viewport) == ground);

        Node* plain = root->CreateChild("Plain");
        plain->AddComponent<MeshComponent>(MeshPrimitives::MakeCube());
        ground->GetComponent<MeshComponent>()->SetEnabled(false);
        CHECK(ViewportPicker::Pick(*root, camera, viewport * 0.5f, viewport) == plain);
    }
    ECS::Shutdown();
}

// With the camera in the box of a room, what is in the room is picked; the room only where nothing else is hit.
static void TestViewportPickerFromInside()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        const Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 0, 5), glm::vec3(0), viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        const Node* room = MakeCube(*root, "Room", glm::vec3(0));
        room->GetComponent<TransformComponent>()->SetScale(20.0f);
        const Node* chair = MakeCube(*root, "Chair", glm::vec3(0));

        CHECK(ViewportPicker::Pick(*root, camera, viewport * 0.5f, viewport) == chair);
        CHECK(ViewportPicker::Pick(*root, camera, glm::vec2(5.0f, 5.0f), viewport) == room);
    }
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------
// TransformGizmo
// -----------------------------------------------------------------------------

// What the gizmo tests below rely on: a rotation half a degree off is not the same rotation.
static void TestSameRotation()
{
    const glm::vec3 axis(0.0f, 0.0f, 1.0f);
    const glm::quat turn = glm::angleAxis(glm::radians(40.0f), axis);
    CHECK(SameRotation(turn, turn));
    CHECK(SameRotation(turn, -turn)); // The same rotation
    CHECK(!SameRotation(turn, glm::angleAxis(glm::radians(40.5f), axis)));
    CHECK(!SameRotation(turn, glm::angleAxis(glm::radians(41.5f), axis)));
}

static void TestTransformGizmo()
{
    const glm::vec2 viewport(800.0f, 800.0f);
    const glm::vec2 farAway(5.0f, 5.0f);
    {
        Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 0, 10), glm::vec3(0), 1.0f);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();
        Node* target = root->CreateChild("Target");
        target->AddComponent<TransformComponent>();
        Node* withoutTransform = root->CreateChild("Plain");

        TransformGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        CHECK(GetEditorMeshes().size() == 10 && CountEnabledEditorMeshes() == 0); // 3 arrows, 3 scale arrows, 3 rings, 1 cube

        // Size on screen: perspective grows with the distance, orthographic follows the view height.
        const float size = TransformGizmo::GetScreenScale(camera, glm::vec3(0));
        CHECK(NearlyEqual(size, 10.0f * std::tan(glm::radians(30.0f)) * 0.2f));
        CHECK(TransformGizmo::GetScreenScale(camera, glm::vec3(0, 0, -10)) > size);
        {
            Node* orthographic = MakeCamera(*root, glm::vec3(0, 0, 10), glm::vec3(0), 1.0f);
            orthographic->GetComponent<CameraComponent>()->SetOrthographic(8.0f, 0.1f, 100.0f);
            CHECK(NearlyEqual(TransformGizmo::GetScreenScale(*orthographic->GetComponent<CameraComponent>(), glm::vec3(0)), 0.8f));
        }

        // Handles shown for the mode, none without a node or a TransformComponent.
        gizmo.Update(target, camera, farAway, viewport);
        CHECK(gizmo.GetMode() == GizmoMode::Translate && CountEnabledEditorMeshes() == 3);
        gizmo.SetMode(GizmoMode::Rotate);
        gizmo.Update(target, camera, farAway, viewport);
        CHECK(CountEnabledEditorMeshes() == 3);
        gizmo.SetMode(GizmoMode::Scale);
        gizmo.Update(target, camera, farAway, viewport);
        CHECK(CountEnabledEditorMeshes() == 4); // 3 scale arrows + the center cube
        gizmo.Update(nullptr, camera, farAway, viewport);
        CHECK(CountEnabledEditorMeshes() == 0);
        gizmo.Update(withoutTransform, camera, farAway, viewport);
        CHECK(CountEnabledEditorMeshes() == 0);
        CHECK(!gizmo.BeginDrag(farAway)); // Nothing under the mouse

        // --- Translate along X: grab the middle of the red arrow and pull it to x = 3 ---
        gizmo.SetMode(GizmoMode::Translate);
        const glm::vec2 center = ToScreen(camera, glm::vec3(0), viewport);
        const glm::vec2 tip = ToScreen(camera, glm::vec3(size, 0, 0), viewport);
        const glm::vec2 grab = (center + tip) * 0.5f;
        gizmo.Update(target, camera, grab, viewport);
        CHECK(gizmo.BeginDrag(grab) && gizmo.IsDragging());
        gizmo.SetMode(GizmoMode::Rotate); // Refused while dragging
        CHECK(gizmo.GetMode() == GizmoMode::Translate);

        const glm::vec2 destination = ToScreen(camera, glm::vec3(3.0f, 0, 0), viewport);
        TransformComponent* transform = target->GetComponent<TransformComponent>();
        gizmo.Drag(destination, false);
        CHECK(NearlyEqual(transform->GetWorldPosition(), glm::vec3(3.0f - size * 0.5f, 0, 0))); // Keeps the grab offset
        gizmo.Drag(destination, true);
        CHECK(NearlyEqual(transform->GetWorldPosition(), glm::vec3(2.5f, 0, 0))); // Snapped to 0.25
        gizmo.EndDrag();
        CHECK(!gizmo.IsDragging());
        gizmo.SetMode(GizmoMode::Translate);

        // Selecting another node while dragging ends the drag.
        transform->SetPosition(glm::vec3(0));
        gizmo.Update(target, camera, grab, viewport);
        CHECK(gizmo.BeginDrag(grab) && gizmo.IsDragging());
        gizmo.Update(withoutTransform, camera, grab, viewport);
        CHECK(!gizmo.IsDragging());

        // --- Rotate around Z: a point of the blue ring, turned a quarter ---
        gizmo.SetMode(GizmoMode::Rotate);
        transform->SetPosition(glm::vec3(0));
        const float h = size * 0.7071f;
        const glm::vec2 ringPoint = ToScreen(camera, glm::vec3(-h, h, 0), viewport);
        gizmo.Update(target, camera, ringPoint, viewport);
        CHECK(gizmo.BeginDrag(ringPoint));
        gizmo.Drag(ToScreen(camera, glm::vec3(-h, -h, 0), viewport), false); // 135 deg -> 225 deg
        CHECK(SameRotation(transform->GetWorldRotation(), glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1))));
        const glm::vec2 fortyDegrees = ToScreen(camera, size * glm::vec3(std::cos(glm::radians(175.0f)), std::sin(glm::radians(175.0f)), 0.0f), viewport);
        gizmo.Drag(fortyDegrees, true);
        CHECK(SameRotation(transform->GetWorldRotation(), glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 0, 1)))); // 40 snapped to 15 steps
        gizmo.Drag(fortyDegrees, false);
        CHECK(SameRotation(transform->GetWorldRotation(), glm::angleAxis(glm::radians(40.0f), glm::vec3(0, 0, 1))));
        gizmo.EndDrag();

        // --- Scale: the center cube scales uniformly, an arrow one axis ---
        gizmo.SetMode(GizmoMode::Scale);
        transform->SetRotation(glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        transform->SetScale(1.0f);
        gizmo.Update(target, camera, center, viewport);
        CHECK(gizmo.BeginDrag(center));
        gizmo.Drag(center + glm::vec2(100.0f, 0.0f), false);
        CHECK(NearlyEqual(transform->GetScale(), glm::vec3(2.0f)));
        gizmo.Drag(center + glm::vec2(-500.0f, 0.0f), false);
        CHECK(NearlyEqual(transform->GetScale(), glm::vec3(0.01f), 1e-4f)); // Never zero or negative
        gizmo.EndDrag();

        transform->SetScale(1.0f);
        gizmo.Update(target, camera, grab, viewport);
        CHECK(gizmo.BeginDrag(grab));
        gizmo.Drag(ToScreen(camera, glm::vec3(2.0f * size, 0, 0), viewport), false); // The mouse is 4 times farther along the axis than at the grab
        CHECK(NearlyEqual(transform->GetScale(), glm::vec3(4.0f, 1.0f, 1.0f)));
        gizmo.EndDrag();

        // --- A child of a scaled and moved parent: the node still goes where the mouse says (world space) ---
        Node* parent = root->CreateChild("Parent");
        parent->AddComponent<TransformComponent>(glm::vec3(1.0f, 0.0f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::vec3(2.0f));
        Node* child = parent->CreateChild("Child");
        TransformComponent* childTransform = child->AddComponent<TransformComponent>(glm::vec3(0.5f, 0.0f, 0.0f)); // World (2, 0, 0)
        CHECK(NearlyEqual(childTransform->GetWorldPosition(), glm::vec3(2.0f, 0, 0)));

        gizmo.SetMode(GizmoMode::Translate);
        const float childSize = TransformGizmo::GetScreenScale(camera, glm::vec3(2.0f, 0, 0));
        const glm::vec2 childGrab = (ToScreen(camera, glm::vec3(2.0f, 0, 0), viewport) + ToScreen(camera, glm::vec3(2.0f + childSize, 0, 0), viewport)) * 0.5f;
        gizmo.Update(child, camera, childGrab, viewport);
        CHECK(gizmo.BeginDrag(childGrab));
        gizmo.Drag(ToScreen(camera, glm::vec3(5.0f, 0, 0), viewport), false);
        CHECK(NearlyEqual(childTransform->GetWorldPosition(), glm::vec3(5.0f - childSize * 0.5f, 0, 0)));
        CHECK(NearlyEqual(childTransform->GetPosition().x, (childTransform->GetWorldPosition().x - 1.0f) / 2.0f)); // Local = inverse of the parent
        gizmo.EndDrag();
    }
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------
// SelectionBoundsGizmo / LightGizmo
// -----------------------------------------------------------------------------

static void GetBounds(const MeshComponent& mesh, glm::vec3& minimum, glm::vec3& maximum)
{
    minimum = glm::vec3(std::numeric_limits<float>::max());
    maximum = glm::vec3(std::numeric_limits<float>::lowest());
    for (const glm::vec3& position : mesh.GetMeshData().Positions)
    {
        minimum = glm::min(minimum, position);
        maximum = glm::max(maximum, position);
    }
}

static void TestSelectionBoundsGizmo()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 0, 10), glm::vec3(0), viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();

        SelectionBoundsGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        const std::vector<MeshComponent*> meshes = GetEditorMeshes();
        CHECK(meshes.size() == 1 && !meshes[0]->IsEnabled());
        const MeshComponent& bounds = *meshes[0];
        const float tolerance = 0.05f; // The edges are tubes about 1 pixel wide
        glm::vec3 minimum;
        glm::vec3 maximum;

        // A node with a mesh: its own box, turned and scaled with it (12 edges of 8 vertices).
        Node* cube = MakeCube(*root, "Cube", glm::vec3(1.0f, 0.0f, 0.0f));
        cube->GetComponent<TransformComponent>()->SetScale(glm::vec3(2.0f, 1.0f, 1.0f));
        gizmo.Update(cube, camera, viewport);
        CHECK(bounds.IsEnabled() && bounds.GetVertexCount() == 96 && bounds.GetIndexCount() == 288);
        GetBounds(bounds, minimum, maximum);
        CHECK(NearlyEqual(minimum, glm::vec3(0.0f, -0.5f, -0.5f), tolerance) && NearlyEqual(maximum, glm::vec3(2.0f, 0.5f, 0.5f), tolerance));

        // A group (an imported model's root): the world box around the meshes below it.
        Node* group = root->CreateChild("Group");
        group->AddComponent<TransformComponent>(glm::vec3(0.0f, 1.0f, 0.0f));
        MakeCube(*group, "Left", glm::vec3(-3.0f, 0.0f, 0.0f));
        MakeCube(*group, "Right", glm::vec3(3.0f, 0.0f, 0.0f));
        gizmo.Update(group, camera, viewport);
        CHECK(bounds.IsEnabled());
        GetBounds(bounds, minimum, maximum);
        CHECK(NearlyEqual(minimum, glm::vec3(-3.5f, 0.5f, -0.5f), tolerance) && NearlyEqual(maximum, glm::vec3(3.5f, 1.5f, 0.5f), tolerance));

        // Nothing to bound: hidden.
        gizmo.Update(nullptr, camera, viewport);
        CHECK(!bounds.IsEnabled());
        gizmo.Update(group, camera, viewport);
        CHECK(bounds.IsEnabled());
        gizmo.Update(group, camera, glm::vec2(800.0f, 0.0f));
        CHECK(!bounds.IsEnabled());
        Node* empty = root->CreateChild("Empty");
        gizmo.Update(empty, camera, viewport);
        CHECK(!bounds.IsEnabled());
        gizmo.Update(cube, camera, viewport);
        cube->GetComponent<MeshComponent>()->SetEnabled(false);
        gizmo.Update(cube, camera, viewport);
        CHECK(!bounds.IsEnabled());
    }
    ECS::Shutdown();
}

static void TestLightGizmo()
{
    const glm::vec2 viewport(800.0f, 600.0f);
    {
        Unique<Node> root = Node::Create("Scene");
        const Node* cameraNode = MakeCamera(*root, glm::vec3(0, 0, 10), glm::vec3(0), viewport.x / viewport.y);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();

        LightGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        const std::vector<MeshComponent*> meshes = GetEditorMeshes();
        CHECK(meshes.size() == 1 && !meshes[0]->IsEnabled());
        const MeshComponent& rays = *meshes[0];
        const TransformComponent* gizmoTransform = ECS::ComponentManager::GetInstance().GetComponentByEntityID<TransformComponent>(rays.GetOwner());
        CHECK(gizmoTransform != nullptr);

        Node* sun = root->CreateChild("Sun");
        NodePresets::Apply(*sun, NodePreset::DirectionalLight);
        Node* bulb = root->CreateChild("Bulb");
        NodePresets::Apply(*bulb, NodePreset::PointLight);
        Node* spot = root->CreateChild("Spot");
        NodePresets::Apply(*spot, NodePreset::SpotLight);
        Node* cube = MakeCube(*root, "Cube", glm::vec3(0));

        // Directional and spot lights have a direction to show; the gizmo sits on the light and points like it.
        gizmo.Update(sun, camera);
        CHECK(rays.IsEnabled());
        CHECK(NearlyEqual(gizmoTransform->GetWorldPosition(), sun->GetComponent<TransformComponent>()->GetWorldPosition()));
        CHECK(NearlyEqual(gizmoTransform->GetForward(), sun->GetComponent<TransformComponent>()->GetForward()));
        gizmo.Update(spot, camera);
        CHECK(rays.IsEnabled() && NearlyEqual(gizmoTransform->GetForward(), glm::vec3(0.0f, -1.0f, 0.0f)));

        // Under a mirrored parent the rays follow the light, not only its rotation.
        Node* mirrored = root->CreateChild("Mirrored");
        mirrored->AddComponent<TransformComponent>()->SetScale(glm::vec3(1.0f, -1.0f, 1.0f));
        CHECK(spot->SetParent(mirrored, false));
        gizmo.Update(spot, camera);
        CHECK(NearlyEqual(gizmoTransform->GetForward(), glm::vec3(0.0f, 1.0f, 0.0f)));

        // A point light has no direction, other nodes are no light, a disabled light shows nothing.
        gizmo.Update(bulb, camera);
        CHECK(!rays.IsEnabled());
        gizmo.Update(cube, camera);
        CHECK(!rays.IsEnabled());
        gizmo.Update(nullptr, camera);
        CHECK(!rays.IsEnabled());
        gizmo.Update(sun, camera);
        CHECK(rays.IsEnabled());
        sun->GetComponent<DirectionalLightComponent>()->SetEnabled(false);
        gizmo.Update(sun, camera);
        CHECK(!rays.IsEnabled());
    }
    ECS::Shutdown();
}

static void TestTextureLibrary()
{
    TextureLibrary textures;
    CHECK(textures.Load("") == nullptr);
    CHECK(textures.GetPath(nullptr).empty());
    CHECK(textures.GetResourceManager() == nullptr); // no renderer in this headless test
    textures.Clear();
}

// A resource manager that only hands out one texture and remembers what it was asked for (no GL).
class FakeTexture : public ITexture
{
public:
    void Config(const TextureConfiguration&) override {}
    void SetTexture(const std::string&, unsigned int, IShader*) override { }
    TextureID GetTextureId() const override { return 1; }
};

class FakeResources : public BaseResourceManager
{
public:
    FakeTexture Texture;
    std::vector<std::string> Files;
    int FromMemoryCount = 0;

    IVertexBuffer* GetVertexBuffer(VertexBufferID) override { return nullptr; }
    IIndexBuffer* GetIndexBuffer(IndexBufferID) override { return nullptr; }
    IShader* GetShader(ShaderID) override { return nullptr; }
    ITexture* GetTexture(TextureID) override { return nullptr; }
    ICubeMap* GetCubeMap(CubeMapID) override { return nullptr; }
    IUniformBuffer* GetUniformBuffer(UniformBufferID) override { return nullptr; }
    IVertexBuffer* CreateVertexBuffer() override { return nullptr; }
    IIndexBuffer* CreateIndexBuffer() override { return nullptr; }
    IShader* CreateShaderFromSources(const std::string&, const std::string&) override { return nullptr; }
    IShader* CreateShaderFromFiles(const std::string&, const std::string&) override { return nullptr; }
    ITexture* CreateTexture(const std::string& file, TextureColorSpace, const TextureConfiguration&) override
    {
        Files.push_back(file);
        return &Texture;
    }
    ITexture* CreateTextureFromMemory(
        const unsigned char*, unsigned int, TextureColorSpace, const TextureConfiguration&
    ) override
    {
        ++FromMemoryCount;
        return &Texture;
    }
    ICubeMap* CreateCubeMap(const CubemapTextureFiles&) override { return nullptr; }
    ICubeMap* CreateCubeMapFromFile(const std::string&) override { return nullptr; }
    ICubeMap* CreateCubeMapFromFaces(const CubeMapFaceImages&) override { return nullptr; }
    IUniformBuffer* CreateUniformBuffer() override { return nullptr; }
    ICubeMap* CreateCubeMapFromHdrFaces(const CubeMapHdrFaces&) override { return nullptr; }
    ICubeMap* CreatePrefilteredCubeMap(ICubeMap&) override { return nullptr; }
    ITexture* CreateFloatTexture(unsigned int, unsigned int, const float*) override { return nullptr; }
};

// A texture made elsewhere (the model importer asks the resource manager itself) is found by GetPath once registered.
static void TestTextureLibraryRegister()
{
    TextureLibrary textures;
    FakeTexture first;
    FakeTexture second;

    CHECK(textures.GetPath(&first).empty());
    textures.Register(&first, {.Source = "D:/models/wood.png"});
    CHECK(textures.GetPath(&first) == "D:/models/wood.png");
    CHECK(textures.GetPath(&second).empty());

    // The source it already knows stays; a null texture or an empty source is ignored
    textures.Register(&first, {.Source = "other.png"});
    CHECK(textures.GetPath(&first) == "D:/models/wood.png");
    textures.Register(nullptr, {.Source = "none.png"});
    textures.Register(&second, {});
    CHECK(textures.GetPath(&second).empty());

    textures.Clear();
    CHECK(textures.GetPath(&first).empty());
}

// The library also keeps what an export needs and a texture can't give back: the bytes of an embedded image, the sampler.
static void TestTextureLibraryOrigin()
{
    TextureLibrary textures;
    FakeTexture known;
    FakeTexture unknown;
    TextureOrigin origin;
    origin.Source = "embedded image 0";
    origin.EmbeddedBytes = std::make_shared<const std::vector<unsigned char>>(std::vector<unsigned char>{1, 2, 3});
    origin.Sampler.WrapSMethod = WrapMethod::ClampToEdge;

    textures.Register(&known, origin);
    CHECK(textures.GetPath(&known) == "embedded image 0");
    CHECK(textures.GetOrigin(&known).EmbeddedBytes == origin.EmbeddedBytes);
    CHECK(textures.GetOrigin(&known).Sampler.WrapSMethod == WrapMethod::ClampToEdge);
    for (const ITexture* texture : {static_cast<const ITexture*>(&unknown), static_cast<const ITexture*>(nullptr)})
    {
        CHECK(textures.GetOrigin(texture).EmbeddedBytes == nullptr);
        CHECK(textures.GetOrigin(texture).Sampler.WrapSMethod == TextureConfiguration().WrapSMethod);
    }

    // What it already knows stays, as with the source
    textures.Register(&known, {.Source = "other.png"});
    CHECK(textures.GetPath(&known) == "embedded image 0" && textures.GetOrigin(&known).EmbeddedBytes == origin.EmbeddedBytes);

    textures.Clear();
    CHECK(textures.GetOrigin(&known).EmbeddedBytes == nullptr);
}

// The normal map of a material is reported too, so the Inspector shows its file.
static void TestModelImportNormalTexture()
{
    {
        Unique<Node> root = Node::Create("Scene");
        FakeResources resources;
        const ModelImportResult result = ModelImport::Load((std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/normal_map.gltf").string(), *root, "", &resources, 1000);
        CHECK(result.Root != nullptr && result.Textures.size() == 1);
        if (result.Textures.size() == 1)
        {
            CHECK(result.Textures[0].Texture == &resources.Texture);
            CHECK(std::filesystem::path(result.Textures[0].Origin.Source).filename() == "normal_tilt.png");
        }
    }
    ECS::Shutdown();
}

// The colors of a PBR material are linear: the color picker shows them as the PBR shader encodes them.
static void TestDisplayColor()
{
    const ColorRGBA shown = DisplayColor::FromLinear(ColorRGBA(1.0f, 0.2176376f, 0.0f, 0.3f));
    CHECK(
        NearlyEqual(shown.Red, 1.0f) && NearlyEqual(shown.Green, 0.5f) && NearlyEqual(shown.Blue, 0.0f) &&
        shown.Alpha == 0.3f
    );
    const ColorRGBA linear = DisplayColor::ToLinear(ColorRGBA(1.0f, 0.5f, 0.0f, 0.3f));
    CHECK(
        NearlyEqual(linear.Red, 1.0f) && NearlyEqual(linear.Green, 0.2176376f) && NearlyEqual(linear.Blue, 0.0f) &&
        linear.Alpha == 0.3f
    );

    // The picker holds bytes: a picked color comes back as it was
    int changed = 0;
    for (int byte = 0; byte < 256; ++byte)
    {
        const float picked = static_cast<float>(byte) / 255.0f;
        const ColorRGBA back = DisplayColor::FromLinear(DisplayColor::ToLinear(ColorRGBA(picked, picked, picked)));
        changed += std::lround(back.Red * 255.0f) == byte ? 0 : 1;
    }
    CHECK(changed == 0);

    // Animations may bring a color below zero, which has no power
    CHECK(DisplayColor::FromLinear(ColorRGBA(-1.0f, 0.0f, 0.0f)).Red == 0.0f);
}

// File > Open Model reports the textures of the materials and where each came from (shown by the Inspector).
static void TestModelImportTextures()
{
    const auto asset = [](const char* name) { return (std::filesystem::path(TEST_ASSET_DIR) / name).string(); };
    {
        Unique<Node> root = Node::Create("Scene");
        FakeResources resources;

        // A texture file next to the model: the path it was loaded from
        const ModelImportResult textured = ModelImport::Load(asset("features/gltf/textured.gltf"), *root, "", &resources, 1000);
        CHECK(textured.Root != nullptr && textured.Textures.size() == 1);
        if (textured.Textures.size() == 1)
        {
            CHECK(textured.Textures[0].Texture == &resources.Texture);
            CHECK(std::filesystem::path(textured.Textures[0].Origin.Source).filename() == "texture.png");
            CHECK(std::filesystem::exists(std::filesystem::path(textured.Textures[0].Origin.Source)));
            CHECK(resources.Files.size() == 1 && resources.Files[0] == textured.Textures[0].Origin.Source);
        }

        // An image embedded in the model: a label ("embedded image 0"), not a file
        const ModelImportResult embedded = ModelImport::Load(asset("features/glb/embedded.glb"), *root, "", &resources, 1000);
        CHECK(embedded.Root != nullptr && embedded.Textures.size() == 1 && resources.FromMemoryCount == 1);
        if (embedded.Textures.size() == 1)
        {
            CHECK(embedded.Textures[0].Texture == &resources.Texture);
            const std::string& label = embedded.Textures[0].Origin.Source;
            CHECK(label == "embedded image 0");
            // No character a file name can't have: the file field of the property grid refuses them
            CHECK(label.find_first_of("\\/:*?\"<>|") == std::string::npos);
        }

        // Materials sharing a texture list it once
        const ModelImportResult shared = ModelImport::Load(asset("features/glb/shared-image.glb"), *root, "", &resources, 1000);
        CHECK(shared.Root != nullptr && shared.Textures.size() == 1);

        // Nothing to report without textures, or without a resource manager (they are skipped)
        CHECK(ModelImport::Load(asset("features/gltf/triangle.gltf"), *root, "", &resources, 1000).Textures.empty());
        const ModelImportResult skipped = ModelImport::Load(asset("features/gltf/textured.gltf"), *root, "", nullptr, 1000);
        CHECK(skipped.Root != nullptr && skipped.Textures.empty());

        // The registered sources are what the material inspector shows
        TextureLibrary library;
        for (const auto& [texture, origin] : textured.Textures)
        {
            library.Register(texture, origin);
        }
        Node* meshNode = nullptr;
        textured.Root->Traverse([&](Node& node)
        {
            if (meshNode == nullptr && node.HasComponent<MeshMaterialComponent>())
            {
                meshNode = &node;
            }
        });
        CHECK(meshNode != nullptr);
        if (meshNode != nullptr)
        {
            const PbrMaterialData* material =
                meshNode->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PbrMaterialData>();
            CHECK(material != nullptr && material->BaseColorTexture == &resources.Texture);
            CHECK(
                material != nullptr &&
                std::filesystem::path(library.GetPath(material->BaseColorTexture)).filename() == "texture.png"
            );
        }
    }
    ECS::Shutdown();
}

static void TestModelImportWarnings()
{
    Unique<Node> root = Node::Create("Scene");
    const auto load = [&root](const char* file) { return ModelImport::Load((std::filesystem::path(TEST_ASSET_DIR) / file).string(), *root, "", nullptr, 100000); };
    const std::vector<std::string> warnings = load("models/gltf/Fox.gltf").Warnings;
    CHECK(warnings.size() == 1); // its skin isn't read
    CHECK(load("features/gltf/triangle.gltf").Warnings.empty());
}

// -----------------------------------------------------------------------------
// ModelExport (File > Export Scene)
// -----------------------------------------------------------------------------

// Hands out a new texture for every image.
class SeparateTextures : public FakeResources
{
public:
    std::vector<std::unique_ptr<FakeTexture>> Textures;

    ITexture* CreateTexture(const std::string&, TextureColorSpace, const TextureConfiguration&) override
    {
        return Textures.emplace_back(std::make_unique<FakeTexture>()).get();
    }
    ITexture* CreateTextureFromMemory(
        const unsigned char*, unsigned int, TextureColorSpace, const TextureConfiguration&
    ) override
    {
        return Textures.emplace_back(std::make_unique<FakeTexture>()).get();
    }
};

static void TestModelExportScene()
{
    const std::filesystem::path assets = TEST_ASSET_DIR;
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    using Bytes = std::vector<unsigned char>;
    // The bytes of the image each texture of an imported model came from
    const auto readImages = [](const ModelImportResult& model)
    {
        std::vector<Bytes> images;
        for (const auto& [texture, origin] : model.Textures)
        {
            if (origin.EmbeddedBytes != nullptr)
            {
                images.push_back(*origin.EmbeddedBytes);
                continue;
            }
            std::ifstream stream(origin.Source, std::ios::binary);
            images.emplace_back(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        }
        return images;
    };
    {
        SeparateTextures resources;
        TextureLibrary library;
        const Unique<Node> root = Node::Create("Scene");
        std::vector<Bytes> images;
        size_t nodeCount = 0;
        size_t meshCount = 0;
        size_t vertexCount = 0;
        for (const char* file : {"features/glb/embedded.glb", "features/gltf/textured.gltf"})
        {
            const ModelImportResult model = ModelImport::Load((assets / file).string(), *root, "", &resources, 1000);
            CHECK(model.Root != nullptr && model.Textures.size() == 1);
            if (model.Textures.size() != 1)
            {
                return;
            }
            library.Register(model.Textures[0].Texture, model.Textures[0].Origin);
            images.push_back(readImages(model)[0]);
            CHECK(!images.back().empty());
            nodeCount += model.NodeCount;
            meshCount += model.MeshCount;
            vertexCount += model.VertexCount;
        }

        for (const char* name : {"scene.glb", "scene.gltf"})
        {
            const std::string path = (folder / name).string();
            const ModelExportResult saved = ModelExport::Save(path, *root, library);
            CHECK(saved.Succeeded && saved.Warnings.empty());
            CHECK(saved.NodeCount == nodeCount && saved.MeshCount == meshCount);

            const Unique<Node> again = Node::Create("Again");
            const ModelImportResult opened = ModelImport::Load(path, *again, "", &resources, 1000);
            CHECK(opened.Root != nullptr && opened.Warnings.empty());
            CHECK(opened.NodeCount == nodeCount + 1); // the two models get one node above them
            CHECK(opened.MeshCount == meshCount && opened.VertexCount == vertexCount);
            // Both models hold the same image, or each its own: the export writes an image once
            const std::vector<Bytes> openedImages = readImages(opened);
            for (const Bytes& image : images)
            {
                CHECK(std::find(openedImages.begin(), openedImages.end(), image) != openedImages.end());
            }
        }

        CHECK(!ModelExport::Save((folder / "missing" / "scene.glb").string(), *root, library).Succeeded);
        CHECK(!ModelExport::Save("", *root, library).Succeeded);
        const Unique<Node> empty = Node::Create("Empty");
        CHECK(!ModelExport::Save((folder / "empty.glb").string(), *empty, library).Succeeded);

        // Textures the library knows nothing about are left out, with a warning each
        const ModelExportResult untextured = ModelExport::Save((folder / "untextured.glb").string(), *root, TextureLibrary());
        CHECK(untextured.Succeeded && untextured.Warnings.size() == 2);
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

static void TestModelExportAddExtension()
{
    CHECK(ModelExport::AddExtension("D:/scene", ".glb") == "D:/scene.glb");
    CHECK(ModelExport::AddExtension("D:/scene.v2", ".gltf") == "D:/scene.v2.gltf");
    CHECK(ModelExport::AddExtension("D:/scene.gltf", ".glb") == "D:/scene.gltf");
    CHECK(ModelExport::AddExtension("D:/SCENE.GLB", ".gltf") == "D:/SCENE.GLB");
    CHECK(ModelExport::AddExtension("D:/a.glb/scene", ".glb") == "D:/a.glb/scene.glb");
    CHECK(ModelExport::AddExtension("D:/c\xE1\xBA\xA3nh 1", ".glb") == "D:/c\xE1\xBA\xA3nh 1.glb");
}

// -----------------------------------------------------------------------------
// The editor tools on a model imported as a Node tree
// -----------------------------------------------------------------------------

static void TestEditorToolsOnImportedModel()
{
    const glm::vec2 viewport(800.0f, 800.0f);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/triangle.gltf").string();
    Model::AssimpSceneImporter importer(nullptr);
    std::unique_ptr<Model::ImportedScene> scene = importer.ImportScene(file.c_str(), 1000);
    CHECK(scene != nullptr);
    if (scene == nullptr)
    {
        return;
    }

    {
        Unique<Node> root = Node::Create("Scene");
        Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "triangle");
        CHECK(model != nullptr && model->GetParent() == root.get());

        Node* meshNode = nullptr;
        model->Traverse([&](Node& node)
        {
            if (meshNode == nullptr && node.HasComponent<MeshComponent>())
            {
                meshNode = &node;
            }
        });
        CHECK(meshNode != nullptr && meshNode->HasComponent<TransformComponent>() && meshNode->HasComponent<MeshMaterialComponent>());
        if (meshNode == nullptr)
        {
            return;
        }

        // Look at the triangle from the front (it lies in the plane z = 4, between (2,3) and (4,5)).
        const std::vector<glm::vec3> corners = GetWorldPositions(*meshNode);
        CHECK(corners.size() == 3);
        const glm::vec3 centroid = (corners[0] + corners[1] + corners[2]) / 3.0f;
        const Node* cameraNode = MakeCamera(*root, centroid + glm::vec3(0, 0, 16), centroid, 1.0f);
        const CameraComponent& camera = *cameraNode->GetComponent<CameraComponent>();

        // Picking finds the mesh node, not the model root, and misses the empty space around it.
        CHECK(ViewportPicker::Pick(*root, camera, ToScreen(camera, centroid, viewport), viewport) == meshNode);
        CHECK(ViewportPicker::Pick(*root, camera, glm::vec2(5.0f, 5.0f), viewport) == nullptr);

        // The bounds of the model root cover the mesh below it; a mesh node has its own.
        SelectionBoundsGizmo bounds;
        bounds.Create(RendererConfiguration());
        const MeshComponent& boundsMesh = *GetEditorMeshes().front();
        bounds.Update(model, camera, viewport);
        CHECK(boundsMesh.IsEnabled() && boundsMesh.GetVertexCount() > 0 && boundsMesh.GetVertexCount() % 8 == 0);
        bounds.Update(meshNode, camera, viewport);
        CHECK(boundsMesh.IsEnabled());

        // The handles follow a node inside the imported tree; dragging moves it in world space.
        TransformGizmo gizmo;
        gizmo.Create(RendererConfiguration());
        TransformComponent* transform = meshNode->GetComponent<TransformComponent>();
        const glm::vec3 start = transform->GetWorldPosition();
        const float size = TransformGizmo::GetScreenScale(camera, start);
        const glm::vec2 grab = (ToScreen(camera, start, viewport) + ToScreen(camera, start + glm::vec3(size, 0, 0), viewport)) * 0.5f;
        gizmo.Update(meshNode, camera, grab, viewport);
        CHECK(gizmo.BeginDrag(grab));
        gizmo.Drag(ToScreen(camera, start + glm::vec3(2.0f, 0, 0), viewport), false);
        CHECK(NearlyEqual(transform->GetWorldPosition(), start + glm::vec3(2.0f - size * 0.5f, 0, 0), 5e-3f));
        gizmo.EndDrag();

        // Deleting the model leaves no entity of its own behind (only the editor actors stay).
        const size_t alive = ECS::EntityManager::GetInstance().GetAliveCount();
        root->DestroyChild(model);
        CHECK(ECS::EntityManager::GetInstance().GetAliveCount() < alive);
        gizmo.Update(nullptr, camera, grab, viewport);
        CHECK(CountEnabledEditorMeshes() == 1); // Only the selection box (it isn't updated here)
    }
    ECS::Shutdown();
}

// -----------------------------------------------------------------------------

struct TestCase
{
    const char* Name;
    void (*Run)();
};

static void TestFrameStatistics()
{
    FrameStatistics statistics(0.5f);

    // Nothing is reported before the interval is covered.
    CHECK(!statistics.AddFrame(0.1f));
    CHECK(statistics.GetFramesPerSecond() == 0.0f);
    CHECK(!statistics.AddFrame(0.1f));
    CHECK(!statistics.AddFrame(0.1f));
    CHECK(!statistics.AddFrame(0.1f));

    // 5 frames of 0.1 s: 10 FPS, 100 ms.
    CHECK(statistics.AddFrame(0.1f));
    CHECK(NearlyEqual(statistics.GetFramesPerSecond(), 10.0f, 0.01f));
    CHECK(NearlyEqual(statistics.GetFrameMilliseconds(), 100.0f, 0.01f));
    CHECK(statistics.Format() == "10.0 FPS (100.00 ms)");

    // The next report starts from zero; frames of different length are averaged by total time.
    CHECK(!statistics.AddFrame(0.25f));
    CHECK(statistics.AddFrame(0.25f));
    CHECK(NearlyEqual(statistics.GetFramesPerSecond(), 4.0f, 0.01f));

    // A long frame alone covers the interval; a negative one is ignored.
    CHECK(!statistics.AddFrame(-1.0f));
    CHECK(statistics.AddFrame(2.0f));
    CHECK(NearlyEqual(statistics.GetFrameMilliseconds(), 2000.0f, 0.01f));

    // Zero-length frames never divide by zero.
    FrameStatistics idle(0.0f);
    CHECK(!idle.AddFrame(0.0f));
    CHECK(idle.GetFramesPerSecond() == 0.0f);
}

static void TestModelExportNode()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_model_export_node";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        const Unique<Node> root = Node::Create("Scene");
        Node* table = root->CreateChild("table");
        NodePresets::Apply(*table, NodePreset::Cube);
        TransformComponent* tableTransform = table->GetComponent<TransformComponent>();
        tableTransform->SetPosition(glm::vec3(10.0f, 0.0f, -4.0f));
        tableTransform->SetRotationEuler(glm::vec3(0.0f, 0.7f, 0.0f));
        tableTransform->SetScale(glm::vec3(2.0f));
        Node* lamp = table->CreateChild("lamp");
        NodePresets::Apply(*lamp, NodePreset::Sphere);
        lamp->GetComponent<TransformComponent>()->SetPosition(glm::vec3(0.0f, 1.0f, 0.5f));
        NodePresets::Apply(*table->CreateChild("vase"), NodePreset::Cylinder);

        for (const char* name : {"lamp.glb", "lamp.gltf"})
        {
            const std::string path = (folder / name).string();
            const ModelExportResult saved = ModelExport::Save(path, *lamp, TextureLibrary());
            CHECK(saved.Succeeded && saved.Warnings.empty());
            CHECK(saved.NodeCount == 2 && saved.MeshCount == 1); // the parent only gives its transform

            const Unique<Node> again = Node::Create("Again");
            CHECK(ModelImport::Load(path, *again, "opened", nullptr, 1000).MeshCount == 1);
            const Node* copy = again->FindChild("lamp", true);
            CHECK(copy != nullptr && again->FindChild("vase", true) == nullptr);
            if (copy != nullptr)
            {
                const glm::mat4 expected = lamp->GetComponent<TransformComponent>()->GetModelMatrix();
                const glm::mat4 actual = copy->GetComponent<TransformComponent>()->GetModelMatrix();
                for (int column = 0; column < 4; ++column)
                {
                    CHECK(NearlyEqual(glm::vec3(expected[column]), glm::vec3(actual[column])));
                }
            }
        }
    }
    std::filesystem::remove_all(folder);
    ECS::Shutdown();
}

static void TestModelExportFileName()
{
    CHECK(ModelExport::GetFileName("lamp") == "lamp");
    CHECK(ModelExport::GetFileName("wrist/hand") == "wrist_hand");
    CHECK(ModelExport::GetFileName("a<b>c:d\"e\\f|g?h*i\nj") == "a_b_c_d_e_f_g_h_i_j");
    CHECK(ModelExport::GetFileName("c\xE1\xBA\xA3nh 1") == "c\xE1\xBA\xA3nh 1");
    CHECK(ModelExport::GetFileName("arm. ") == "arm"); // Windows drops them at the end of a file name
    CHECK(ModelExport::GetFileName("") == "node" && ModelExport::GetFileName(" .") == "node");
}

static void TestModelImportChooseScene()
{
    const Unique<Node> root = Node::Create("Scene");
    const std::string path = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/scenes.gltf").string();
    const auto wait = std::chrono::milliseconds(400);
    const ModelImportResult chosen =
        ModelImport::Load(path, *root, "", nullptr, 1000, [&](const std::vector<std::string>& names, size_t) {
            std::this_thread::sleep_for(wait);
            return std::optional<size_t>(names.size() - 1);
        });
    CHECK(chosen.Root != nullptr && chosen.MeshCount == 3 && !chosen.Cancelled);
    CHECK(chosen.LoadMilliseconds < static_cast<double>(wait.count())); // the time the user takes isn't load time

    const size_t before = root->GetChildren().size();
    const ModelImportResult cancelled = ModelImport::Load(
        path, *root, "", nullptr, 1000, [](const std::vector<std::string>&, size_t) { return std::optional<size_t>(); }
    );
    CHECK(cancelled.Root == nullptr && cancelled.Cancelled && root->GetChildren().size() == before);
    CHECK(ModelImport::Load(path, *root, "", nullptr, 1000).MeshCount == 2); // nobody to ask: the file's default scene
    CHECK(!ModelImport::Load("missing.gltf", *root, "", nullptr, 1000).Cancelled);
}

int main(int argc, char** argv)
{
    ExitOnFailure();
    const TestCase tests[] = {
        {"HistoryStackOrder", TestHistoryStackOrder},
        {"HistoryStackNewEditDropsRedo", TestHistoryStackNewEditDropsRedo},
        {"HistoryStackMerge", TestHistoryStackMerge},
        {"HistoryStackMergeKeepsSavedState", TestHistoryStackMergeKeepsSavedState},
        {"HistoryStackClean", TestHistoryStackClean},
        {"HistoryStackLimit", TestHistoryStackLimit},
        {"ComponentRecordersRoundTrip", TestComponentRecordersRoundTrip},
        {"ComponentRecordersMaterial", TestComponentRecordersMaterial},
        {"ComponentRecordersRemove", TestComponentRecordersRemove},
        {"ComponentRecordersMesh", TestComponentRecordersMesh},
        {"ComponentRecordersCamera", TestComponentRecordersCamera},
        {"ComponentRecordersRotation", TestComponentRecordersRotation},
        {"ComponentRecordersEulerTurns", TestComponentRecordersEulerTurns},
        {"SceneHistoryDelete", TestSceneHistoryDelete},
        {"SceneHistoryEntityIdReused", TestSceneHistoryEntityIdReused},
        {"SceneHistoryCreate", TestSceneHistoryCreate},
        {"SceneHistoryRename", TestSceneHistoryRename},
        {"SceneHistoryComponent", TestSceneHistoryComponent},
        {"SceneHistoryReparent", TestSceneHistoryReparent},
        {"SceneHistorySwapParentAndChild", TestSceneHistorySwapParentAndChild},
        {"SceneHistoryKeepsLiveNodes", TestSceneHistoryKeepsLiveNodes},
        {"SceneHistoryNothingChanged", TestSceneHistoryNothingChanged},
        {"SceneHistoryPose", TestSceneHistoryPose},
        {"SceneHistoryPoseOfTwoAnimators", TestSceneHistoryPoseOfTwoAnimators},
        {"SceneHistoryRestoredAnimatorWaits", TestSceneHistoryRestoredAnimatorWaits},
        {"SceneHistoryUncommitted", TestSceneHistoryUncommitted},
        {"SceneHistorySharesRecords", TestSceneHistorySharesRecords},
        {"SceneHistoryRemoving", TestSceneHistoryRemoving},
        {"ControllerRecordRoundTrip", TestControllerRecordRoundTrip},
        {"ControllerRecordMatches", TestControllerRecordMatches},
        {"ControllerRecordEmpty", TestControllerRecordEmpty},
        {"ControllerRecordNewStateId", TestControllerRecordNewStateId},
        {"ControllerRecordSharesTracks", TestControllerRecordSharesTracks},
        {"SceneHistoryAnimation", TestSceneHistoryAnimation},
        {"SceneHistoryDeleteAnimatedNode", TestSceneHistoryDeleteAnimatedNode},
        {"SceneHistoryRenameAnimatedNode", TestSceneHistoryRenameAnimatedNode},
        {"SceneHistoryAddKeyWhilePosing", TestSceneHistoryAddKeyWhilePosing},
        {"SceneHistoryFreesControllers", TestSceneHistoryFreesControllers},
        {"MeshPrimitives", TestMeshPrimitives},
        {"MeshPrimitivesTangents", TestMeshPrimitivesTangents},
        {"NodePresets", TestNodePresets},
        {"AnimationEditing", TestAnimationEditing},
        {"AnimationEditingStopAnimators", TestAnimationEditingStopAnimators},
        {"AnimationEditingStates", TestAnimationEditingStates},
        {"AnimationEditingConditions", TestAnimationEditingConditions},
        {"AnimationEditingMoveKey", TestAnimationEditingMoveKey},
        {"TrackTargetsRename", TestTrackTargetsRename},
        {"TrackTargetsRenameLosesTrack", TestTrackTargetsRenameLosesTrack},
        {"TrackTargetsRepair", TestTrackTargetsRepair},
        {"TrackTargetsReparent", TestTrackTargetsReparent},
        {"AnimatorGraphLayout", TestAnimatorGraphLayout},
        {"AnimatorSelection", TestAnimatorSelection},
        {"NodeBounds", TestNodeBounds},
        {"ModelImport", TestModelImport},
        {"ModelImportFormats", TestModelImportFormats},
        {"FrameStatistics", TestFrameStatistics},
        {"ViewportPicker", TestViewportPicker},
        {"ViewportPickerFromInside", TestViewportPickerFromInside},
        {"SameRotation", TestSameRotation},
        {"TransformGizmo", TestTransformGizmo},
        {"SelectionBoundsGizmo", TestSelectionBoundsGizmo},
        {"LightGizmo", TestLightGizmo},
        {"TextureLibrary", TestTextureLibrary},
        {"TextureLibraryRegister", TestTextureLibraryRegister},
        {"TextureLibraryOrigin", TestTextureLibraryOrigin},
        {"DisplayColor", TestDisplayColor},
        {"ModelImportTextures", TestModelImportTextures},
        {"ModelImportNormalTexture", TestModelImportNormalTexture},
        {"ModelImportWarnings", TestModelImportWarnings},
        {"ModelImportChooseScene", TestModelImportChooseScene},
        {"ModelExportScene", TestModelExportScene},
        {"ModelExportNode", TestModelExportNode},
        {"ModelExportFileName", TestModelExportFileName},
        {"ModelExportAddExtension", TestModelExportAddExtension},
        {"EditorToolsOnImportedModel", TestEditorToolsOnImportedModel},
    };

    std::string_view filter = argc > 1 ? argv[1] : "";
    int ran = 0;
    for (const TestCase& test : tests)
    {
        if (!filter.empty() && std::string_view(test.Name).find(filter) == std::string_view::npos)
        {
            continue;
        }

        const int failuresBefore = sFailures;
        std::cout << "[ RUN  ] " << test.Name << "\n";
        try
        {
            test.Run();
        }
        catch (const std::exception& e)
        {
            ++sFailures;
            std::cerr << "    FAILED: unexpected exception: " << e.what() << "\n";
        }
        std::cout << (sFailures == failuresBefore ? "[  OK  ] " : "[ FAIL ] ") << test.Name << "\n";
        ++ran;
    }

    if (ran == 0)
    {
        std::cerr << "No test matches filter '" << filter << "'\n";
        return 1;
    }

    std::cout << "\n" << ran << " test(s), " << sChecks << " check(s), " << sFailures << " failure(s)\n";
    return sFailures == 0 ? 0 : 1;
}
