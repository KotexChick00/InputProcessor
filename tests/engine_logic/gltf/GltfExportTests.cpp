#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <Model/Exporters/SceneExporterFactory.hpp>
#include <Model/Formats/Gltf/GltfAccessorReader.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <ECS/ECS.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <stb_image.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <variant>

using namespace CoreEngine;
using namespace Model;

namespace
{
void AssertSameTexture(const Model::ImportedScene& before, const CoreEngine::ITexture* a, const Model::ImportedScene& after, const CoreEngine::ITexture* b) {
    assert((a == nullptr) == (b == nullptr));
    if (!a) return;
    assert(ImageBytesOf(before, a) == ImageBytesOf(after, b));
    const auto sampler = [](const CoreEngine::ITexture* texture) { return static_cast<const ConfiguredTexture*>(texture)->Applied; };
    const auto x = sampler(a), y = sampler(b);
    assert(x.WrapSMethod == y.WrapSMethod && x.WrapTMethod == y.WrapTMethod && x.MinFilter == y.MinFilter && x.MagFilter == y.MagFilter);
}

void AssertSameScene(const Model::ImportedScene& before, const Model::ImportedScene& after) {
    assert(before.Nodes.size() == after.Nodes.size());
    for (size_t n = 0; n < before.Nodes.size(); ++n) {
        const Model::ImportedNode &a = before.Nodes[n], &b = after.Nodes[n];
        assert(a.Name == b.Name && a.Parent == b.Parent && a.Meshes.size() == b.Meshes.size() && a.Lights.size() == b.Lights.size());
        assert(
            Vec3Equal(a.Position, b.Position, 1e-6f) && Vec3Equal(a.Scale, b.Scale, 1e-6f) &&
            IsSameRotation(a.Rotation, b.Rotation, 1e-6f)
        );
        for (size_t m = 0; m < a.Meshes.size(); ++m) {
            const MeshData &x = a.Meshes[m].Data, &y = b.Meshes[m].Data;
            assert(a.Meshes.size() > 1 || a.Meshes[m].Name == b.Meshes[m].Name);
            assert(x.Positions == y.Positions && x.Indices == y.Indices && a.Meshes[m].HasVertexColors == b.Meshes[m].HasVertexColors && a.Meshes[m].CastShadows == b.Meshes[m].CastShadows);
            assert(x.Normals.size() == y.Normals.size() && x.Tangents.size() == y.Tangents.size() && x.TextureCoordinates.size() == y.TextureCoordinates.size() && x.Colors.size() == y.Colors.size());
            for (size_t i = 0; i < x.Normals.size(); ++i) assert(Vec3Equal(glm::normalize(x.Normals[i]), y.Normals[i], 1e-6f));
            for (size_t i = 0; i < x.Tangents.size(); ++i) assert(Vec3Equal(glm::normalize(glm::vec3(x.Tangents[i])), glm::vec3(y.Tangents[i]), 1e-6f) && x.Tangents[i].w == y.Tangents[i].w);
            for (size_t i = 0; i < x.TextureCoordinates.size(); ++i) assert(Vec3Equal(glm::vec3(x.TextureCoordinates[i], 0), glm::vec3(y.TextureCoordinates[i], 0), 1e-6f * std::max(1.0f, glm::length(x.TextureCoordinates[i]))));
            for (size_t i = 0; i < x.Colors.size(); ++i) assert(x.Colors[i].Red == y.Colors[i].Red && x.Colors[i].Green == y.Colors[i].Green && x.Colors[i].Blue == y.Colors[i].Blue && x.Colors[i].Alpha == y.Colors[i].Alpha);
            const Model::ImportedMaterial &p = a.Meshes[m].Material, &q = b.Meshes[m].Material;
            assert(p.BaseColor == q.BaseColor && p.Alpha == q.Alpha && (p.Alpha != Model::AlphaMode::Mask || p.AlphaCutoff == q.AlphaCutoff));
            assert(p.Shading.index() == q.Shading.index());
            if (const auto* phong = std::get_if<Model::ImportedPhong>(&p.Shading))
            {
                const auto& other = std::get<Model::ImportedPhong>(q.Shading);
                assert(
                    phong->Ambient == other.Ambient && phong->Specular == other.Specular &&
                    phong->Shininess == other.Shininess
                );
                AssertSameTexture(before, phong->SpecularTexture, after, other.SpecularTexture);
            }
            else
            {
                const auto &x = std::get<Model::ImportedPbr>(p.Shading), &y = std::get<Model::ImportedPbr>(q.Shading);
                assert(x.Metallic == y.Metallic && x.Roughness == y.Roughness);
            }
            assert((!p.NormalTexture || p.NormalScale == q.NormalScale));
            assert(q.Sides == (p.Sides == Model::FaceSides::Single ? Model::FaceSides::Single : Model::FaceSides::Double)); // glTF chỉ có có/không
            AssertSameTexture(before, p.BaseColorTexture, after, q.BaseColorTexture);
            AssertSameTexture(before, p.NormalTexture, after, q.NormalTexture);
        }
        for (size_t l = 0; l < a.Lights.size(); ++l) {
            const Model::ImportedLight &x = a.Lights[l], &y = b.Lights[l];
            assert(x.Name == y.Name && x.Type == y.Type && x.Color == y.Color && x.Intensity == y.Intensity && x.Range == y.Range && x.CastShadows == y.CastShadows);
            assert(x.Type != Model::LightType::Spot || (x.InnerConeAngle == y.InnerConeAngle && x.OuterConeAngle == y.OuterConeAngle));
            assert(Vec3Equal(x.Position, y.Position, 1e-6f) && (x.Type == Model::LightType::Point || Vec3Equal(x.Direction, y.Direction, 1e-6f)));
        }
    }
}

void TestGltfExportRoundTrip() {
    std::cout << "[RUN] Exporting models and opening them again...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    const auto root = WriteModelFiles("ip_gltf_export", {});
    for (const char* name : { "features/gltf/alpha_modes.gltf", "features/gltf/alpha_modes_mask.gltf", "features/gltf/double_sided.gltf", "features/gltf/lights.gltf",
             "features/gltf/normal_map.gltf", "features/gltf/texture_wrap.gltf", "models/glb/TestCharacter.glb", "models/fbx/Wolf_One_fbx7.4_binary.fbx" }) {
        ExportResources resources;
        const auto scene = FileSceneImporter(&resources).ImportScene((assets / name).string().c_str(), 1000);
        assert(scene && !scene->Nodes.empty());
        for (auto& node : scene->Nodes) { // đèn của FBX lệch hướng với node nên thành node con khi xuất, xem GltfExportValues
            if (std::string(name).ends_with(".fbx")) node.Lights.clear();
        }
        for (const char* extension : { ".gltf", ".glb" }) {
            const std::filesystem::path file = root / (std::filesystem::path(name).stem().string() + extension);
            assert(Model::GltfSceneExporter().ExportScene(*scene, file.string().c_str()));
            const auto again = FileSceneImporter(&resources).ImportScene(file.string().c_str(), 1000);
            assert(again && again->Warnings.empty());
            AssertSameScene(*scene, *again);
        }
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> glTF round trip PASS!\n";
}

void TestGltfExportValues() {
    std::cout << "[RUN] Checking the values an exported glTF holds...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = (root / "scene.gltf").string();
    const auto exportScene = [&](const Model::ImportedScene& scene) {
        assert(Model::GltfSceneExporter().ExportScene(scene, file.c_str()));
        return GltfReader::ReadFile(root / "scene.gltf");
    };
    {
        Model::ImportedScene scene = MakeTriangleScene();
        const GltfDocument plain = exportScene(scene);
        assert(
            plain.Materials[0].Phong == Model::GltfPhongExtras() && plain.Materials[0].DoubleSided &&
            plain.Materials[0].MetallicFactor == 0
        );
        assert(plain.Accessors[0].Min == (std::vector<double>{ -1, 0, 0 }) && plain.Accessors[0].Max == (std::vector<double>{ 1, 2, static_cast<double>(0.1f) }));
        const int normals = plain.Meshes[0].Primitives[0].Attributes.at("NORMAL"), indices = plain.Meshes[0].Primitives[0].Indices;
        assert(GltfAccessorReader(plain).ReadFloats(normals, GltfAccessorType::Vec3) == (std::vector<float>{ 0, 0, 1, 0, 0, 1, 0, 0, 1 }));
        assert(plain.Accessors[static_cast<size_t>(indices)].ComponentType == GltfComponentType::UnsignedShort);

        auto& material = std::get<Model::ImportedPhong>(scene.Nodes[0].Meshes[0].Material.Shading);
        material.Specular = glm::vec3(0.5f);
        material.Shininess = 64;
        material.Ambient = glm::vec3(0.2f);
        const GltfDocument phong = exportScene(scene);
        assert(FloatEqual(phong.Materials[0].RoughnessFactor, std::pow(2.0f / 66.0f, 0.25f), 1e-6f));
        const auto again = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        const auto& read = std::get<Model::ImportedPhong>(again->Nodes[0].Meshes[0].Material.Shading);
        assert(read.Specular == material.Specular && read.Shininess == 64 && read.Ambient == material.Ambient);

        // 65535 đỉnh: 65535 là chỉ số "bắt đầu lại" nên không được dùng, chỉ số lớn nhất 65534 vẫn vừa 16 bit.
        MeshData& data = scene.Nodes[0].Meshes[0].Data;
        data.Normals.clear();
        data.TextureCoordinates.clear();
        for (const size_t count : { size_t{ 65535 }, size_t{ 65536 } }) {
            data.Positions.resize(count);
            const GltfDocument large = exportScene(scene);
            assert(large.Accessors[static_cast<size_t>(large.Meshes[0].Primitives[0].Indices)].ComponentType == (count == 65535 ? GltfComponentType::UnsignedShort : GltfComponentType::UnsignedInt));
        }
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> Exported glTF material and index values PASS!\n";
}

void TestGltfExportValuesLights()
{
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = (root / "scene.gltf").string();
    const auto exportScene = [&](const Model::ImportedScene& scene) {
        assert(Model::GltfSceneExporter().ExportScene(scene, file.c_str()));
        return GltfReader::ReadFile(root / "scene.gltf");
    };
    {
        Model::ImportedScene scene;
        Model::ImportedNode& node = scene.Nodes.emplace_back();
        node.Name = "lamps";
        node.Rotation = glm::angleAxis(0.5f, glm::vec3(0, 1, 0));
        Model::ImportedLight& spot = node.Lights.emplace_back();
        spot.Name = "spot";
        spot.Type = Model::LightType::Spot;
        spot.Position = { 1, 2, 3 };
        spot.Direction = { 0, -1, 0 };
        spot.Color = { 4, 2, 0 }; // Assimp gộp cường độ vào màu
        spot.Range = 1000;        // của engine: không giới hạn
        spot.InnerConeAngle = spot.OuterConeAngle = 0.5f;
        Model::ImportedLight& wide = node.Lights.emplace_back(spot);
        wide.Name = "wide";
        wide.Range = 20;
        wide.InnerConeAngle = -1;
        wide.OuterConeAngle = 3;
        const GltfDocument document = exportScene(scene);
        assert(document.Nodes.size() == 3 && document.Nodes[0].Light == -1 && document.Lights.size() == 2 && document.Buffers.empty());
        assert(!document.Lights[0].Range && document.Lights[0].Color == glm::vec3(1, 0.5f, 0) && document.Lights[0].Intensity == 4);
        assert(document.Lights[0].InnerConeAngle < document.Lights[0].OuterConeAngle && document.Lights[0].OuterConeAngle == 0.5f);
        assert(document.Lights[1].Range == 20.0f && document.Lights[1].InnerConeAngle == 0);
        assert(static_cast<double>(document.Lights[1].OuterConeAngle) <= 1.5707963267948966 && document.Lights[1].OuterConeAngle > 1.57f);
        const auto again = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        const Model::ImportedNode& lamp = again->Nodes.at(1);
        assert(lamp.Name == "spot" && lamp.Parent == 0 && Vec3Equal(lamp.Position, { 1, 2, 3 }) && Vec3Equal(lamp.Rotation * glm::vec3(0, 0, -1), { 0, -1, 0 }, 1e-6f));
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> Exported glTF lights PASS!\n";
}

void TestGltfExportValuesSharedMaterials()
{
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = (root / "scene.gltf").string();
    const auto exportScene = [&](const Model::ImportedScene& scene) {
        assert(Model::GltfSceneExporter().ExportScene(scene, file.c_str()));
        return GltfReader::ReadFile(root / "scene.gltf");
    };
    // Hai vật dùng cùng vật liệu thì file chỉ có một vật liệu.
    {
        Model::ImportedScene scene = MakeTriangleScene();
        scene.Nodes.push_back(scene.Nodes[0]);
        assert(exportScene(scene).Materials.size() == 1);
        scene.Nodes[1].Meshes[0].Material.BaseColor = { 1.5f, -1, 0, 1 };
        const GltfDocument document = exportScene(scene);
        assert(document.Materials.size() == 2 && document.Materials[1].BaseColorFactor == glm::vec4(1, 0, 0, 1) && document.Scenes[0].Nodes == (std::vector<int>{ 0, 1 }));
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> Exported glTF shared materials PASS!\n";
}

void TestGltfExportValuesNotFinite()
{
    // Số không hữu hạn ở bất cứ đâu: không ghi gì.
    const auto empty = WriteModelFiles("ip_gltf_export", {});
    const float nan = std::numeric_limits<float>::quiet_NaN(), infinity = std::numeric_limits<float>::infinity();
    const std::vector<std::function<void(Model::ImportedNode&)>> breaks{
        [&](Model::ImportedNode& node) { node.Meshes[0].Data.Positions[1].y = nan; },
        [&](Model::ImportedNode& node) { node.Meshes[0].Data.Normals[2].x = infinity; },
        [&](Model::ImportedNode& node) { node.Meshes[0].Data.TextureCoordinates[0].x = nan; },
        [&](Model::ImportedNode& node) { node.Meshes[0].Data.Indices[0] = 3; },
        [&](Model::ImportedNode& node) { node.Meshes[0].Material.BaseColor.g = nan; },
        [&](Model::ImportedNode& node) {
            std::get<Model::ImportedPhong>(node.Meshes[0].Material.Shading).Shininess = infinity;
        },
        [&](Model::ImportedNode& node) { node.Position.x = infinity; },
        [&](Model::ImportedNode& node) { node.Rotation = glm::quat(0, 0, 0, 0); },
        [&](Model::ImportedNode& node) { node.Lights.emplace_back().Intensity = nan; },
        [&](Model::ImportedNode& node) { node.Parent = 0; }, // cha của chính nó
        [&](Model::ImportedNode& node) { node.Parent = 5; },
    };
    for (const auto& breakNode : breaks) {
        Model::ImportedScene scene = MakeTriangleScene();
        breakNode(scene.Nodes[0]);
        assert(!Model::GltfSceneExporter().ExportScene(scene, (empty / "broken.gltf").string().c_str()));
        assert(!Model::GltfSceneExporter().ExportScene(scene, (empty / "broken.glb").string().c_str()));
        assert(std::filesystem::is_empty(empty));
    }
    std::filesystem::remove_all(empty);
    std::cout << "  -> Exported glTF values PASS!\n";
}

// Emissive của Phong: giá trị đúng nằm trong extras, còn trường chuẩn (tuyến tính, không quá 1) là cho trình xem khác.
void TestGltfExportPhongEmissive()
{
    std::cout << "[RUN] Exporting the emissive of a Phong material...\n";
    const std::filesystem::path image = std::filesystem::path(TEST_ASSET_DIR) / "features/textures/texture.png";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = ToUtf8(root / "scene.gltf");
    ExportResources resources;
    Model::ImportedScene scene = MakeTriangleScene();
    CoreEngine::ITexture* texture = resources.CreateTextureFromMemory(nullptr, 0);
    auto& material = std::get<Model::ImportedPhong>(scene.Nodes[0].Meshes[0].Material.Shading);
    material.Emissive = {2.0f, 0.5f, 0.0f};
    material.EmissiveTexture = texture;
    scene.Textures.push_back({texture, ToUtf8(image), nullptr, {}});
    assert(Model::GltfSceneExporter().ExportScene(scene, file.c_str()));

    const GltfDocument document = GltfReader::ReadFile(root / "scene.gltf");
    const Model::GltfMaterial& written = document.Materials.at(0);
    assert(Vec3Equal(written.EmissiveFactor, {1.0f, std::pow(0.25f, 2.2f), 0.0f}, 1e-6f));
    assert(FloatEqual(written.EmissiveStrength, std::pow(2.0f, 2.2f), 1e-5f));
    assert(written.EmissiveTexture.Index == 0);
    assert(
        written.Phong && written.Phong->EmissiveTexture.Index == 0 &&
        written.Phong->Emissive == glm::vec3(2.0f, 0.5f, 0.0f)
    );
    assert(std::ranges::count(document.ExtensionsUsed, "KHR_materials_emissive_strength") == 1);

    const auto again = Model::GltfSceneImporter(&resources).ImportScene(file.c_str(), 1000);
    assert(again && again->Warnings.empty());
    const auto& read = std::get<Model::ImportedPhong>(again->Nodes[0].Meshes[0].Material.Shading);
    assert(read.Emissive == glm::vec3(2.0f, 0.5f, 0.0f));
    assert(ImageBytesOf(*again, read.EmissiveTexture) == ReadFileBytes(image));

    // Qua cây Node và trở lại.
    {
        const Unique<Node> tree = Node::Create("Again");
        assert(Model::ModelNodeBuilder::Build(*again, *tree));
        const auto* component = tree->FindChild("triangle", true)->GetComponent<MeshMaterialComponent>();
        const auto* data = component ? component->GetMaterialDataAs<PhongMaterialData>() : nullptr;
        assert(data && data->Emissive.Red == 2.0f && data->Emissive.Green == 0.5f && data->Emissive.Blue == 0.0f);
        assert(data->EmissiveTexture == read.EmissiveTexture);
        const Model::ImportedScene back = Model::NodeTreeReader::Read(*tree, [&](CoreEngine::ITexture* wanted) {
            const auto found = std::ranges::find(again->Textures, wanted, &Model::ImportedTexture::Texture);
            return found == again->Textures.end() ? Model::ImportedTexture() : *found;
        });
        assert(back.Warnings.empty());
        const auto node = std::ranges::find(back.Nodes, "triangle", &Model::ImportedNode::Name);
        assert(node != back.Nodes.end());
        const auto& phong = std::get<Model::ImportedPhong>(node->Meshes.at(0).Material.Shading);
        assert(phong.Emissive == glm::vec3(2.0f, 0.5f, 0.0f) && phong.EmissiveTexture == read.EmissiveTexture);
    }
    ECS::Shutdown();
    std::filesystem::remove_all(root);
    std::cout << "  -> Phong emissive PASS!\n";
}

// Dữ liệu dùng chung chỉ được ghi một lần, và mỗi node vẫn đọc lại đúng dữ liệu của nó.
void TestGltfExportSharedData()
{
    std::cout << "[RUN] Exporting data that several nodes share...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = (root / "scene.gltf").string();
    const auto exportScene = [&](const Model::ImportedScene& scene) {
        assert(Model::GltfSceneExporter().ExportScene(scene, file.c_str()));
        return GltfReader::ReadFile(root / "scene.gltf");
    };
    const auto attribute = [](const GltfDocument& document, size_t node, const char* name) {
        const int mesh = document.Nodes[node].Mesh;
        return document.Meshes[static_cast<size_t>(mesh)].Primitives[0].Attributes.at(name);
    };
    const GltfDocument single = exportScene(MakeTriangleScene());

    // Cùng hình học, khác vật liệu: hai mesh, một bộ accessor.
    Model::ImportedScene scene = MakeTriangleScene();
    scene.Nodes.push_back(scene.Nodes[0]);
    scene.Nodes[1].Name = "red";
    scene.Nodes[1].Parent = 0; // nhiều node gốc thì importer thêm node ROOT
    scene.Nodes[1].Meshes[0].Material.BaseColor = {1, 0, 0, 1};
    const GltfDocument recolored = exportScene(scene);
    assert(recolored.Meshes.size() == 2 && recolored.Materials.size() == 2);
    assert(recolored.Accessors == single.Accessors && recolored.BufferViews == single.BufferViews);
    assert(recolored.Buffers[0].Data == single.Buffers[0].Data);

    // Cùng cả vật liệu: một mesh. Tên node và việc đổ bóng là của từng node.
    scene.Nodes[1].Meshes[0].Material = scene.Nodes[0].Meshes[0].Material;
    scene.Nodes[1].Meshes[0].CastShadows = false;
    const GltfDocument repeated = exportScene(scene);
    assert(repeated.Meshes == single.Meshes && repeated.Nodes[0].Mesh == 0 && repeated.Nodes[1].Mesh == 0);
    const auto again = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(again && again->Nodes.size() == 2 && again->Nodes[1].Name == "red");
    assert(again->Nodes[0].Meshes[0].CastShadows && !again->Nodes[1].Meshes[0].CastShadows);
    for (const Model::ImportedNode& node : again->Nodes)
    {
        assert(node.Meshes[0].Data.Positions == scene.Nodes[0].Meshes[0].Data.Positions);
    }

    // Mesh khác tên thì giữ cả hai tên, dữ liệu vẫn chỉ ghi một lần.
    scene.Nodes[1].Meshes[0].Name = "copy";
    const GltfDocument renamed = exportScene(scene);
    assert(renamed.Meshes.size() == 2 && renamed.Meshes[0].Name == "shape" && renamed.Meshes[1].Name == "copy");
    assert(renamed.Meshes[0].Primitives == renamed.Meshes[1].Primitives && renamed.Accessors == single.Accessors);

    // Vật thứ hai khác một đỉnh, vật thứ ba lại giống vật đầu: min và max không được lẫn giữa hai accessor vị trí.
    scene.Nodes.push_back(scene.Nodes[0]);
    scene.Nodes[1].Meshes[0].Data.Positions[1].x = 5;
    const GltfDocument mixed = exportScene(scene);
    const int first = attribute(mixed, 0, "POSITION"), moved = attribute(mixed, 1, "POSITION");
    assert(first != moved && attribute(mixed, 2, "POSITION") == first && mixed.Meshes.size() == 2);
    assert(attribute(mixed, 1, "NORMAL") == attribute(mixed, 0, "NORMAL"));
    assert(mixed.Accessors[static_cast<size_t>(first)] == single.Accessors[static_cast<size_t>(first)]);
    assert(mixed.Accessors[static_cast<size_t>(moved)].Max == (std::vector<double>{5, 2, static_cast<double>(0.1f)}));

    // Vị trí trùng từng byte với normal (như quả cầu bán kính 1) vẫn là hai accessor: chỉ vị trí có min và max.
    scene = MakeTriangleScene();
    MeshData& data = scene.Nodes[0].Meshes[0].Data;
    data.Positions = data.Normals = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const GltfDocument sphere = exportScene(scene);
    const int normals = attribute(sphere, 0, "NORMAL");
    assert(attribute(sphere, 0, "POSITION") != normals && sphere.Accessors[static_cast<size_t>(normals)].Min.empty());

    std::filesystem::remove_all(root);
    std::cout << "  -> Shared glTF data PASS!\n";
}

// Animation sai thì cả file không được ghi.
void TestGltfExportAnimationProblems()
{
    std::cout << "[RUN] Refusing to export broken animations...\n";
    const std::string file = (WriteModelFiles("ip_gltf_export", {}) / "broken.glb").string();
    const auto isWritten = [&](const std::function<void(Model::ImportedAnimation&)>& change) {
        Model::ImportedScene scene = MakeTriangleScene();
        Model::ImportedAnimation& animation = scene.Animations.emplace_back();
        animation.Name = "walk";
        Model::ImportedAnimationChannel& channel = animation.Channels.emplace_back();
        channel.Times = {0, 1};
        channel.Values = {glm::vec4(0), glm::vec4(1, 2, 3, 0)};
        change(animation);
        const bool written = Model::GltfSceneExporter().ExportScene(scene, file.c_str());
        assert(written == std::filesystem::exists(file));
        std::filesystem::remove(file);
        return written;
    };
    const bool isFineWritten = isWritten([](Model::ImportedAnimation&) { });
    assert(isFineWritten);
    const std::vector<std::function<void(Model::ImportedAnimation&)>> changes{
        [](auto& animation) { animation.Channels[0].Node = 99; },
        [](auto& animation) { animation.Channels[0].Node = -1; },
        [](auto& animation) { animation.Channels[0].Times = {1, 1}; },
        [](auto& animation) { animation.Channels[0].Times = {-1, 1}; },
        [](auto& animation) { animation.Channels[0].Times = {0, NAN}; },
        [](auto& animation) { animation.Channels[0].Times = {0}; },
        [](auto& animation) { animation.Channels[0].Times.clear(), animation.Channels[0].Values.clear(); },
        [](auto& animation) { animation.Channels[0].Values[1].y = INFINITY; },
        [](auto& animation) { animation.Channels[0].Property = Model::AnimatedProperty::Rotation; }, // quaternion dài 0
        [](auto& animation) { animation.Channels.push_back(animation.Channels[0]); }, // hai channel trên một thuộc tính
        [](auto& animation) { animation.Channels.clear(); },
    };
    for (const auto& change : changes)
    {
        const bool isBrokenWritten = isWritten(change);
        assert(!isBrokenWritten);
    }
    std::cout << "  -> Broken animations PASS!\n";
}

}

// Cảnh không khớp nhau (mảng đỉnh lệch độ dài, texture lạ, camera không vẽ được, skin không có): từ chối, và bản đã xuất
// trước đó còn nguyên từng byte.
static void TestGltfExportRefusesInconsistentScenes()
{
    std::cout << "[RUN] Refusing to export inconsistent scenes over an older file...\n";
    const auto root = WriteModelFiles("ip_gltf_export_inconsistent", {});
    const std::string file = ToUtf8(root / "scene.gltf");
    ExportResources resources;
    CoreEngine::ITexture* unknown = resources.CreateTextureFromMemory(nullptr, 0); // không có trong Textures
    assert(Model::GltfSceneExporter().ExportScene(MakeTriangleScene(), file.c_str()));
    const std::string json = ReadFileBytes(root / "scene.gltf"), data = ReadFileBytes(root / "scene.bin");

    const std::vector<std::function<void(Model::ImportedNode&)>> breaks{
        [](Model::ImportedNode& node) { node.Meshes[0].Data.Normals.resize(2); },
        [](Model::ImportedNode& node) { node.Meshes[0].Data.TextureCoordinates.resize(4); },
        [](Model::ImportedNode& node) { node.Meshes[0].Data.Tangents.assign(2, {1, 0, 0, 1}); },
        [&](Model::ImportedNode& node) { node.Meshes[0].Material.BaseColorTexture = unknown; },
        [](Model::ImportedNode& node) { node.Meshes[0].Skin = 0; }, // cảnh không có skin nào
        [](Model::ImportedNode& node) { node.Camera.emplace().NearClip = 0.0f; },
        [](Model::ImportedNode& node) {
            Model::ImportedCamera& camera = node.Camera.emplace();
            camera.Type = Model::CameraType::Orthographic;
            camera.FarClip = 10.0f; // thiếu tỉ lệ: glTF không ghi được xmag
        }};
    for (const auto& breakNode : breaks)
    {
        Model::ImportedScene scene = MakeTriangleScene();
        scene.Nodes[0].Meshes[0].Data.Positions[0].x = -5.0f; // ghi được thì .bin phải khác bản cũ
        breakNode(scene.Nodes[0]);
        const bool written = Model::GltfSceneExporter().ExportScene(scene, file.c_str());
        assert(!written);
        assert(ReadFileBytes(root / "scene.gltf") == json && ReadFileBytes(root / "scene.bin") == data);
        // Không để lại file tạm hay thư mục ảnh.
        assert(std::distance(std::filesystem::directory_iterator(root), std::filesystem::directory_iterator()) == 2);
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> Inconsistent scenes PASS!\n";
}

// Đuôi file quyết định exporter, không kể hoa thường; chỉ glTF giữ cả cảnh, nên chỉ nó được tính là đã lưu cảnh.
static void TestSceneExporterFactorySpec()
{
    std::cout << "[RUN] Choosing the exporter of a file...\n";
    using Model::SceneExporterFactory;
    using Model::SceneExporterSpec;
    const std::vector<std::pair<const char*, SceneExporterSpec>> known{
        {"a.gltf", SceneExporterSpec::Gltf},
        {"D:/m\xC3\xB4.stl/a.GLB", SceneExporterSpec::Gltf},
        {"a.Stl", SceneExporterSpec::Stl},
        {"a.PLY", SceneExporterSpec::Ply},
        {"a.glb.obj", SceneExporterSpec::Obj}};
    for (const auto& [file, spec] : known)
    {
        assert(SceneExporterFactory::GetSpec(file) == spec);
        const auto exporter = SceneExporterFactory::Create(spec);
        assert(exporter->HoldsScene() == (spec == SceneExporterSpec::Gltf));
    }
    for (const char* file : {"", "a", "gltf", "a.fbx", "a.gltf/b", "a.gltf2", "a.obj.bak"})
    {
        assert(!SceneExporterFactory::GetSpec(file));
    }
    std::cout << "  -> Exporter choice PASS!\n";
}

std::vector<TestCase> GetGltfExportTests()
{
    return {
        {"GltfExportRefusesInconsistentScenes", TestGltfExportRefusesInconsistentScenes},
        {"SceneExporterFactorySpec", TestSceneExporterFactorySpec},
        {"GltfExportRoundTrip", TestGltfExportRoundTrip},
        {"GltfExportValues", TestGltfExportValues},
        {"GltfExportValuesLights", TestGltfExportValuesLights},
        {"GltfExportValuesSharedMaterials", TestGltfExportValuesSharedMaterials},
        {"GltfExportValuesNotFinite", TestGltfExportValuesNotFinite},
        {"GltfExportPhongEmissive", TestGltfExportPhongEmissive},
        {"GltfExportSharedData", TestGltfExportSharedData},
        {"GltfExportAnimationProblems", TestGltfExportAnimationProblems},
    };
}
