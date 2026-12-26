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
void TestNodeTreeCameras()
{
    std::cout << "[RUN] Exporting cameras and opening them again...\n";
    const auto folder = WriteModelFiles("ip_gltf_export", {});
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    const Unique<Node> scene = Node::Create("Scene");
    Node* rig = scene->CreateChild("rig");
    rig->AddComponent<TransformComponent>(glm::vec3(0, 5, 0), glm::angleAxis(0.5f, glm::vec3(0, 1, 0)));
    const auto add = [&](const char* name) {
        Node* node = rig->CreateChild(name);
        node->AddComponent<TransformComponent>(glm::vec3(1, 2, 3), glm::angleAxis(0.3f, glm::vec3(1, 0, 0)));
        return node->AddComponent<CameraComponent>();
    };
    add("perspective")->SetPerspective(0.9f, 0.25f, 300.0f);
    add("orthographic")->SetOrthographic(7.0f, 0.0f, 40.0f);
    CameraComponent* fixed = add("fixed");
    fixed->SetPerspective(1.2f, 0.1f, Model::UnlimitedFarClip);
    fixed->SetAspectRatio(1.25f);
    fixed->SetAspectRatioFromViewport(false);
    fixed->SetExposure(2.5f);
    add("deep")->SetOrthographic(2.0f, 0.1f, Model::UnlimitedFarClip); // camera trực giao bắt buộc có zfar
    rig->CreateChild("origin")
        ->AddComponent<CameraComponent>(); // không có transform: nhìn từ gốc toạ độ, không theo rig

    const Model::ImportedScene source = read(*scene);
    assert(source.Warnings.empty() && source.Nodes.size() == 7);
    for (const char* name : {"cameras.glb", "cameras.gltf"})
    {
        const std::string file = (folder / name).string();
        assert(Model::GltfSceneExporter().ExportScene(source, file.c_str()));
        const auto opened = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        assert(opened && opened->Warnings.empty());
        const Unique<Node> copyRoot = Node::Create("Copy");
        const Node* copy = Model::ModelNodeBuilder::Build(*opened, *copyRoot);
        const Node* copiedRig = copy->FindChild("rig");
        for (const char* camera : {"perspective", "orthographic", "fixed", "deep", "origin"})
        {
            const auto* expected = rig->FindChild(camera)->GetComponent<CameraComponent>();
            const Node* node = camera == std::string("origin") ? copy->FindChild(camera) : copiedRig->FindChild(camera);
            const auto* actual = node->GetComponent<CameraComponent>();
            assert(actual && actual->GetProjection() == expected->GetProjection());
            assert(actual->GetNearClip() == expected->GetNearClip() && actual->GetFarClip() == expected->GetFarClip());
            assert(actual->GetExposure() == expected->GetExposure());
            assert(actual->IsAspectRatioFromViewport() == expected->IsAspectRatioFromViewport());
            const glm::mat4 before = expected->GetProjectionMatrix() * expected->GetViewMatrix();
            const glm::mat4 after = actual->GetProjectionMatrix() * actual->GetViewMatrix();
            for (int column = 0; column < 4; ++column) assert(glm::length(before[column] - after[column]) < 1e-4f);
        }
    }
    ECS::Shutdown();
    std::cout << "  -> Cameras of a Node tree PASS!\n";
}

void TestNodeTreeCamerasAspectRatio()
{
    const auto folder = WriteModelFiles("ip_gltf_export", {});
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    // Tỉ lệ: camera theo khung nhìn và chưa có tỉ lệ riêng thì file không nêu, camera khác thì giữ số của nó.
    const Unique<Node> ratioScene = Node::Create("Scene");
    const auto addRatio = [&](const char* name) {
        return ratioScene->CreateChild(name)->AddComponent<CameraComponent>();
    };
    addRatio("follows");
    addRatio("stated")->SetAspectRatio(1.5f);
    addRatio("square")->SetAspectRatioFromViewport(false);
    addRatio("flat")->SetOrthographic(2.0f, 0.1f, 10.0f);
    const std::string ratioFile = (folder / "ratios.gltf").string();
    assert(Model::GltfSceneExporter().ExportScene(read(*ratioScene), ratioFile.c_str()));
    const auto ratioCopy = Model::GltfSceneImporter(nullptr).ImportScene(ratioFile.c_str(), 1000);
    assert(ratioCopy && ratioCopy->Warnings.empty());
    std::map<std::string, float> ratios;
    for (const Model::ImportedNode& node : ratioCopy->Nodes)
    {
        if (node.Camera) ratios[node.Name] = node.Camera->AspectRatio;
    }
    assert(ratios.size() == 4 && ratios["follows"] == 0 && ratios["stated"] == 1.5f);
    assert(ratios["square"] == 1 && ratios["flat"] == 1);
    ECS::Shutdown();
    std::cout << "  -> Camera aspect ratios PASS!\n";
}

void TestNodeTreeCamerasUnwritable()
{
    const auto folder = WriteModelFiles("ip_gltf_export", {});
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    // Camera mà glTF không ghi được: cảnh báo, còn node của nó vẫn được xuất.
    const std::vector<std::function<void(CameraComponent&)>> changes{
        [](CameraComponent& camera) { camera.SetPerspective(0.9f, 0.0f, 10.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(0.9f, 10.0f, 1.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(0.9f, 0.1f, 0.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(0.0f, 0.1f, 10.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(4.0f, 0.1f, 10.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(NAN, 0.1f, 10.0f); },
        [](CameraComponent& camera) { camera.SetOrthographic(2.0f, -1.0f, 10.0f); },
        [](CameraComponent& camera) { camera.SetOrthographic(0.0f, 0.1f, 10.0f); },
        [](CameraComponent& camera) { camera.SetExposure(INFINITY); },
    };
    for (const auto& change : changes)
    {
        const Unique<Node> other = Node::Create("Scene");
        CameraComponent* camera = other->CreateChild("eye")->AddComponent<CameraComponent>();
        change(*camera);
        const Model::ImportedScene result = read(*other);
        assert(result.Nodes.size() == 1 && !result.Nodes[0].Camera);
        assert(result.Warnings.size() == 1 && HasWarning(result, "'eye'"));
    }
    Model::ImportedScene broken = MakeTriangleScene(); // cảnh không đến từ cây Node: file không được ghi
    Model::ImportedCamera camera;
    broken.Nodes[0].Camera = camera;
    const std::string file = (folder / "broken.glb").string();
    assert(Model::GltfSceneExporter().ExportScene(broken, file.c_str()));
    std::filesystem::remove(file);
    camera.NearClip = -1;
    broken.Nodes[0].Camera = camera;
    assert(!Model::GltfSceneExporter().ExportScene(broken, file.c_str()) && !std::filesystem::exists(file));
    ECS::Shutdown();
    std::cout << "  -> Cameras of a Node tree PASS!\n";
}
}

std::vector<TestCase> GetNodeTreeCameraTests()
{
    return {
        {"NodeTreeCameras", TestNodeTreeCameras},
        {"NodeTreeCamerasAspectRatio", TestNodeTreeCamerasAspectRatio},
        {"NodeTreeCamerasUnwritable", TestNodeTreeCamerasUnwritable},
    };
}
