#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "GltfTestFiles.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <ECS/ECS.hpp>
#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

using namespace CoreEngine;
using namespace Model;

namespace
{
void TestGltfImportAnimations()
{
    std::cout << "[RUN] Importing glTF animations...\n";
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/animation.gltf").string();
    const auto scene = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(scene && scene->Warnings.empty());
    const Unique<Node> root = Node::Create("Scene");
    const Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "model");

    // Mỗi animation là một state; mở file không tự phát.
    const auto* animator = model->GetComponent<AnimatorComponent>();
    assert(animator && !animator->IsPlayOnStart() && !animator->IsPlaying());
    const AnimatorController& controller = *animator->GetController();
    assert(
        controller.GetStates().size() == 2 && controller.GetClips().size() == 2 && controller.GetDefaultState() == 0
    );
    assert(controller.GetStates()[0].Name == "Move" && controller.GetStates()[1].Name == "Turn");
    assert(
        controller.GetStates()[0].Clip->IsLooping() && FloatEqual(controller.GetStates()[1].Clip->GetDuration(), 2.0f)
    );

    // Hai node anh em cùng tên "Arm" (chỉ node sau chuyển động), và một node có dấu / trong tên.
    const auto transformOf = [&](size_t child) {
        return model->GetChild(child)->GetComponent<TransformComponent>();
    };
    const auto* tip = model->GetChild(2)->GetChild(0)->GetComponent<TransformComponent>();
    PoseModel(*model, "Move", 0.25f);
    assert(
        Vec3Equal(transformOf(0)->GetPosition(), {-2, 0, 0}) && Vec3Equal(transformOf(1)->GetPosition(), {2, 0.5f, 0})
    );
    assert(Vec3Equal(tip->GetScale(), glm::vec3(1))); // STEP: giữ nguyên tới key sau
    PoseModel(*model, "Move", 0.5f);
    assert(Vec3Equal(tip->GetScale(), glm::vec3(2)) && Vec3Equal(transformOf(1)->GetPosition(), {2, 1, 0}));
    PoseModel(*model, "Move", 0.99f);
    assert(Vec3Equal(tip->GetScale(), glm::vec3(2)));

    // CUBICSPLINE: công thức Hermite của đặc tả (phụ lục C.5), tiếp tuyến nhân với độ dài 2 s của đoạn.
    const float half = std::sqrt(0.5f);
    for (const float time : {0.0f, 0.1f, 0.5f, 1.03f, 1.7f, 2.0f})
    {
        const float t = time / 2.0f, t2 = t * t, t3 = t2 * t;
        const glm::vec4 start(0, 0, 0, 1), outTangent(0, 0.5f, 0, 0), end(0, half, 0, half), inTangent(0, -0.25f, 0, 0);
        const glm::vec4 value = glm::normalize(
            (2 * t3 - 3 * t2 + 1) * start + 2.0f * (t3 - 2 * t2 + t) * outTangent + (3 * t2 - 2 * t3) * end +
            2.0f * (t3 - t2) * inTangent
        );
        PoseModel(*model, "Turn", time);
        const glm::quat actual = model->GetComponent<TransformComponent>()->GetRotation();
        // CUBICSPLINE được lấy mẫu thành key tuyến tính: giữa hai mẫu lệch tới 1,8e-4 (khoảng 0,02 độ).
        assert(IsSameRotation(actual, glm::quat(value.w, value.x, value.y, value.z), 3e-4f));
    }

    // Một bước nhảy viết bằng hai key LINEAR sát nhau hơn khoảng mà AnimationTrack::AddKey gộp lại.
    GlbBuilder jump;
    const int times = jump.AddFloats({0, 1, 1.00001f, 2}, "SCALAR");
    const int moves = jump.AddFloats({0, 0, 0, 1, 0, 0, 5, 0, 0, 5, 0, 0}, "VEC3");
    const auto jumping = ImportGltf(jump.Write(
        std::format(
            R"("nodes":[{{}}],"animations":[{{"name":"jump","samplers":[{{"input":{},"output":{}}}],"channels":[{{"sampler":0,"target":{{"node":0,"path":"translation"}}}}]}}])",
            times,
            moves
        )
    ));
    const Node* jumper = Model::ModelNodeBuilder::Build(*jumping, *root, "jumper");
    for (const auto& [time, x] :
         {std::pair(0.5f, 0.5f), std::pair(0.99f, 0.99f), std::pair(1.001f, 5.0f), std::pair(1.5f, 5.0f)})
    {
        PoseModel(*jumper, "jump", time);
        assert(FloatEqual(jumper->GetComponent<TransformComponent>()->GetPosition().x, x, 1e-3f));
    }
    ECS::Shutdown();
    std::cout << "  -> glTF animations PASS!\n";
}

// Track tìm node theo tên, còn glTF thì theo chỉ số: những tên mà ModelNodeBuilder tự thêm vào cũng có thể trùng.
void TestGltfImportAnimationNames()
{
    std::cout << "[RUN] Importing glTF animations of nodes with the same name...\n";
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const int times = file.AddFloats({0, 1}, "SCALAR");
    const int moves = file.AddFloats({0, 0, 0, 0, 0, 5}, "VEC3");
    const auto channel = [&](int node) {
        return std::format(
            R"({{"samplers":[{{"input":{},"output":{}}}],"channels":[{{"sampler":0,"target":{{"node":{},"path":"translation"}}}}]}})",
            times,
            moves,
            node
        );
    };
    const std::string primitive = std::format(R"({{"attributes":{{"POSITION":{}}}}})", positions);
    const auto scene = ImportGltf(file.Write(
        std::format(
            R"("meshes":[{{"name":"part","primitives":[{0},{0}]}}],"nodes":[{{"mesh":0,"children":[1,2]}},{{"name":"part-0"}},{{"name":"part-0"}}],"animations":[{1},{2},{1}])",
            primitive,
            channel(1),
            channel(2)
        )
    ));
    assert(scene && scene->Warnings.empty());
    const Unique<Node> root = Node::Create("Scene");
    const Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "model");
    assert(model->GetChildCount() == 4); // hai mesh "part-0", "part-1", rồi hai node của file
    const auto& states = model->GetComponent<AnimatorComponent>()->GetController()->GetStates();
    assert(states.size() == 3 && states[0].Name != states[1].Name && states[0].Name != states[2].Name);
    for (const size_t moved : {0u, 1u})
    {
        PoseModel(*model, states[moved].Clip->GetName(), 1.0f);
        assert(Vec3Equal(model->GetChild(2 + moved)->GetComponent<TransformComponent>()->GetPosition(), {0, 0, 5}));
        for (size_t i = 0; i < 2; ++i)
            assert(Vec3Equal(model->GetChild(i)->GetComponent<TransformComponent>()->GetPosition(), glm::vec3(0)));
    }
    ECS::Shutdown();
    std::cout << "  -> glTF animations of nodes with the same name PASS!\n";
}

// Phần không đọc được thì báo và bỏ, model vẫn mở; chỉ số sai thì từ chối cả file như ở mọi phần khác.
void TestGltfImportAnimationProblems()
{
    std::cout << "[RUN] Importing glTF animations that can't be read...\n";
    GlbBuilder file;
    const int times = file.AddFloats({0, 1}, "SCALAR");
    const int moves = file.AddFloats({0, 0, 0, 0, 0, 5}, "VEC3");
    const int backwards = file.AddFloats({1, 0}, "SCALAR"), negative = file.AddFloats({-1, 0}, "SCALAR"),
              noNumber = file.AddFloats({0, NAN}, "SCALAR");
    const int endless = file.AddFloats({0, 0, 0, 0, INFINITY, 5}, "VEC3");
    const int turns = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 0}, "VEC4");
    const auto import = [&](int input,
                            int output,
                            const std::string& target,
                            const std::string& sampler = "",
                            size_t maxEntities = 1000) {
        return ImportGltf(
            file.Write(
                std::format(
                    R"("nodes":[{{}},{{}}],"scenes":[{{"nodes":[0]}}],"animations":[{{"name":"walk","samplers":[{{"input":{},"output":{}{}}}],"channels":[{{"sampler":0,"target":{{{}}}}}]}}])",
                    input,
                    output,
                    sampler,
                    target
                )
            ),
            nullptr,
            {},
            maxEntities
        );
    };
    const auto countStates = [](const Model::ImportedScene& scene) {
        const Unique<Node> root = Node::Create("Scene");
        const auto* animator = Model::ModelNodeBuilder::Build(scene, *root, "model")->GetComponent<AnimatorComponent>();
        return animator ? animator->GetController()->GetStates().size() : 0;
    };
    const std::string move = R"("node":0,"path":"translation")";
    const auto good = import(times, moves, move);
    assert(good && good->Warnings.empty() && countStates(*good) == 1);
    const auto isSkipped = [&](const std::unique_ptr<Model::ImportedScene>& scene) {
        return scene && HasWarning(*scene, "walk") && countStates(*scene) == 0;
    };
    assert(isSkipped(import(times, moves, R"("node":0,"path":"weights")")));
    assert(isSkipped(
        import(times, moves, R"("path":"pointer","extensions":{"KHR_animation_pointer":{"pointer":"/materials/0"}})")
    ));
    assert(isSkipped(import(times, moves, R"("node":1,"path":"translation")"))); // node 1 không thuộc scene
    for (const int input : {backwards, negative, noNumber, moves}) assert(isSkipped(import(input, moves, move)));
    assert(isSkipped(import(times, endless, move)) && isSkipped(import(times, times, move)));
    assert(
        isSkipped(import(times, turns, move)) &&
        isSkipped(import(times, moves, move, R"(,"interpolation":"CUBICSPLINE")"))
    );                                                                         // thiếu tiếp tuyến
    const auto turned = import(times, turns, R"("node":0,"path":"rotation")"); // quaternion dài 0
    assert(turned && countStates(*turned) == 1);

    assert(
        !import(99, moves, move) && !import(times, 99, move) &&
        !import(times, moves, R"("node":9,"path":"translation")")
    );
    assert(!import(times, moves, move, R"(,"interpolation":"SMOOTH")"));

    const std::string animated = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/animation.gltf").string();
    const auto flattened = Model::GltfSceneImporter(nullptr).ImportScene(animated.c_str(), 2);
    assert(
        flattened && flattened->Flattened && HasWarning(*flattened, "2 animation(s)") && countStates(*flattened) == 0
    );
    ECS::Shutdown();
    std::cout << "  -> glTF animations that can't be read PASS!\n";
}

// Đường dẫn của track dùng '/' để ngăn tên: node được animation di chuyển mà tên có '/' phải được đổi tên, nếu không
// track đi vào một node khác ("arm/left" thành con "left" của "arm") hoặc không tìm thấy gì.
void TestGltfImportAnimationSlashNames()
{
    std::cout << "[RUN] Animating a node whose name has a slash...\n";
    GlbBuilder file;
    const int times = file.AddFloats({0, 1}, "SCALAR");
    const int moves = file.AddFloats({0, 0, 0, 0, 0, 5}, "VEC3");
    const auto scene = ImportGltf(file.Write(
        std::format(
            R"("nodes":[{{"name":"rig","children":[1,2,4,5]}},{{"name":"arm/left"}},{{"name":"arm","children":[3]}},)"
            R"({{"name":"left"}},{{"name":"arm_left"}},{{"name":"tool/tip"}}],"scenes":[{{"nodes":[0]}}],)"
            R"("animations":[{{"name":"wave","samplers":[{{"input":{},"output":{}}}],)"
            R"("channels":[{{"sampler":0,"target":{{"node":1,"path":"translation"}}}}]}}])",
            times,
            moves
        )
    ));
    assert(scene && scene->Warnings.empty() && scene->Animations.size() == 1);
    const Unique<Node> root = Node::Create("Scene");
    const Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "model");
    assert(model->GetChildCount() == 4);
    assert(model->GetChild(0)->GetName() == "arm_left (1)"); // "arm_left" đã là tên của một node khác
    assert(model->GetChild(2)->GetName() == "arm_left");
    assert(model->GetChild(3)->GetName() == "tool/tip"); // không có track: giữ tên của file

    PoseModel(*model, "wave", 1.0f);
    const auto positionOf = [](const Node* node) {
        return node->GetComponent<TransformComponent>()->GetPosition();
    };
    assert(Vec3Equal(positionOf(model->GetChild(0)), {0, 0, 5}));
    assert(Vec3Equal(positionOf(model->GetChild(1)->GetChild(0)), glm::vec3(0)));
    assert(Vec3Equal(positionOf(model->GetChild(2)), glm::vec3(0)));
    ECS::Shutdown();
    std::cout << "  -> Slash in a node name PASS!\n";
}
}

std::vector<TestCase> GetGltfImportAnimationTests()
{
    return {
        {"GltfImportAnimations", TestGltfImportAnimations},
        {"GltfImportAnimationNames", TestGltfImportAnimationNames},
        {"GltfImportAnimationProblems", TestGltfImportAnimationProblems},
        {"GltfImportAnimationSlashNames", TestGltfImportAnimationSlashNames},
    };
}
