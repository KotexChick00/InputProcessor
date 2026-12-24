#pragma once
// What the files of this folder share.
#include "../TestHarness.hpp"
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
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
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
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using namespace CoreEngine;
using namespace Editor;

#ifndef TEST_ASSET_DIR
    #define TEST_ASSET_DIR "tests/assets"
#endif

inline bool NearlyEqual(float a, float b, float epsilon = 1e-3f)
{
    return std::fabs(a - b) <= epsilon;
}

inline bool NearlyEqual(const glm::vec3& a, const glm::vec3& b, float epsilon = 1e-3f)
{
    return glm::length(a - b) <= epsilon;
}

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

// A camera node looking from position at target.
inline Node* MakeCamera(Node& root, const glm::vec3& position, const glm::vec3& target, float aspectRatio)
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

inline Node* MakeCube(Node& parent, const std::string& name, const glm::vec3& position)
{
    Node* node = parent.CreateChild(name);
    NodePresets::Apply(*node, NodePreset::Cube);
    node->GetComponent<TransformComponent>()->SetPosition(position);
    return node;
}

// The MeshComponents of the editor's own actors (gizmos): the ones that don't belong to a Node.
inline std::vector<MeshComponent*> GetEditorMeshes()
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

inline size_t CountEnabledEditorMeshes()
{
    size_t count = 0;
    for (const MeshComponent* mesh : GetEditorMeshes())
    {
        count += mesh->IsEnabled() ? 1 : 0;
    }
    return count;
}

inline glm::vec2 ToScreen(const CameraComponent& camera, const glm::vec3& point, const glm::vec2& viewport)
{
    glm::vec2 screen(-1.0f);
    CHECK(ViewportPicker::WorldToScreen(camera, point, viewport, screen));
    return screen;
}

inline MeshData MakeTriangle()
{
    MeshData data;
    data.Positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    return data;
}

// Everything of a controller, to see any difference: the ids of the states and which object a clip is, too.
inline std::string DescribeController(const AnimatorController& controller)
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
inline Shared<AnimatorController> MakeFullController()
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

// A resource manager that only hands out one texture and remembers what it was asked for (no GL).
class FakeTexture : public ITexture
{
public:
    void Config(const TextureConfiguration&) override { }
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

// Stands for a resource that is only compared by its address.
template <typename T>
inline T* GetPlaceholder()
{
    static int sPlace = 0;
    return reinterpret_cast<T*>(&sPlace);
}

// A model of two quads that follow two joints: y 0..1 joint 0, y 2..3 joint 1, which is at (0, 1, 0). Turned by +90
// degrees about Z, joint 1 takes its quad to x -2..-1, y 0.5..1.5. The mesh's own node stands 100 m away: only the joints
// may place the mesh.
struct SkinnedStrip
{
    Node* Model = nullptr;
    Node* Joint1 = nullptr;
    Node* Mesh = nullptr;

    void Turn(float degrees) const
    {
        Joint1->GetComponent<TransformComponent>()->SetRotationEuler({0, 0, glm::radians(degrees)});
    }
};

inline SkinnedStrip MakeSkinnedStrip(Node& parent)
{
    SkinnedStrip strip;
    strip.Model = parent.CreateChild("Model");
    strip.Model->AddComponent<TransformComponent>();
    Node* joint0 = strip.Model->CreateChild("Joint0");
    joint0->AddComponent<TransformComponent>();
    strip.Joint1 = joint0->CreateChild("Joint1");
    strip.Joint1->AddComponent<TransformComponent>()->SetPosition({0, 1, 0});

    auto skin = std::make_shared<Skin>();
    skin->InverseBindMatrices = {glm::mat4(1.f), glm::translate(glm::mat4(1.f), glm::vec3(0, -1, 0))};
    joint0->AddComponent<JointComponent>()->AddBinding({skin, 0});
    strip.Joint1->AddComponent<JointComponent>()->AddBinding({skin, 1});

    MeshData data;
    for (const unsigned int joint : {0u, 1u})
    {
        const float bottom = joint == 0 ? 0.f : 2.f;
        const auto first = static_cast<unsigned int>(data.Positions.size());
        for (const glm::vec2 corner : {glm::vec2(-.5f, 0), glm::vec2(.5f, 0), glm::vec2(.5f, 1), glm::vec2(-.5f, 1)})
        {
            data.Positions.emplace_back(corner.x, bottom + corner.y, 0.f);
            data.JointIndices.emplace_back(static_cast<float>(joint), 0.f, 0.f, 0.f);
            data.JointWeights.emplace_back(1.f, 0.f, 0.f, 0.f);
        }
        for (const unsigned int index : {0u, 1u, 2u, 2u, 3u, 0u})
        {
            data.Indices.push_back(first + index);
        }
    }
    strip.Mesh = strip.Model->CreateChild("Mesh");
    strip.Mesh->AddComponent<TransformComponent>()->SetPosition({100, 0, 0});
    strip.Mesh->AddComponent<MeshComponent>(std::move(data));
    strip.Mesh->AddComponent<SkinnedMeshComponent>(skin);
    return strip;
}
