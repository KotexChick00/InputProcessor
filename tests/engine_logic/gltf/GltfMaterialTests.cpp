#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "GltfTestFiles.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <ECS/ECS.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/Formats/Gltf/GltfWriter.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <filesystem>
#include <format>
#include <functional>
#include <iostream>
#include <limits>
#include <string>
#include <variant>

using namespace CoreEngine;
using namespace Model;

namespace
{
// Mọi giá trị của một vật liệu PBR, mỗi giá trị khác mặc định và khác nhau.
void AssertPbrMaterial(
    const Node& node,
    const std::function<bool(const CoreEngine::ITexture*, const std::string&, CoreEngine::TextureColorSpace)>& isImage
)
{
    using CoreEngine::TextureColorSpace;
    const auto* component = node.GetComponent<MeshMaterialComponent>();
    const auto* material = component ? component->GetMaterialDataAs<PbrMaterialData>() : nullptr;
    assert(material && !component->GetShader());
    const auto isColor = [](const ColorRGBA& color, const glm::vec4& expected) {
        return glm::vec4(color.Red, color.Green, color.Blue, color.Alpha) == expected;
    };
    assert(isColor(material->BaseColor, {0.5f, 0.25f, 0.125f, 0.75f}));
    assert(material->Metallic == 0.25f && material->Roughness == 0.75f);
    assert(isColor(material->Emissive, {0.5f, 0.25f, 0, 1}) && material->EmissiveStrength == 4);
    assert(material->NormalScale == 0.5f && material->OcclusionStrength == 0.625f);
    assert(material->AlphaCutoff == 0.375f && material->DoubleSided && !material->UseVertexColor);
    assert(isImage(material->BaseColorTexture, "color.png", TextureColorSpace::Srgb));
    assert(isImage(material->EmissiveTexture, "color.png", TextureColorSpace::Srgb));
    assert(isImage(material->MetallicRoughnessTexture, "data.png", TextureColorSpace::Linear));
    assert(isImage(material->OcclusionTexture, "data.png", TextureColorSpace::Linear));
    assert(isImage(material->NormalTexture, "color.png", TextureColorSpace::Linear)); // ảnh màu mang thêm vai trò số đo
}

// Vật liệu metallic-roughness mở thành PBR với mọi hệ số và texture, mỗi ảnh được nạp theo vai trò: màu là sRGB, số đo là
// tuyến tính. Xuất rồi mở lại thì vẫn đủ, và ảnh mang hai vai trò chỉ được ghi một lần.
void TestGltfPbrMaterial()
{
    std::cout << "[RUN] Importing and exporting a metallic-roughness material...\n";
    const std::filesystem::path images = std::filesystem::path(TEST_ASSET_DIR) / "features/textures";
    const auto root = WriteModelFiles("ip_gltf_pbr", {});
    std::filesystem::copy_file(images / "texture.png", root / "color.png");
    std::filesystem::copy_file(images / "normal_tilt.png", root / "data.png");
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const std::string bytes = file.Write(
        std::format(
            R"("nodes":[{{"name":"model","mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":{}}},"material":0}}]}}],)",
            positions
        ) +
        R"("materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,0.125,0.75],"baseColorTexture":{"index":0},)"
        R"("metallicFactor":0.25,"roughnessFactor":0.75,"metallicRoughnessTexture":{"index":1}},)"
        R"("normalTexture":{"index":0,"scale":0.5},"occlusionTexture":{"index":1,"strength":0.625},)"
        R"("emissiveTexture":{"index":0},"emissiveFactor":[0.5,0.25,0],"alphaMode":"MASK","alphaCutoff":0.375,"doubleSided":true,)"
        R"("extensions":{"KHR_materials_emissive_strength":{"emissiveStrength":4}}}],)"
        R"("extensionsUsed":["KHR_materials_emissive_strength"],"extensionsRequired":["KHR_materials_emissive_strength"],)"
        R"("textures":[{"source":0},{"source":1}],"images":[{"uri":"color.png"},{"uri":"data.png"}])"
    );
    const auto build = [](const Model::ImportedScene& scene) {
        Unique<Node> tree = Node::Create("Scene");
        assert(Model::ModelNodeBuilder::Build(scene, *tree));
        return tree;
    };
    const auto check = [&](const Node& tree, const Model::ImportedScene& scene) {
        const Node* node = tree.FindChild("model", true);
        assert(node && scene.Warnings.empty() && scene.Textures.size() == 3); // color.png hai lần
        AssertPbrMaterial(
            *node, [&](const auto* texture, const std::string& name, CoreEngine::TextureColorSpace space) {
                return ImageBytesOf(scene, texture) == ReadFileBytes(root / name) &&
                    static_cast<const ConfiguredTexture*>(texture)->ColorSpace == space;
            }
        );
    };
    {
        ExportResources resources;
        const auto scene = ImportGltf(bytes, &resources, root);
        assert(scene && resources.Created.size() == 3);
        const Unique<Node> tree = build(*scene);
        check(*tree, *scene);

        const Model::ImportedScene read = Model::NodeTreeReader::Read(*tree, [&](CoreEngine::ITexture* wanted) {
            for (const Model::ImportedTexture& known : scene->Textures)
            {
                if (known.Texture == wanted) return known;
            }
            return Model::ImportedTexture();
        });
        assert(read.Warnings.empty() && read.Textures.size() == 3);
        for (const char* name : {"again.gltf", "again.glb"})
        {
            const std::string target = (root / name).string();
            assert(Model::GltfSceneExporter().ExportScene(read, target.c_str()));
            const GltfDocument document = GltfReader::ReadFile(root / name);
            assert(document.Images.size() == 2 && document.Textures.size() == 2 && document.Materials.size() == 1);
            const Model::GltfMaterial& written = document.Materials[0];
            assert(
                !written.Phong && written.EmissiveFactor == glm::vec3(0.5f, 0.25f, 0) && written.EmissiveStrength == 4
            );
            const auto again = Model::GltfSceneImporter(&resources).ImportScene(target.c_str(), 1000);
            assert(again);
            check(*build(*again), *again);
        }
    }
    ECS::Shutdown();
    std::filesystem::remove_all(root);
    std::cout << "  -> PBR material PASS!\n";
}

// Vật liệu nào của file mở thành PBR, và vật liệu nào vẫn là Phong.
void TestGltfImportShadingModel()
{
    std::cout << "[RUN] Choosing between PBR and Phong...\n";
    using Model::ImportedPbr, Model::ImportedPhong;
    const std::filesystem::path images = std::filesystem::path(TEST_ASSET_DIR) / "features/textures";
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const auto import = [&](const std::string& material, ExportResources& resources) {
        const std::string mesh = std::format(
            R"("nodes":[{{"mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":{}}}{}}}]}}],)",
            positions,
            material.empty() ? "" : R"(,"material":0)"
        );
        const auto scene = ImportGltf(
            file.Write(
                mesh + (material.empty() ? "" : "\"materials\":[" + material + "],") +
                R"("textures":[{"source":0}],"images":[{"uri":"texture.png"}])"
            ),
            &resources,
            images
        );
        assert(scene && scene->Warnings.empty());
        return scene->Nodes[0].Meshes[0].Material;
    };
    ExportResources none;

    // Đặc tả: không có vật liệu, hay vật liệu không nêu gì, là kim loại trắng nhám.
    for (const char* material : {"", "{}"})
    {
        const Model::ImportedMaterial read = import(material, none);
        const auto& pbr = std::get<ImportedPbr>(read.Shading);
        assert(read.BaseColor == glm::vec4(1));
        assert(pbr.Metallic == 1 && pbr.Roughness == 1 && pbr.Emissive == glm::vec3(0));
    }

    const std::string gloss =
        R"("extensions":{"KHR_materials_pbrSpecularGlossiness":{"diffuseFactor":[1,0.5,0,1],"diffuseTexture":{"index":0},"specularGlossinessTexture":{"index":0}}})";
    ExportResources glossOnly;
    const Model::ImportedMaterial phong = import("{" + gloss + "}", glossOnly);
    const CoreEngine::ITexture* specular = std::get<ImportedPhong>(phong.Shading).SpecularTexture;
    assert(phong.BaseColor.g == 0.5f);
    assert(phong.BaseColorTexture && specular == phong.BaseColorTexture && glossOnly.Created.size() == 1);
    assert(glossOnly.Created[0]->ColorSpace == CoreEngine::TextureColorSpace::Linear); // Phong tính trên màu đã mã hóa

    // Có cả hai khối: metallic-roughness là khối đầy đủ, khối kia không được nạp.
    ExportResources both;
    const Model::ImportedMaterial pbr =
        import(R"({"pbrMetallicRoughness":{"metallicFactor":0.5},)" + gloss + "}", both);
    assert(std::get<ImportedPbr>(pbr.Shading).Metallic == 0.5f && pbr.BaseColor == glm::vec4(1));
    assert(!pbr.BaseColorTexture && both.Created.empty());

    // extras.InputProcessor là dấu của vật liệu Phong do engine xuất, dù rỗng.
    ExportResources own;
    const Model::ImportedMaterial marked =
        import(R"({"pbrMetallicRoughness":{"baseColorTexture":{"index":0}},"extras":{"InputProcessor":{}}})", own);
    assert(std::holds_alternative<ImportedPhong>(marked.Shading) && marked.BaseColorTexture && own.Created.size() == 1);
    assert(own.Created[0]->ColorSpace == CoreEngine::TextureColorSpace::Linear);
    std::cout << "  -> Shading model PASS!\n";
}

// Vật liệu chỉ có specular-glossiness thành Phong: emissive chuẩn của nó (tuyến tính) được đổi sang màu đã mã hóa gamma.
void TestGltfMaterialGlossEmissive()
{
    std::cout << "[RUN] Reading the emissive of a specular-glossiness material...\n";
    const std::filesystem::path images = std::filesystem::path(TEST_ASSET_DIR) / "features/textures";
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const std::string mesh = std::format(
        R"("nodes":[{{"mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":{}}},"material":0}}]}}],)",
        positions
    );
    ExportResources resources;
    const auto scene = ImportGltf(
        file.Write(
            mesh +
            R"("materials":[{"emissiveFactor":[0.25,0,0],"emissiveTexture":{"index":0},)"
            R"("extensions":{"KHR_materials_pbrSpecularGlossiness":{}}}],)"
            R"("textures":[{"source":0}],"images":[{"uri":"texture.png"}])"
        ),
        &resources,
        images
    );
    assert(scene && scene->Warnings.empty());
    const auto& phong = std::get<Model::ImportedPhong>(scene->Nodes[0].Meshes[0].Material.Shading);
    assert(FloatEqual(phong.Emissive.r, std::pow(0.25f, 1.0f / 2.2f), 1e-6f));
    assert(phong.Emissive.g == 0 && phong.Emissive.b == 0);
    assert(phong.EmissiveTexture && resources.Created.size() == 1);
    assert(resources.Created[0]->ColorSpace == CoreEngine::TextureColorSpace::Linear);
    std::cout << "  -> Gloss emissive PASS!\n";
}

// Vật liệu Phong toàn giá trị mặc định vẫn mở lại thành Phong.
void TestGltfExportDefaultPhong()
{
    std::cout << "[RUN] Exporting a Phong material with the default values...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = (root / "scene.gltf").string();
    {
        const Unique<Node> scene = Node::Create("Scene");
        Node* node = scene->CreateChild("plain");
        node->AddComponent<TransformComponent>();
        node->AddComponent<MeshComponent>(MakeTriangleScene().Nodes[0].Meshes[0].Data);
        node->AddComponent<MeshMaterialComponent>();
        const Model::ImportedScene read = Model::NodeTreeReader::Read(*scene, [](CoreEngine::ITexture*) {
            return Model::ImportedTexture();
        });
        assert(Model::GltfSceneExporter().ExportScene(read, file.c_str()));
        const auto again = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        assert(again);
        const Unique<Node> opened = Node::Create("Again");
        assert(Model::ModelNodeBuilder::Build(*again, *opened));
        const auto* material = opened->FindChild("plain", true)->GetComponent<MeshMaterialComponent>();
        assert(material && material->GetMaterialDataAs<PhongMaterialData>());
    }
    ECS::Shutdown();
    std::filesystem::remove_all(root);
    std::cout << "  -> Default Phong material PASS!\n";
}

// Số của vật liệu PBR mà glTF không ghi được: ngoài khoảng thì về biên, không hữu hạn thì không ghi file.
void TestGltfExportPbrValues()
{
    std::cout << "[RUN] Exporting PBR values glTF has limits for...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    Model::ImportedScene scene = MakeTriangleScene();
    Model::ImportedMaterial& material = scene.Nodes[0].Meshes[0].Material;
    auto& pbr = material.Shading.emplace<Model::ImportedPbr>();
    const auto save = [&] {
        return Model::GltfSceneExporter().ExportScene(scene, (root / "scene.gltf").string().c_str());
    };
    const Model::ImportedMaterial good = material;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<std::function<void()>> breaks{
        [&] { pbr.Metallic = nan; },
        [&] { pbr.Roughness = nan; },
        [&] { pbr.Emissive.g = nan; },
        [&] { pbr.OcclusionStrength = nan; },
        [&] { pbr.EmissiveStrength = nan; },
        [&] {
            pbr.Emissive.r = 10;
            pbr.EmissiveStrength = std::numeric_limits<float>::max();
        },
    };
    for (const auto& breakMaterial : breaks)
    {
        breakMaterial();
        assert(!save() && std::filesystem::is_empty(root));
        material = good;
    }

    material.BaseColor = {2, 0.5f, -1, 1};
    pbr.Metallic = 1.5f;
    pbr.Roughness = -0.5f;
    pbr.Emissive = {0.5f, -1, 0};
    assert(save());
    const Model::GltfMaterial written = GltfReader::ReadFile(root / "scene.gltf").Materials.at(0);
    assert(written.BaseColorFactor == glm::vec4(1, 0.5f, 0, 1));
    assert(written.MetallicFactor == 1 && written.RoughnessFactor == 0);
    assert(written.EmissiveFactor == glm::vec3(0.5f, 0, 0) && written.EmissiveStrength == 1);
    assert(ReadFileBytes(root / "scene.gltf").find("extensions") == std::string::npos);

    // emissiveFactor không được quá 1: phần hơn chuyển sang độ mạnh, tích của hai số giữ nguyên.
    pbr.Emissive = {4, 2, 0};
    pbr.EmissiveStrength = 0.75f;
    assert(save());
    const Model::GltfMaterial bright = GltfReader::ReadFile(root / "scene.gltf").Materials.at(0);
    assert(bright.EmissiveFactor == glm::vec3(1, 0.5f, 0) && bright.EmissiveStrength == 3);
    std::filesystem::remove_all(root);
    std::cout << "  -> PBR values PASS!\n";
}

// Nhiều extension trên một vật liệu nằm chung một khối "extensions": khóa trùng nhau thì trình đọc chỉ thấy một.
void TestGltfMaterialExtensions()
{
    std::cout << "[RUN] Writing several extensions on one material...\n";
    GltfDocument document;
    Model::GltfMaterial& material = document.Materials.emplace_back();
    material.EmissiveFactor = {1, 1, 1};
    material.EmissiveStrength = 2.5f;
    material.SpecularGlossiness.emplace().GlossinessFactor = 0.5f;
    document.ExtensionsUsed = {"KHR_materials_emissive_strength", "KHR_materials_pbrSpecularGlossiness"};
    const std::string json = GltfWriter::WriteJson(document);
    assert(GltfReader::Read(AsBytes(json), {}) == document);
    const size_t first = json.find("\"extensions\"");
    assert(first != std::string::npos && json.find("\"extensions\"", first + 1) == std::string::npos);
    std::cout << "  -> Material extensions PASS!\n";
}

// KHR_materials_unlit: vật liệu PBR không nhận sáng. Các hệ số còn lại chỉ dành cho trình xem không biết extension này, nên
// vẫn phải giữ khi xuất lại.
void TestGltfUnlitMaterial()
{
    std::cout << "[RUN] Importing and exporting an unlit material...\n";
    const auto root = WriteModelFiles("ip_gltf_unlit", {});
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const auto import = [&](const std::string& material) {
        const std::string mesh = std::format(
            R"("nodes":[{{"name":"model","mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":{}}},"material":0}}]}}],)",
            positions
        );
        auto scene = ImportGltf(file.Write(mesh + "\"materials\":[" + material + "]"));
        assert(scene && scene->Warnings.empty());
        return scene;
    };
    const auto materialOf = [](const Node& tree) {
        const auto* material =
            tree.FindChild("model", true)->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PbrMaterialData>();
        assert(material);
        return *material;
    };
    const std::string factors =
        R"("pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,1,1],"metallicFactor":0,"roughnessFactor":0.875})";
    {
        const auto lit = import("{" + factors + "}");
        const auto unlit = import("{" + factors + R"(,"extensions":{"KHR_materials_unlit":{}}})");
        const Unique<Node> litTree = Node::Create("Lit"), tree = Node::Create("Unlit");
        assert(Model::ModelNodeBuilder::Build(*lit, *litTree) && Model::ModelNodeBuilder::Build(*unlit, *tree));
        assert(!materialOf(*litTree).Unlit && materialOf(*tree).Unlit && materialOf(*tree).BaseColor.Green == 0.25f);

        const Model::ImportedScene read = Model::NodeTreeReader::Read(*tree, [](CoreEngine::ITexture*) {
            return Model::ImportedTexture();
        });
        assert(read.Warnings.empty());
        assert(Model::GltfSceneExporter().ExportScene(read, (root / "unlit.gltf").string().c_str()));
        const GltfDocument document = GltfReader::ReadFile(root / "unlit.gltf");
        assert(document.ExtensionsUsed == std::vector<std::string>{"KHR_materials_unlit"});
        assert(document.ExtensionsRequired.empty()); // trình xem khác vẽ được bằng các hệ số còn lại
        const Model::GltfMaterial& written = document.Materials.at(0);
        assert(written.IsUnlit && written.MetallicFactor == 0 && written.RoughnessFactor == 0.875f);

        const auto again = Model::GltfSceneImporter(nullptr).ImportDocument(document, root, 1000);
        const Unique<Node> reopened = Node::Create("Again");
        assert(Model::ModelNodeBuilder::Build(*again, *reopened));
        assert(materialOf(*reopened).Unlit && materialOf(*reopened).Roughness == 0.875f);
    }
    ECS::Shutdown();
    std::filesystem::remove_all(root);
    std::cout << "  -> Unlit material PASS!\n";
}
}

std::vector<TestCase> GetGltfMaterialTests()
{
    return {
        {"GltfPbrMaterial", TestGltfPbrMaterial},
        {"GltfImportShadingModel", TestGltfImportShadingModel},
        {"GltfMaterialGlossEmissive", TestGltfMaterialGlossEmissive},
        {"GltfExportDefaultPhong", TestGltfExportDefaultPhong},
        {"GltfExportPbrValues", TestGltfExportPbrValues},
        {"GltfMaterialExtensions", TestGltfMaterialExtensions},
        {"GltfUnlitMaterial", TestGltfUnlitMaterial},
    };
}
