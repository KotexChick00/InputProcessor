#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <ECS/ECS.hpp>
#include <ECS/EntityManager.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/Formats/Obj/ObjSceneImporter.hpp>
#include <Model/Fallback/Assimp/AssimpBoundingBox.h>
#include <Model/Fallback/Assimp/AssimpModelImporter.hpp>
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <iostream>
#include <string>
#include <variant>

using namespace CoreEngine;
using namespace Model;

namespace
{
// KHR_lights_punctual: the light reaches no farther than its range; without one it is infinite, so its light must not
// be cut near the scene (100 m away the falloff window still lets 99.9 % through).
void TestSceneImportLightRange() {
    std::cout << "[RUN] Range of the imported lights...\n";
    TestResources resources;
    FileSceneImporter importer(&resources);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/lights.gltf").string();
    // As a tree, then flattened into one node (at most 2 entities)
    for (size_t maxEntities : { size_t(1000), size_t(2) }) {
        auto scene = importer.ImportScene(file.c_str(), maxEntities);
        assert(scene);
        Unique<Node> root = Node::Create("Scene");
        assert(Model::ModelNodeBuilder::Build(*scene, *root, "lights"));

        // The point light has "range": 8; the spot light has none
        const auto points = LightManager::GetInstance().GetPointLights();
        int pointCount = 0;
        for (const PointLightComponent& light : points) {
            assert(FloatEqual(light.Range, 8.0f));
            ++pointCount;
        }
        assert(pointCount == 1);
        int spotCount = 0;
        for (const SpotLightComponent& light : LightManager::GetInstance().GetSpotLights()) {
            const float ratio = 100.0f / light.Range;
            const float window = 1.0f - ratio * ratio * ratio * ratio;
            assert(window * window > 0.999f);
            ++spotCount;
        }
        assert(spotCount == 1);
    }
    std::cout << "  -> Light range PASS!\n";
}

// FBX stores the full angle of a spot light's cones, the engine (as glTF) half of it: spot_light.fbx has 40 and 60 degrees.
void TestSceneImportFbxSpotCone() {
    std::cout << "[RUN] Cones of an FBX spot light...\n";
    TestResources resources;
    Model::AssimpSceneImporter importer(&resources);
    auto scene = importer.ImportScene((std::filesystem::path(TEST_ASSET_DIR) / "features/fbx/spot_light.fbx").string().c_str(), 1000);
    assert(scene);
    Unique<Node> root = Node::Create("Scene");
    assert(Model::ModelNodeBuilder::Build(*scene, *root, "spot"));

    int spotCount = 0;
    for (const SpotLightComponent& light : LightManager::GetInstance().GetSpotLights()) {
        std::cout << "  half-angles " << glm::degrees(light.InnerConeAngle) << " and " << glm::degrees(light.OuterConeAngle) << " degrees, expected 20 and 30\n";
        assert(FloatEqual(light.InnerConeAngle, glm::radians(20.0f)) && FloatEqual(light.OuterConeAngle, glm::radians(30.0f)));
        const TransformComponent* transform = ECS::ComponentManager::GetInstance().GetComponentByEntityID<TransformComponent>(light.GetOwner());
        assert(transform && Vec3Equal(transform->GetWorldPosition(), { 0, 0.03f, 0 }) && Vec3Equal(transform->GetForward(), { 0, -1, 0 }));
        ++spotCount;
    }
    assert(spotCount == 1);
    std::cout << "  -> FBX spot cone PASS!\n";
}

// Đèn lệch khỏi -Z của node dù chỉ một góc nhỏ vẫn giữ hướng của nó (trên một node con); chỉ nhiễu làm tròn mới được bỏ.
void TestModelNodeBuilderTiltedLight()
{
    std::cout << "[RUN] Keeping the small tilt of a light...\n";
    const auto build = [](const glm::vec3& direction) {
        Model::ImportedScene scene;
        Model::ImportedLight& light = scene.Nodes.emplace_back().Lights.emplace_back();
        light.Name = "Lamp";
        light.Type = Model::LightType::Spot;
        light.OuterConeAngle = 0.5f;
        light.Direction = direction;
        const Unique<Node> root = Node::Create("Scene");
        const Node* model = Model::ModelNodeBuilder::Build(scene, *root, "model");
        assert(model);
        const Node* holder = model->GetChildCount() == 0 ? model : model->FindChild("Lamp");
        assert(holder && holder->HasComponent<SpotLightComponent>());
        const glm::vec3 forward = holder->GetComponent<TransformComponent>()->GetForward();
        assert(Vec3Equal(forward, glm::normalize(direction), 1e-5f));
        return model->GetChildCount();
    };
    for (const float degrees : {0.8f, 0.1f, 0.01f})
    {
        const float angle = glm::radians(degrees);
        assert(build({std::sin(angle), 0.0f, -std::cos(angle)}) == 1);
    }
    assert(build({0.0f, 0.0f, -1.0f}) == 0);
    assert(build({1e-7f, -1e-7f, -2.0f}) == 0); // Nhiễu làm tròn, độ dài khác 1
    ECS::Shutdown();
    std::cout << "  -> Tilted light PASS!\n";
}

// Các giá trị mà file glTF xuất từ Editor mang theo: cường độ tách khỏi màu, đổ bóng, ambient.
void TestModelNodeBuilderLightAndShadow() {
    std::cout << "[RUN] Building light intensity, shadow casting and ambient...\n";
    Model::ImportedScene scene;
    Model::ImportedNode& node = scene.Nodes.emplace_back();
    const auto addLight = [&](const char* name, Model::LightType type, const glm::vec3& color, float intensity, bool castShadows) {
        Model::ImportedLight& light = node.Lights.emplace_back();
        light.Name = name;
        light.Type = type;
        light.Color = color;
        light.Intensity = intensity;
        light.CastShadows = castShadows;
        light.OuterConeAngle = 0.5f;
    };
    addLight("Sun", Model::LightType::Directional, { 1.0f, 0.5f, 0.0f }, 0.8f, true);
    addLight("Bulb", Model::LightType::Point, { 3.0f, 3.0f, 2.7f }, 1.0f, false); // Assimp gộp cường độ vào màu
    addLight("Spot", Model::LightType::Spot, { 2.0f, 1.0f, 0.0f }, 5.0f, true);
    Model::ImportedMesh& mesh = node.Meshes.emplace_back();
    mesh.Data.Positions = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } };
    mesh.CastShadows = false;
    std::get<Model::ImportedPhong>(mesh.Material.Shading).Ambient = {0.2f, 0.3f, 0.4f};

    const Unique<Node> root = Node::Create("Scene");
    assert(Model::ModelNodeBuilder::Build(scene, *root, "model"));
    const auto* sun = root->FindChild("Sun", true)->GetComponent<DirectionalLightComponent>();
    assert(FloatEqual(sun->Color.Red, 1.0f) && FloatEqual(sun->Color.Green, 0.5f) && FloatEqual(sun->Intensity, 0.8f) && sun->CastShadows);
    const auto* bulb = root->FindChild("Bulb", true)->GetComponent<PointLightComponent>();
    assert(FloatEqual(bulb->Color.Red, 1.0f) && FloatEqual(bulb->Color.Blue, 0.9f) && FloatEqual(bulb->Intensity, 3.0f) && !bulb->CastShadows);
    const auto* spot = root->FindChild("Spot", true)->GetComponent<SpotLightComponent>();
    assert(FloatEqual(spot->Color.Red, 1.0f) && FloatEqual(spot->Color.Green, 0.5f) && FloatEqual(spot->Intensity, 10.0f) && spot->CastShadows);

    const Node* model = root->FindChild("model", true);
    const MeshConfigComponent* config = model->GetComponent<MeshConfigComponent>();
    assert(config && !config->CastShadows && !config->CullFaceOptions.Enabled && !config->BlendOptions.Enabled);
    assert(config->DepthOptions.Enabled && config->DepthOptions.Operation == DepthOperation::ReadAndWrite);
    const PhongMaterialData* material = model->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>();
    assert(FloatEqual(material->Ambient.Red, 0.2f) && FloatEqual(material->Ambient.Green, 0.3f) && FloatEqual(material->Ambient.Blue, 0.4f));
    ECS::Shutdown();
    std::cout << "  -> Light intensity and shadow casting PASS!\n";
}
}

std::vector<TestCase> GetSceneImportLightTests()
{
    return {
        {"SceneImportLightRange", TestSceneImportLightRange},
        {"SceneImportFbxSpotCone", TestSceneImportFbxSpotCone},
        {"ModelNodeBuilderLightAndShadow", TestModelNodeBuilderLightAndShadow},
        {"ModelNodeBuilderTiltedLight", TestModelNodeBuilderTiltedLight},
    };
}
