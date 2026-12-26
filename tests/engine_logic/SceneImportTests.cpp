#include "../ActiveAssert.hpp"
#include "EngineLogicTests.hpp"
#include "TestHelpers.hpp"
#include "TestResources.hpp"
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
void TestRealGltfImports() {
    std::cout << "[RUN] Reading real GLTF and GLB assets...\n";
    TestResources resources;
    AssimpModelImporter importer(&resources);
    auto load = [&](const char* name) {
        return importer.Import((std::filesystem::path(TEST_ASSET_DIR) / name).string().c_str());
    };
    for (const char* name : {"features/gltf/triangle.gltf", "features/gltf/textured.gltf", "features/glb/embedded.glb"}) {
        auto model = load(name);
        assert(model && model->GetMeshes().size() == 1);
        const auto& mesh = model->GetMeshes().front();
        assert(mesh.Vertices.size() == 3 && mesh.Indices.size() == 3);
        Model::AssimpBoundingBox bounds;
        for (const auto& v : mesh.Vertices) {
            bounds.expand(v.Position);
            assert(std::isfinite(v.Normal.x) && FloatEqual(glm::length(v.Normal), 1.0f));
        }
        assert(Vec3Equal(bounds.getMin(), {2, 3, 4}));
        assert(Vec3Equal(bounds.getMax(), {4, 5, 4}));
        // Every corner must fit inside the projected viewport, including a tall viewport.
        auto fit = Model::FitCameraToBox(bounds, 45, 0.4f);
        for (const auto& v : mesh.Vertices) {
            glm::vec4 clip = fit.ViewProjection() * glm::vec4(v.Position, 1);
            glm::vec3 ndc = glm::vec3(clip) / clip.w;
            assert(std::abs(ndc.x) < 1 && std::abs(ndc.y) < 1 && std::abs(ndc.z) < 1);
        }
    }
    assert(resources.externalCount == 1 && resources.embeddedCount == 1);
    resources.embeddedCount = 0;
    auto shared = load("features/glb/shared-image.glb");
    assert(shared && shared->GetMeshes().size() == 2);
    assert(resources.embeddedCount == 1); // Shared images must be uploaded once per import.
    shared = load("features/glb/shared-image.glb");
    assert(shared && resources.embeddedCount == 2); // Cache keys must not outlive an Assimp scene.
    assert(!load("features/gltf/invalid.gltf"));
    assert(!load("features/glb/missing.glb"));
    // .obj fallback is now handled by Assimp directly (no chain); an unknown
    // .obj file is reported as a load failure rather than forwarded to a
    // chain-of-responsibility next handler.
    assert(!load("unknown.obj"));
    assert(!importer.Import(nullptr));
    assert(!importer.Import(""));
    std::cout << "  -> Real GLTF/GLB imports PASS!\n";
}

void TestSceneImporterFactorySpec() {
    std::cout << "[RUN] Choosing the importer of a file...\n";
    using Model::SceneImporterFactory;
    using Model::SceneImporterSpec;
    for (const char* file : { "a.gltf", "a.GLB", "D:/m\xC3\xB4/a.glb", "D:\\models.fbx\\a.Gltf", ".hidden.glb" }) assert(SceneImporterFactory::GetSpec(file) == SceneImporterSpec::Gltf);
    for (const char* file : {"a.fbx", "a", "gltf", "", "a.gltf/b", "a.gltf2"})
        assert(SceneImporterFactory::GetSpec(file) == SceneImporterSpec::Assimp);
    for (const char* file : {"a.obj", "a.OBJ", "a.glb.obj"})
        assert(SceneImporterFactory::GetSpec(file) == SceneImporterSpec::Obj);
    assert(dynamic_cast<Model::GltfSceneImporter*>(SceneImporterFactory::Create(SceneImporterSpec::Gltf, nullptr).get()));
    assert(dynamic_cast<Model::AssimpSceneImporter*>(SceneImporterFactory::Create(SceneImporterSpec::Assimp, nullptr).get()));
    assert(dynamic_cast<Model::ObjSceneImporter*>(SceneImporterFactory::Create(SceneImporterSpec::Obj, nullptr).get()));
    std::cout << "  -> Importer choice PASS!\n";
}

void TestSceneImportBuildsNodeTree() {
    std::cout << "[RUN] Importing a model into a Node tree...\n";
    TestResources resources;
    FileSceneImporter importer(&resources);
    auto path = [](const char* name) { return (std::filesystem::path(TEST_ASSET_DIR) / name).string(); };
    ECS::EntityManager& entities = ECS::EntityManager::GetInstance();

    // lights.gltf: gốc + Triangle, Sun, Bulb, Rig, Spot; đèn nằm ngay trên node của nó.
    {
        auto scene = importer.ImportScene(path("features/gltf/lights.gltf").c_str(), 1000);
        assert(scene && !scene->Flattened && scene->Nodes.size() == 6 && scene->CountMeshes() == 1);
        assert(scene->Nodes[0].Parent == -1 && scene->Nodes[1].Parent == 0);

        const size_t before = entities.GetAliveCount();
        {
            Unique<Node> root = Node::Create("Scene");
            Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "lights");
            assert(model && model->GetName() == "lights" && model->GetParent() == root.get());
            assert(entities.GetAliveCount() == before + 7); // "Scene" + 6 node, không có node con phụ

            Node* triangle = root->FindChild("Triangle", true);
            assert(triangle && triangle->HasComponent<MeshComponent>() && triangle->HasComponent<MeshMaterialComponent>());
            assert(triangle->GetComponent<MeshComponent>()->GetVertexCount() == 3);

            // Sun: node xoay -90° quanh X, ánh sáng chiếu thẳng xuống; màu = color * intensity.
            Node* sun = root->FindChild("Sun", true);
            assert(sun && sun->HasComponent<DirectionalLightComponent>());
            assert(Vec3Equal(sun->GetComponent<DirectionalLightComponent>()->GetRadiance(), { 3, 3, 2.7f }));
            assert(Vec3Equal(sun->GetComponent<TransformComponent>()->GetForward(), { 0, -1, 0 }));

            Node* bulb = root->FindChild("Bulb", true);
            assert(bulb && bulb->HasComponent<PointLightComponent>());
            assert(Vec3Equal(bulb->GetComponent<TransformComponent>()->GetWorldPosition(), { 1, 2, 3 }));
            assert(Vec3Equal(bulb->GetComponent<PointLightComponent>()->GetRadiance(), { 2, 1, 0.5f }));

            // Spot: node con (0,0,5) của Rig (0,10,0) -> thế giới (0,10,5), chiếu theo -Z.
            Node* spot = root->FindChild("Spot", true);
            assert(spot && spot->GetParent() == root->FindChild("Rig", true) && spot->HasComponent<SpotLightComponent>());
            assert(Vec3Equal(spot->GetComponent<TransformComponent>()->GetWorldPosition(), { 0, 10, 5 }));
            assert(Vec3Equal(spot->GetComponent<TransformComponent>()->GetForward(), { 0, 0, -1 }));
            const SpotLightComponent* spotLight = spot->GetComponent<SpotLightComponent>();
            assert(FloatEqual(spotLight->InnerConeAngle, 0.2f) && FloatEqual(spotLight->OuterConeAngle, 0.5f));
        }
        assert(entities.GetAliveCount() == before); // Node huỷ cả cây
    }
    ECS::Shutdown();
    std::cout << "  -> Scene import to Node tree PASS!\n";
}

void TestSceneImportBuildsNodeTreeFlattened()
{
    TestResources resources;
    FileSceneImporter importer(&resources);
    auto path = [](const char* name) {
        return (std::filesystem::path(TEST_ASSET_DIR) / name).string();
    };
    // Quá giới hạn entity: gộp thành 1 node, đỉnh và đèn theo toạ độ thế giới.
    {
        auto scene = importer.ImportScene(path("features/gltf/lights.gltf").c_str(), 2);
        assert(scene && scene->Flattened && scene->Nodes.size() == 1 && scene->CountMeshes() == 1);
        assert(scene->Nodes[0].Lights.size() == 3);

        Unique<Node> root = Node::Create("Scene");
        Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "flat");
        assert(model && model->GetChildCount() == 3); // 3 đèn -> 3 node con
        Node* spot = model->FindChild("Spot");
        assert(spot && spot->HasComponent<SpotLightComponent>());
        assert(Vec3Equal(spot->GetComponent<TransformComponent>()->GetWorldPosition(), { 0, 10, 5 }));
        assert(Vec3Equal(spot->GetComponent<TransformComponent>()->GetForward(), { 0, 0, -1 }));
        Node* sun = model->FindChild("Sun");
        assert(sun && Vec3Equal(sun->GetComponent<TransformComponent>()->GetForward(), { 0, -1, 0 }));
    }
    ECS::Shutdown();
    std::cout << "  -> Flattened scene import PASS!\n";
}

void TestSceneImportBuildsNodeTreeShearAndTexture()
{
    TestResources resources;
    FileSceneImporter importer(&resources);
    auto path = [](const char* name) {
        return (std::filesystem::path(TEST_ASSET_DIR) / name).string();
    };
    // shear.gltf: node gốc có shear (bị bỏ khi đổi sang TRS), node con thì không.
    {
        auto scene = importer.ImportScene(path("features/gltf/shear.gltf").c_str(), 1000);
        assert(scene && scene->Nodes.size() == 2);
        assert(scene->Nodes[0].HasShear && !scene->Nodes[1].HasShear);
    }

    // Texture của vật liệu đi qua resource manager.
    {
        resources.externalCount = 0;
        auto scene = importer.ImportScene(path("features/gltf/textured.gltf").c_str(), 1000);
        assert(scene && scene->CountMeshes() == 1 && resources.externalCount == 1);
        Unique<Node> root = Node::Create("Scene");
        assert(Model::ModelNodeBuilder::Build(*scene, *root));
        bool found = false;
        root->Traverse([&](Node& node) {
            if (!node.HasComponent<MeshMaterialComponent>()) return;
            const PbrMaterialData* material =
                node.GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PbrMaterialData>();
            assert(material && material->BaseColorTexture == &resources.texture);
            found = true;
        });
        assert(found);
    }
    ECS::Shutdown();
    std::cout << "  -> Scene import shear and texture PASS!\n";
}

void TestSceneImportBuildsNodeTreeRefused()
{
    TestResources resources;
    FileSceneImporter importer(&resources);
    auto path = [](const char* name) {
        return (std::filesystem::path(TEST_ASSET_DIR) / name).string();
    };
    // Không đọc được file, hoặc scene rỗng.
    assert(!importer.ImportScene(path("features/glb/missing.glb").c_str(), 1000));
    assert(!importer.ImportScene(path("features/gltf/invalid.gltf").c_str(), 1000));
    assert(!importer.ImportScene(nullptr, 1000));
    assert(!importer.ImportScene("", 1000));
    {
        Unique<Node> root = Node::Create("Scene");
        assert(!Model::ModelNodeBuilder::Build(Model::ImportedScene(), *root));
    }

    ECS::Shutdown();
    std::cout << "  -> Scene import to Node tree PASS!\n";
}

// Cây Node (và bản gộp khi quá giới hạn entity) phải giữ đúng hình học của bản import phẳng cũ:
// cùng số đỉnh và cùng hộp bao theo toạ độ thế giới, trên nhiều file (gồm model FBX thật).
void TestSceneImportKeepsGeometry() {
    std::cout << "[RUN] Node tree keeps the geometry of the flattened import...\n";
    TestResources resources;
    Model::AssimpModelImporter reference(&resources);
    FileSceneImporter importer(&resources);
    const std::filesystem::path assets(TEST_ASSET_DIR);
    const std::string cube = (assets / "../../assets/models/Cube/Cube.fbx").string();
    // shear.gltf không có mặt ở đây: TRS bỏ shear nên hình học khác bản phẳng (xem TestSceneImportBuildsNodeTree).
    const std::string files[] = { (assets / "features/gltf/textured.gltf").string(), (assets / "features/glb/embedded.glb").string(),
        (assets / "features/glb/shared-image.glb").string(), (assets / "features/gltf/lights.gltf").string(), cube };

    for (const std::string& file : files) {
        auto flat = reference.Import(file.c_str());
        assert(flat);
        Model::AssimpBoundingBox expected;
        size_t expectedVertices = 0;
        const float unit = file == cube ? 0.01f : 1.0f; // The old import keeps the file's centimeters
        for (const auto& mesh : flat->GetMeshes()) {
            expectedVertices += mesh.Vertices.size();
            for (const auto& vertex : mesh.Vertices) expected.expand(vertex.Position * unit);
        }
        assert(expectedVertices > 0);
        const float tolerance = 1e-3f * std::max(1.0f, glm::length(expected.getMax() - expected.getMin()));

        // 1000 entity: cây đầy đủ; 1: buộc gộp thành một node.
        for (size_t maxEntities : { size_t(1000), size_t(1) }) {
            auto scene = importer.ImportScene(file.c_str(), maxEntities);
            assert(scene);
            assert(scene->Flattened == (maxEntities == 1));

            Unique<Node> root = Node::Create("Scene");
            Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "model");
            assert(model);

            Model::AssimpBoundingBox actual;
            size_t vertices = 0;
            root->Traverse([&](Node& node) {
                const MeshComponent* mesh = node.GetComponent<MeshComponent>();
                if (!mesh) return;
                const glm::mat4 world = node.GetComponent<TransformComponent>()->GetModelMatrix();
                for (const glm::vec3& position : mesh->GetMeshData().Positions) {
                    ++vertices;
                    actual.expand(glm::vec3(world * glm::vec4(position, 1.0f)));
                }
            });
            assert(vertices == expectedVertices);
            assert(Vec3Equal(actual.getMin(), expected.getMin(), tolerance));
            assert(Vec3Equal(actual.getMax(), expected.getMax(), tolerance));
            if (maxEntities == 1) assert(scene->Flattened && scene->Nodes.size() == 1);
        }
    }
    ECS::Shutdown();
    std::cout << "  -> Node tree geometry PASS!\n";
}

// Every length is in meters (SI). An FBX file says how many centimeters its unit is (Cube.fbx is Blender's default cube, 2 m
// wide, stored as 200), a COLLADA file how many meters (cube_with_2UVs.DAE is 2 inches wide), glTF is always in meters.
// OBJ, STL, PLY and 3DS don't say: their unit counts as a meter.
void TestSceneImportLengthsInMeters() {
    std::cout << "[RUN] Imported lengths in meters...\n";
    FileSceneImporter importer(nullptr);
    struct Sample { const char* File; glm::vec3 Size; };
    const Sample samples[] = {
        { "../../assets/models/Cube/Cube.fbx", { 2, 2, 2 } },
        { "models/fbx/Wolf_One_fbx7.4_binary.fbx", { 0.225f, 0.5757f, 1.015f } },
        { "models/fbx/cubes_with_mirroring_and_pivot.fbx", { 0.2093f, 0.305f, 0.3277f } }, // Its unit is 100 cm
        { "models/dae/cube_with_2UVs.DAE", { 0.0508f, 0.0508f, 0.0508f } },
        { "models/glb/TestCharacter.glb", { 0.8838f, 1.965f, 0.315f } },
        { "models/ply/cube_uv.ply", { 2, 2, 2 } },
    };
    for (const Sample& sample : samples) {
        const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / sample.File).string();
        // As a tree, then flattened into one node
        for (size_t maxEntities : { size_t(1000), size_t(1) }) {
            auto scene = importer.ImportScene(file.c_str(), maxEntities);
            assert(scene);
            Unique<Node> root = Node::Create("Scene");
            assert(Model::ModelNodeBuilder::Build(*scene, *root, "model"));
            Model::AssimpBoundingBox box;
            root->Traverse([&box](Node& node) {
                const MeshComponent* mesh = node.GetComponent<MeshComponent>();
                if (!mesh) return;
                const glm::mat4 world = node.GetComponent<TransformComponent>()->GetModelMatrix();
                for (const glm::vec3& position : mesh->GetMeshData().Positions) box.expand(glm::vec3(world * glm::vec4(position, 1.0f)));
            });
            const glm::vec3 size = box.getMax() - box.getMin();
            std::cout << "  " << sample.File << (scene->Flattened ? " (flattened)" : "") << ": " << size.x << " x " << size.y << " x " << size.z << " m\n";
            assert(Vec3Equal(size, sample.Size, 1e-3f * glm::length(sample.Size)));
        }
    }
    ECS::Shutdown();
    std::cout << "  -> Lengths in meters PASS!\n";
}

// Gộp thành một node thì transform được áp vào đỉnh: node có scale âm phải đảo thứ tự đỉnh, nếu không mặt trước của
// tam giác quay ngược với normal và bị bỏ khi cull.
void TestSceneImportFlattenMirroredWinding() {
    std::cout << "[RUN] Flattening a mirrored node keeps its triangles facing their normals...\n";
    FileSceneImporter importer(nullptr);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/double_sided.gltf").string();
    auto scene = importer.ImportScene(file.c_str(), 1);
    assert(scene && scene->Flattened && scene->CountMeshes() == 3);
    for (const auto& mesh : scene->Nodes.at(0).Meshes) {
        const auto& data = mesh.Data;
        assert(data.Indices.size() == 3 && data.Normals.size() == 3);
        const glm::vec3 first = data.Positions[data.Indices[0]];
        const glm::vec3 facing = glm::cross(data.Positions[data.Indices[1]] - first, data.Positions[data.Indices[2]] - first);
        assert(glm::dot(facing, data.Normals[data.Indices[0]]) > 0.0f);
    }
    std::cout << "  -> Mirrored winding PASS!\n";
}

// Renderer chỉ vẽ tam giác: mesh lẫn đường/điểm chỉ giữ tam giác, và đỉnh riêng của đường/điểm (normal NaN, nằm xa
// tam giác) không được còn lại trong mesh. Đường đứng trước tam giác trong file nên chỉ số phải được đánh lại.
void TestSceneImportMixedPrimitives() {
    std::cout << "[RUN] Importing a mesh that mixes a triangle with a line and a point...\n";
    const auto root = WriteModelFiles("ip_mixed_primitives", { { "mixed.obj",
        "v 5 5 5\nv 9 9 9\nv 0 0 0\nv 1 0 0\nv 0 1 0\nv 7 7 7\n"
        "l 1 2\nf 3 4 5\np 6\n" } });
    Model::AssimpSceneImporter importer(nullptr);
    const std::string file = (root / "mixed.obj").string();
    for (const size_t maxEntities : { size_t(1000), size_t(1) }) { // cây node, rồi gộp thành một node
        auto scene = importer.ImportScene(file.c_str(), maxEntities);
        assert(scene && scene->Flattened == (maxEntities == 1) && scene->CountMeshes() == 1);
        for (const auto& node : scene->Nodes) {
            for (const auto& mesh : node.Meshes) {
                const auto& data = mesh.Data;
                assert(data.IsValid() && data.Indices.size() == 3 && data.Positions.size() == 3 && data.Normals.size() == 3);
                const glm::vec3 corners[3] = { glm::vec3(0, 0, 0), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0) };
                for (size_t i = 0; i < 3; i++) {
                    assert(glm::distance(data.Positions[data.Indices[i]], corners[i]) < 1e-5f);
                    assert(glm::distance(data.Normals[data.Indices[i]], glm::vec3(0, 0, 1)) < 1e-5f); // sai cả khi NaN
                }
            }
        }
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> Mixed primitives PASS!\n";
}

// File chỉ có đường, hoặc đám mây điểm (không có mặt nào), không được thành tam giác giả: đọc được nhưng không có mesh.
void TestSceneImportWithoutTriangles() {
    std::cout << "[RUN] Importing files with only lines or points gives no mesh...\n";
    const auto root = WriteModelFiles("ip_without_triangles", {
        { "lines.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\nl 1 2\nl 2 3\nl 3 4\n" },
        { "points.ply", "ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\nproperty float y\nproperty float z\nend_header\n"
                        "0 0 0\n1 0 0\n0 1 0\n0 0 1\n" } });
    Model::AssimpSceneImporter importer(nullptr);
    for (const char* name : { "lines.obj", "points.ply" }) {
        const std::string file = (root / name).string();
        for (const size_t maxEntities : { size_t(1000), size_t(1) }) {
            auto scene = importer.ImportScene(file.c_str(), maxEntities);
            assert(scene && !scene->Nodes.empty() && scene->CountMeshes() == 0);
        }
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> Files without triangles PASS!\n";
}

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

// Những gì file có mà AssimpSceneImporter bỏ qua phải nằm trong ImportedScene::Warnings, để Editor báo cho người dùng.
void TestSceneImportWarnings()
{
    std::cout << "[RUN] The parts of a file that Assimp reads and the importer skips are reported...\n";
    const std::string collada = R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><up_axis>Y_UP</up_axis></asset>
<library_cameras><camera id="cam" name="Shot"><optics><technique_common><perspective>
<yfov>45</yfov><aspect_ratio>1</aspect_ratio><znear>0.1</znear><zfar>10</zfar></perspective></technique_common></optics></camera></library_cameras>
<library_lights><light id="sky" name="Sky"><technique_common><ambient><color>1 1 1</color></ambient></technique_common></light></library_lights>
<library_geometries><geometry id="geo"><mesh>
<source id="pos"><float_array id="pos-array" count="9">0 0 0 1 0 0 0 1 0</float_array>
<technique_common><accessor source="#pos-array" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="vert"><input semantic="POSITION" source="#pos"/></vertices>
<triangles count="1"><input semantic="VERTEX" source="#vert" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_animations><animation id="move">
<source id="in"><float_array id="in-array" count="2">0 1</float_array>
<technique_common><accessor source="#in-array" count="2" stride="1"><param name="TIME" type="float"/></accessor></technique_common></source>
<source id="out"><float_array id="out-array" count="6">0 0 0 1 0 0</float_array>
<technique_common><accessor source="#out-array" count="2" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<source id="curve"><Name_array id="curve-array" count="2">LINEAR LINEAR</Name_array>
<technique_common><accessor source="#curve-array" count="2" stride="1"><param name="INTERPOLATION" type="name"/></accessor></technique_common></source>
<sampler id="sampler"><input semantic="INPUT" source="#in"/><input semantic="OUTPUT" source="#out"/><input semantic="INTERPOLATION" source="#curve"/></sampler>
<channel source="#sampler" target="node/translate"/></animation></library_animations>
<library_visual_scenes><visual_scene id="scene">
<node id="node"><translate sid="translate">0 0 0</translate><instance_geometry url="#geo"/></node>
<node id="eye"><instance_camera url="#cam"/></node><node id="air"><instance_light url="#sky"/></node>
</visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#scene"/></scene>
</COLLADA>
)";
    const auto root = WriteModelFiles(
        "ip_import_warnings",
        {{"skipped.dae", collada},
         {"clean.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"},
         {"line.obj", "o part\nv 0 0 0\nv 1 0 0\nv 0 1 0\nl 1 2\nf 1 2 3\n"},
         {"missing.obj", "mtllib missing.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nusemtl paint\nf 1/1 2/1 3/1\n"},
         {"missing.mtl", "newmtl paint\nmap_Kd nowhere.png\n"}}
    );
    // Như resource manager thật: ảnh không có thì trả về nullptr.
    class NoImages : public TestResources
    {
    public:
        CoreEngine::ITexture* CreateTexture(
            const std::string&, CoreEngine::TextureColorSpace, const CoreEngine::TextureConfiguration&
        ) override
        {
            return nullptr;
        }
    };
    NoImages resources;
    Model::AssimpSceneImporter importer(&resources);
    // Các cảnh báo của file, mỗi cảnh báo phải chứa đúng một trong các đoạn chữ mong đợi.
    const auto check =
        [&](const std::filesystem::path& file, size_t maxEntities, const std::vector<std::string>& parts) {
            const auto scene = importer.ImportScene(file.string().c_str(), maxEntities);
            assert(scene && scene->Warnings.size() == parts.size());
            for (const std::string& part : parts)
            {
                const auto matches = std::ranges::count_if(scene->Warnings, [&](const std::string& warning) {
                    return warning.find(part) != std::string::npos;
                });
                assert(matches == 1);
            }
        };
    check(root / "skipped.dae", 1000, {"light 'air'"});
    check(root / "skipped.dae", 1, {"1 animation(s)", "1 camera(s)", "light 'air'", "merged into one node"});
    check(root / "clean.obj", 1000, {});
    check(root / "line.obj", 1000, {"points or lines"});
    check(root / "missing.obj", 1000, {"nowhere.png"});
    std::filesystem::remove_all(root);

    const std::filesystem::path models = std::filesystem::path(TEST_ASSET_DIR) / "models";
    Model::AssimpSceneImporter withoutTextures(nullptr);
    const auto fox = withoutTextures.ImportScene((models / "gltf/Fox.gltf").string().c_str(), 1000);
    assert(fox && fox->Warnings.empty() && fox->Skins.size() == 1);
    assert(fox->Animations.size() == 3);
    std::cout << "  -> Import warnings PASS!\n";
}

// Một file COLLADA có một tam giác và các node đã cho.
std::string DaeWithNodes(const std::string& nodes)
{
    return R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><up_axis>Y_UP</up_axis></asset>
<library_geometries><geometry id="g"><mesh>
<source id="p"><float_array id="pa" count="9">0 0 0 1 0 0 0 1 0</float_array><technique_common><accessor source="#pa" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="v"><input semantic="POSITION" source="#p"/></vertices>
<triangles count="1"><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="s">
<node id="m" name="m"><instance_geometry url="#g"/></node>
)" + nodes +
        R"(
</visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#s"/></scene>
</COLLADA>
)";
}

// Như GltfImportShearScale, cho importer Assimp (file COLLADA ghi ma trận của node theo hàng).
void TestSceneImportShearScale()
{
    std::cout << "[RUN] Finding the shear of tiny and huge nodes read by Assimp...\n";
    const auto countSheared = [](const std::vector<glm::mat4>& matrices) {
        std::string nodes;
        for (size_t n = 0; n < matrices.size(); ++n)
        {
            std::string numbers;
            for (int i = 0; i < 16; ++i) numbers += std::format("{}{:.9g}", i ? " " : "", matrices[n][i % 4][i / 4]);
            nodes += std::format(R"(<node id="n{0}" name="n{0}"><matrix>{1}</matrix></node>)", n, numbers);
        }
        const auto root = WriteModelFiles("ip_shear_scale", {{"shear.dae", DaeWithNodes(nodes)}});
        const auto scene =
            Model::AssimpSceneImporter(nullptr).ImportScene((root / "shear.dae").string().c_str(), 100000);
        assert(scene && !scene->Flattened);
        std::filesystem::remove_all(root);
        size_t count = 0, seen = 0;
        for (const auto& node : scene->Nodes)
        {
            if (!node.Name.starts_with("n")) continue;
            ++seen;
            count += node.HasShear;
        }
        assert(seen == matrices.size());
        return count;
    };
    for (const float scale : {10000.0f, 1000.0f, 1.0f, 0.01f, 1e-3f, 1e-4f})
    {
        assert(countSheared(ShearedMatrices(2000, scale, 0.0f)) == 0);
        assert(countSheared(ShearedMatrices(200, scale, 1.0f)) == 200);
    }
    std::cout << "  -> Assimp shear scale PASS!\n";
}

// File không đọc được thì trả về nullptr, không ném ngoại lệ và không trả về cảnh rỗng.
void TestSceneImportUnreadableFiles()
{
    std::cout << "[RUN] Importing files that can't be read...\n";
    const auto root = WriteModelFiles(
        "ip_unreadable",
        {{"empty.fbx", ""},
         {"text.fbx", "not a model"},
         {"cut.dae", "<?xml version=\"1.0\"?><COLLADA"},
         {"empty.3ds", ""}}
    );
    std::filesystem::create_directories(root / "folder.fbx");
    std::filesystem::create_directories(root / "folder.gltf");
    FileSceneImporter importer(nullptr);
    for (const char* name :
         {"empty.fbx", "text.fbx", "cut.dae", "empty.3ds", "missing.fbx", "folder.fbx", "folder.gltf", "missing.glb"})
    {
        assert(!importer.ImportScene((root / name).string().c_str(), 1000));
    }
    assert(!importer.ImportScene("", 1000) && !importer.ImportScene(nullptr, 1000));
    std::filesystem::remove_all(root);
    std::cout << "  -> Unreadable files PASS!\n";
}
}

std::vector<TestCase> GetSceneImportTests()
{
    return {
        {"RealGltfImports", TestRealGltfImports},
        {"SceneImporterFactorySpec", TestSceneImporterFactorySpec},
        {"SceneImportBuildsNodeTree", TestSceneImportBuildsNodeTree},
        {"SceneImportBuildsNodeTreeFlattened", TestSceneImportBuildsNodeTreeFlattened},
        {"SceneImportBuildsNodeTreeShearAndTexture", TestSceneImportBuildsNodeTreeShearAndTexture},
        {"SceneImportBuildsNodeTreeRefused", TestSceneImportBuildsNodeTreeRefused},
        {"SceneImportKeepsGeometry", TestSceneImportKeepsGeometry},
        {"SceneImportLengthsInMeters", TestSceneImportLengthsInMeters},
        {"SceneImportFlattenMirroredWinding", TestSceneImportFlattenMirroredWinding},
        {"SceneImportMixedPrimitives", TestSceneImportMixedPrimitives},
        {"SceneImportWithoutTriangles", TestSceneImportWithoutTriangles},
        {"SceneImportLightRange", TestSceneImportLightRange},
        {"SceneImportFbxSpotCone", TestSceneImportFbxSpotCone},
        {"ModelNodeBuilderLightAndShadow", TestModelNodeBuilderLightAndShadow},
        {"ModelNodeBuilderTiltedLight", TestModelNodeBuilderTiltedLight},
        {"SceneImportWarnings", TestSceneImportWarnings},
        {"SceneImportShearScale", TestSceneImportShearScale},
        {"SceneImportUnreadableFiles", TestSceneImportUnreadableFiles},
    };
}
