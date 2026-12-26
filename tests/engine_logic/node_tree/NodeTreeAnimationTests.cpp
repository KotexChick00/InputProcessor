#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <ECS/ECS.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <utility>

using namespace CoreEngine;
using namespace Model;

namespace
{
// Clip của animator đi một vòng qua file glTF rồi phải cho cùng chuyển động.
// A robot with an arm and a hand, and an animator whose clips use what a file can and can't hold as it is.
static Unique<Node> MakeAnimatedRobot(const std::shared_ptr<AnimatorController>& controller)
{
    using Key = CoreEngine::KeyInterpolationSpec;
    Unique<Node> scene = Node::Create("Scene");
    Node* robot = scene->CreateChild("robot");
    robot->AddComponent<TransformComponent>(glm::vec3(1, 0, 0));
    Node* arm = robot->CreateChild("arm");
    arm->AddComponent<TransformComponent>();
    Node* hand = arm->CreateChild("hand");
    hand->AddComponent<TransformComponent>(glm::vec3(0, 1, 0));

    const auto wave = controller->CreateClip("wave", AnimationWrapMode::PingPong);
    auto* moves = wave->AddTrack<glm::vec3>("arm/hand", "Transform.Position"); // mỗi key một kiểu nội suy
    moves->AddKey(0.0f, {0, 1, 0}, Key::Linear);
    moves->AddKey(0.5f, {0, 2, 0}, Key::Step);
    moves->AddKey(1.0f, {3, 2, 0}, Key::EaseIn);
    moves->AddKey(1.5f, {3, 0, 1}, Key::EaseOut);
    moves->AddKey(2.0f, {0, 0, 0}, Key::EaseInOut);
    moves->AddKey(3.0f, {0, 5, 0}, Key::Linear);
    auto* spins =
        wave->AddTrack<glm::vec3>("", "Transform.RotationEuler"); // hai vòng rưỡi: quaternion chỉ biết đường ngắn nhất
    spins->AddKey(0.0f, {0, 0, 0});
    spins->AddKey(3.0f, {0.4f, glm::radians(900.0f), 0});
    auto* turns = wave->AddTrack<glm::quat>("arm", "Transform.Rotation");
    turns->AddKey(0.25f, glm::angleAxis(0.3f, glm::vec3(1, 0, 0)));
    turns->AddKey(2.5f, glm::angleAxis(2.0f, glm::vec3(0, 0, 1)));
    const auto blink = controller->CreateClip("blink", AnimationWrapMode::Once);
    auto* sizes = blink->AddTrack<glm::vec3>("arm", "Transform.Scale");
    sizes->AddKey(0.0f, glm::vec3(1), Key::Step);
    sizes->AddKey(0.5f, glm::vec3(2), Key::Step);
    blink->SetLength(4.0f); // dài hơn key cuối
    const auto cut = controller->CreateClip("cut");
    auto* longer = cut->AddTrack<glm::vec3>("arm", "Transform.Position");
    longer->AddKey(0.0f, {0, 0, 0});
    longer->AddKey(10.0f, {10, 0, 0});
    cut->SetLength(2.5f); // ngắn hơn key cuối
    for (const auto& clip : controller->GetClips()) controller->AddState(clip->GetName(), clip);
    robot->AddComponent<AnimatorComponent>(controller)->SetPlayOnStart(false);
    return scene;
}

void TestNodeTreeAnimations()
{
    std::cout << "[RUN] Exporting the clips of an animator and opening them again...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const auto controller = std::make_shared<AnimatorController>("robot");
    const Unique<Node> scene = MakeAnimatedRobot(controller);
    Node* robot = scene->FindChild("robot");

    const Model::ImportedScene read = Model::NodeTreeReader::Read(*scene, [](CoreEngine::ITexture*) {
        return Model::ImportedTexture();
    });
    assert(read.Animations.size() == 3 && read.Warnings.empty());
    for (const char* name : {"robot.glb", "robot.gltf"})
    {
        const std::string file = (root / name).string();
        assert(Model::GltfSceneExporter().ExportScene(read, file.c_str()));
        const auto opened = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        assert(opened && opened->Warnings.empty());
        const Unique<Node> copyRoot = Node::Create("Copy");
        Node* copy = Model::ModelNodeBuilder::Build(*opened, *copyRoot);
        for (Node* model : {robot, copy}) // bỏ tư thế của vòng trước
        {
            auto* arm = AnimationClip::ResolveTarget(*model, "arm")->GetComponent<TransformComponent>();
            arm->SetPosition(glm::vec3(0));
            arm->SetRotation(glm::quat(1, 0, 0, 0));
            arm->SetScale(glm::vec3(1));
        }
        const auto& states = copy->GetComponent<AnimatorComponent>()->GetController()->GetStates();
        assert(states.size() == 3);
        for (size_t i = 0; i < states.size(); ++i)
        {
            const auto& clip = controller->GetClips()[i];
            assert(states[i].Name == clip->GetName() && states[i].Clip->GetWrapMode() == clip->GetWrapMode());
            assert(FloatEqual(states[i].Clip->GetDuration(), clip->GetDuration(), 1e-4f));
            for (int step = 0; step <= 200; ++step)
            {
                const float time = std::min(
                    clip->GetDuration() * static_cast<float>(step) / 200.0f + 0.002f, clip->GetDuration()
                ); // sau bước nhảy, nếu có
                PoseModel(*robot, clip->GetName(), time);
                PoseModel(*copy, clip->GetName(), time);
                for (const char* node : {"", "arm", "arm/hand"})
                {
                    const auto* expected =
                        AnimationClip::ResolveTarget(*robot, node)->GetComponent<TransformComponent>();
                    const auto* actual = AnimationClip::ResolveTarget(*copy, node)->GetComponent<TransformComponent>();
                    assert(
                        glm::length(expected->GetPosition() - actual->GetPosition()) < 3e-3f &&
                        glm::length(expected->GetScale() - actual->GetScale()) < 1e-4f
                    );
                    assert(IsSameRotation(expected->GetRotation(), actual->GetRotation()));
                }
            }
        }
    }
    ECS::Shutdown();
    std::cout << "  -> Clips of an animator PASS!\n";
}

void TestNodeTreeAnimationWarnings()
{
    std::cout << "[RUN] Reporting the parts of an animator a file can't hold...\n";
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    const Unique<Node> scene = Node::Create("Scene");
    Node* lamp = scene->CreateChild("lamp");
    lamp->AddComponent<TransformComponent>();
    lamp->AddComponent<PointLightComponent>();
    const auto controller = std::make_shared<AnimatorController>("lamp");
    const auto clip = controller->CreateClip("swing");
    clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.0f, {1, 2, 3});
    controller->AddState("swing", clip);
    auto* animator = lamp->AddComponent<AnimatorComponent>(controller);
    animator->SetPlayOnStart(false);
    assert(read(*scene).Warnings.empty() && read(*scene).Animations.size() == 1);

    // Mỗi lần thêm một thứ mà file không giữ được thì có thêm đúng một cảnh báo nêu tên node.
    size_t warnings = 0;
    const auto isReported = [&](const char* text) {
        const Model::ImportedScene result = read(*scene);
        return result.Warnings.size() == ++warnings && HasWarning(result, text) && result.Animations.size() == 1;
    };
    clip->AddTrack<float>("", "PointLight.Intensity")->AddKey(0.0f, 5.0f);
    assert(isReported("PointLight.Intensity"));
    clip->AddTrack<glm::vec3>("missing", "Transform.Position")->AddKey(0.0f, {1, 2, 3});
    assert(isReported("missing"));
    clip->AddTrack<glm::quat>("", "Transform.Rotation")->AddKey(0.0f, glm::quat(1, 0, 0, 0));
    clip->AddTrack<glm::vec3>("", "Transform.RotationEuler")->AddKey(0.0f, {1, 0, 0}); // track sau đè track trước
    assert(isReported("Transform.Rotation"));
    const auto overridden = read(*scene).Animations[0].Channels;
    assert(overridden.size() == 2 && FloatEqual(overridden[1].Values[0].x, std::sin(0.5f)));
    controller->CreateClip("empty");
    assert(isReported("empty"));
    controller->AddParameter("speed", AnimatorParameterSpec::Float);
    assert(isReported("state machine"));

    lamp->GetActor().DisableComponent<AnimatorComponent>();
    assert(read(*scene).Animations.empty() && read(*scene).Warnings.size() == 1 && HasWarning(read(*scene), "'lamp'"));
    ECS::Shutdown();
    std::cout << "  -> Animator warnings PASS!\n";
}

void TestNodeTreeAnimationWarningsStateMachine()
{
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    // Tự phát, tốc độ, transition... thuộc máy trạng thái; animator bị tắt hoặc không có clip nào thì không xuất.
    const auto simple = [&](const std::function<void(AnimatorController&, AnimatorComponent&)>& change) {
        const Unique<Node> other = Node::Create("Scene");
        Node* node = other->CreateChild("node");
        node->AddComponent<TransformComponent>();
        const auto machine = std::make_shared<AnimatorController>("node");
        for (const char* name : {"a", "b"})
        {
            const auto made = machine->CreateClip(name);
            made->AddTrack<glm::vec3>("", "Transform.Scale")->AddKey(0.0f, glm::vec3(1));
            machine->AddState(name, made);
        }
        auto* component = node->AddComponent<AnimatorComponent>(machine);
        component->SetPlayOnStart(false);
        change(*machine, *component);
        return read(*other);
    };
    assert(simple([](auto&, auto&) { }).Warnings.empty());
    const std::vector<std::function<void(AnimatorController&, AnimatorComponent&)>> changes{
        [](auto&, auto& component) { component.SetPlayOnStart(true); },
        [](auto&, auto& component) { component.SetSpeed(2.0f); },
        [](auto& machine, auto&) { machine.AddTransition(0, 1); },
        [](auto& machine, auto&) { machine.AddAnyStateTransition(1); },
        [](auto& machine, auto&) { machine.SetDefaultState(1); },
        [](auto& machine, auto&) { machine.GetStates()[0].Speed = 0.5f; },
        [](auto& machine, auto&) { machine.RemoveState(1); },
        [](auto& machine, auto&) { machine.GetStates()[0].Name = "other"; }};
    for (const auto& change : changes)
    {
        const auto result = simple(change);
        assert(
            result.Animations.size() == 2 && result.Warnings.size() == 1 && HasWarning(result, "state machine") &&
            HasWarning(result, "'node'")
        );
    }
    ECS::Shutdown();
    std::cout << "  -> State machine warnings PASS!\n";
}

void TestNodeTreeAnimationWarningsTwoAnimators()
{
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    // Hai animator: khi mở lại chỉ còn một, trên node gốc.
    const Unique<Node> crowd = Node::Create("Scene");
    for (const char* name : {"first", "second"})
    {
        Node* node = crowd->CreateChild(name);
        node->AddComponent<TransformComponent>();
        const auto machine = std::make_shared<AnimatorController>(name);
        const auto made = machine->CreateClip("walk");
        made->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.0f, {1, 2, 3});
        machine->AddState("walk", made);
        node->AddComponent<AnimatorComponent>(machine)->SetPlayOnStart(false);
    }
    const auto both = read(*crowd);
    assert(
        both.Animations.size() == 2 && both.Animations[0].Channels[0].Node == 0 &&
        both.Animations[1].Channels[0].Node == 1
    );
    assert(both.Warnings.size() == 1 && HasWarning(both, "'second'"));
    ECS::Shutdown();
    std::cout << "  -> Animator warnings PASS!\n";
}
}

std::vector<TestCase> GetNodeTreeAnimationTests()
{
    return {
        {"NodeTreeAnimations", TestNodeTreeAnimations},
        {"NodeTreeAnimationWarnings", TestNodeTreeAnimationWarnings},
        {"NodeTreeAnimationWarningsStateMachine", TestNodeTreeAnimationWarningsStateMachine},
        {"NodeTreeAnimationWarningsTwoAnimators", TestNodeTreeAnimationWarningsTwoAnimators},
    };
}
