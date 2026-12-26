#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <ECS/ECS.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>

using namespace CoreEngine;
using namespace Model;

namespace
{
// Quad 2x2 trên mặt XY, normal +Z, UV của đỉnh (x, y) cho bởi textureCoordinate.
template <typename TTextureCoordinate>
MeshData MakeQuad(TTextureCoordinate&& textureCoordinate) {
    MeshData quad;
    for (const glm::vec2 corner : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
        quad.Positions.emplace_back(corner, 0.0f);
        quad.Normals.emplace_back(0.0f, 0.0f, 1.0f);
        quad.TextureCoordinates.push_back(textureCoordinate(corner.x, corner.y));
    }
    quad.Indices = { 0, 1, 2, 0, 2, 3 };
    return quad;
}

// Số góc tam giác có tangent sai: không vuông góc với normal, không dài 1, hoặc tangent/bitangent quay ngược với hướng
// U/V tăng, tính thẳng từ toạ độ và UV của tam giác. Tam giác có UV suy biến không có hướng đúng: bỏ qua.
int CountWrongTangents(const MeshData& data) {
    assert(!data.Tangents.empty() && data.Tangents.size() == data.Positions.size() && data.Indices.size() % 3 == 0);
    int wrong = 0;
    for (size_t i = 0; i < data.Indices.size(); i += 3) {
        const unsigned int corners[3] = { data.Indices[i], data.Indices[i + 1], data.Indices[i + 2] };
        const glm::vec3 edge1 = data.Positions[corners[1]] - data.Positions[corners[0]];
        const glm::vec3 edge2 = data.Positions[corners[2]] - data.Positions[corners[0]];
        const glm::vec2 uv1 = data.TextureCoordinates[corners[1]] - data.TextureCoordinates[corners[0]];
        const glm::vec2 uv2 = data.TextureCoordinates[corners[2]] - data.TextureCoordinates[corners[0]];
        const float area = uv1.x * uv2.y - uv2.x * uv1.y;
        if (std::fabs(area) < 1e-10f) continue;
        const glm::vec3 alongU = (edge1 * uv2.y - edge2 * uv1.y) / area;
        const glm::vec3 alongV = (edge2 * uv1.x - edge1 * uv2.x) / area;
        for (const unsigned int corner : corners) {
            const glm::vec3 normal = data.Normals[corner], tangent = glm::vec3(data.Tangents[corner]);
            const glm::vec3 bitangent = glm::cross(normal, tangent) * data.Tangents[corner].w;
            const bool unit = FloatEqual(glm::length(tangent), 1.0f, 1e-3f) && FloatEqual(glm::dot(tangent, normal), 0.0f, 1e-3f);
            if (!unit || glm::dot(tangent, alongU) <= 0.0f || glm::dot(bitangent, alongV) <= 0.0f) ++wrong;
        }
    }
    return wrong;
}

void TestMeshTangentsFollowTextureCoordinates() {
    std::cout << "[RUN] Generating tangents along the texture coordinates...\n";
    auto hasTangents = [](MeshData quad, const glm::vec4& expected) {
        assert(MeshTangentGenerator::Generate(quad));
        assert(quad.IsValid() && quad.Tangents.size() == 4 && CountWrongTangents(quad) == 0);
        for (const glm::vec4& tangent : quad.Tangents) assert(glm::length(tangent - expected) < 1e-3f);
    };
    hasTangents(MakeQuad([](float x, float y) { return glm::vec2(x, y); }), glm::vec4(1, 0, 0, 1));
    hasTangents(MakeQuad([](float x, float y) { return glm::vec2(y, -x); }), glm::vec4(0, 1, 0, 1));   // UV xoay 90 độ
    hasTangents(MakeQuad([](float x, float y) { return glm::vec2(-x, y); }), glm::vec4(-1, 0, 0, -1)); // UV lật ngang

    // Mesh không có Indices: mỗi 3 đỉnh là một tam giác.
    MeshData triangle = MakeQuad([](float x, float y) { return glm::vec2(x, y); });
    for (auto* values : { &triangle.Positions, &triangle.Normals }) values->resize(3);
    triangle.TextureCoordinates.resize(3);
    triangle.Indices.clear();
    assert(MeshTangentGenerator::Generate(triangle) && triangle.IsValid() && CountWrongTangents(triangle) == 0);
    std::cout << "  -> Tangents along the texture coordinates PASS!\n";
}

// Hai quad chung cạnh giữa, UV đối xứng qua cạnh đó (cách làm hay gặp ở nhân vật): đỉnh trên cạnh cần hai tangent
// ngược nhau nên phải được tách đôi. Tam giác, vị trí và các thuộc tính khác giữ nguyên.
void TestMeshTangentsSplitMirroredSeam() {
    std::cout << "[RUN] Generating tangents on the seam of mirrored texture coordinates...\n";
    MeshData mesh;
    for (const float y : { 0.0f, 1.0f }) {
        for (const float x : { -1.0f, 0.0f, 1.0f }) {
            mesh.Positions.emplace_back(x, y, 0.0f);
            mesh.Normals.emplace_back(0.0f, 0.0f, 1.0f);
            mesh.TextureCoordinates.emplace_back(std::fabs(x), y);
            mesh.Colors.emplace_back(std::fabs(x), y, 0.5f);
        }
    }
    mesh.Indices = { 0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4 };
    const MeshData original = mesh;

    assert(MeshTangentGenerator::Generate(mesh));
    assert(mesh.IsValid() && CountWrongTangents(mesh) == 0);
    assert(mesh.GetVertexCount() == 8 && mesh.Indices.size() == original.Indices.size());
    for (size_t i = 0; i < mesh.Indices.size(); ++i) {
        const unsigned int now = mesh.Indices[i], before = original.Indices[i];
        assert(mesh.Positions[now] == original.Positions[before] && mesh.Normals[now] == original.Normals[before]);
        assert(mesh.TextureCoordinates[now] == original.TextureCoordinates[before]);
        assert(mesh.Colors[now].Red == original.Colors[before].Red && mesh.Colors[now].Green == original.Colors[before].Green);
    }
    std::cout << "  -> Mirrored seam PASS!\n";
}

// Mesh có skin: đỉnh được tách ở đường nối phải theo đúng các khớp của đỉnh gốc, nếu không mảng khớp ngắn hơn số đỉnh và
// cả mesh hỏng.
void TestMeshTangentsSplitKeepsSkinWeights()
{
    std::cout << "[RUN] Splitting the vertices of a skinned mesh...\n";
    MeshData mesh;
    for (const float y : {0.0f, 1.0f})
    {
        for (const float x : {-1.0f, 0.0f, 1.0f})
        {
            const float joint = static_cast<float>(mesh.Positions.size()); // mỗi đỉnh một khớp riêng để phân biệt
            mesh.Positions.emplace_back(x, y, 0.0f);
            mesh.Normals.emplace_back(0.0f, 0.0f, 1.0f);
            mesh.TextureCoordinates.emplace_back(std::fabs(x), y);
            mesh.JointIndices.emplace_back(joint, joint + 1.0f, 0.0f, 0.0f);
            mesh.JointWeights.emplace_back(0.75f, 0.25f, 0.0f, 0.0f);
        }
    }
    mesh.Indices = {0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4};
    const MeshData original = mesh;

    assert(MeshTangentGenerator::Generate(mesh));
    assert(mesh.IsValid() && mesh.GetVertexCount() == 8); // hai đỉnh trên đường nối x = 0 được tách
    assert(mesh.JointIndices.size() == 8 && mesh.JointWeights.size() == 8);
    for (size_t i = 0; i < mesh.Indices.size(); ++i)
    {
        const unsigned int now = mesh.Indices[i], before = original.Indices[i];
        assert(mesh.JointIndices[now] == original.JointIndices[before]);
        assert(mesh.JointWeights[now] == original.JointWeights[before]);
    }
    std::cout << "  -> Skinned seam PASS!\n";
}

void TestMeshTangentsNeedTheirInputs() {
    std::cout << "[RUN] Generating tangents for meshes that can't have them...\n";
    const MeshData quad = MakeQuad([](float x, float y) { return glm::vec2(x, y); });
    MeshData noNormals = quad, noTextureCoordinates = quad, notTriangles = quad, badIndex = quad;
    noNormals.Normals.clear();
    noTextureCoordinates.TextureCoordinates.clear();
    notTriangles.Indices = { 0, 1, 2, 3 };
    badIndex.Indices[0] = 4;
    for (MeshData* mesh : { &noNormals, &noTextureCoordinates, &notTriangles, &badIndex }) {
        const std::vector<unsigned int> indices = mesh->Indices;
        assert(!MeshTangentGenerator::Generate(*mesh));
        assert(mesh->Tangents.empty() && mesh->Indices == indices && mesh->Positions.size() == 4);
    }
    // UV suy biến (mọi đỉnh cùng một điểm của ảnh) không có hướng U/V: tangent vẫn phải hữu hạn và dài 1, không NaN.
    MeshData flat = MakeQuad([](float, float) { return glm::vec2(0.5f); });
    assert(MeshTangentGenerator::Generate(flat) && flat.IsValid() && !flat.Tangents.empty());
    for (const glm::vec4& tangent : flat.Tangents) assert(FloatEqual(glm::length(glm::vec3(tangent)), 1.0f) && std::fabs(tangent.w) == 1.0f);
    std::cout << "  -> Tangent inputs PASS!\n";
}

// normal_map.gltf: mỗi node là một quad mặt +Z, phần lớn dùng chung một normal map.
class NormalMapResources : public TestResources {
public:
    std::vector<std::string> Files;
    CoreEngine::ITexture* CreateTexture(
        const std::string& path,
        CoreEngine::TextureColorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& = {}
    ) override
    {
        Files.push_back(path);
        return &texture;
    }
};

void TestSceneImportNormalMap() {
    std::cout << "[RUN] Importing glTF normal maps and tangents...\n";
    NormalMapResources resources;
    FileSceneImporter importer(&resources);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/normal_map.gltf").string();
    {
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 10);
        auto meshOf = [&](const std::string& nodeName) -> const Model::ImportedMesh& {
            for (const auto& node : scene->Nodes) {
                if (node.Name == nodeName) return node.Meshes.at(0);
            }
            assert(false && "node not found");
            return scene->Nodes.at(0).Meshes.at(0);
        };

        const Model::ImportedMaterial& mapped = meshOf("upright").Material;
        assert(mapped.NormalTexture == &resources.texture && FloatEqual(mapped.NormalScale, 1.0f));
        assert(std::filesystem::path(SourceOf(*scene, mapped.NormalTexture)).filename() == "normal_tilt.png");
        assert(FloatEqual(meshOf("half_scale").Material.NormalScale, 0.5f));
        const Model::ImportedMaterial& plain = meshOf("plain").Material;
        assert(!plain.NormalTexture && FloatEqual(plain.NormalScale, 1.0f));

        auto hasTangents = [](const MeshData& data, const glm::vec4& expected) {
            assert(data.IsValid() && data.Tangents.size() == 4);
            for (const glm::vec4& tangent : data.Tangents) assert(glm::length(tangent - expected) < 1e-3f);
        };
        // File không có tangent: tính từ UV, cả khi vật liệu không có normal map (Editor có thể gán sau).
        hasTangents(meshOf("plain").Data, glm::vec4(1, 0, 0, 1));
        hasTangents(meshOf("upright").Data, glm::vec4(1, 0, 0, 1));
        hasTangents(meshOf("rotated_uv").Data, glm::vec4(0, 1, 0, 1));
        hasTangents(meshOf("mirrored_uv").Data, glm::vec4(-1, 0, 0, -1));
        // File có tangent: giữ nguyên, dù khác với hướng của UV.
        hasTangents(meshOf("file_tangent").Data, glm::vec4(0, 1, 0, -1));

        Unique<Node> root = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*scene, *root, "normal_map");
        auto materialOf = [&](const char* node) {
            return root->FindChild(node, true)
                ->GetComponent<MeshMaterialComponent>()
                ->GetMaterialDataAs<PbrMaterialData>();
        };
        assert(materialOf("upright")->NormalTexture == &resources.texture && FloatEqual(materialOf("upright")->NormalScale, 1.0f));
        assert(FloatEqual(materialOf("half_scale")->NormalScale, 0.5f));
        assert(!materialOf("plain")->NormalTexture);

        // Gộp thành một node thì transform được áp vào đỉnh: node lật (scale x = -1) đổi cả hướng lẫn phía của tangent.
        auto flat = importer.ImportScene(file.c_str(), 1);
        assert(flat && flat->Flattened && flat->CountMeshes() == 10);
        const auto& meshes = flat->Nodes.at(0).Meshes; // cùng thứ tự với các node của file
        hasTangents(meshes[1].Data, glm::vec4(1, 0, 0, 1));
        hasTangents(meshes[4].Data, glm::vec4(-1, 0, 0, -1)); // mirrored_node
        hasTangents(meshes[8].Data, glm::vec4(0, 1, 0, -1));
        hasTangents(meshes[9].Data, glm::vec4(0, 1, 0, 1));   // mirrored_file_tangent
    }
    ECS::Shutdown();
    std::cout << "  -> Normal map import PASS!\n";
}

// Model thật: tangent có sẵn trong file (cubes_with_mirroring_and_pivot.fbx) và tangent phải tính (các file còn lại).
// Con nhện có vài đỉnh mà normal của file quay ngược với mặt tam giác, nên ở đó không có tangent "đúng" để so: chỉ
// kiểm là mọi mesh của nó có tangent.
void TestSceneImportTangentsOfModels() {
    std::cout << "[RUN] Importing the tangents of real models...\n";
    FileSceneImporter importer(nullptr);
    for (const std::string name : { "fbx/cubes_with_mirroring_and_pivot.fbx", "glb/TestCharacter.glb", "fbx/spider.fbx", "obj/spider.obj" }) {
        auto scene = importer.ImportScene((std::filesystem::path(TEST_ASSET_DIR) / "models" / name).string().c_str(), 1000);
        assert(scene && scene->CountMeshes() > 0);
        const bool compare = name.find("spider") == std::string::npos;
        for (const auto& node : scene->Nodes) {
            for (const auto& mesh : node.Meshes) {
                assert(mesh.Data.IsValid() && !mesh.Data.Tangents.empty());
                assert(!compare || CountWrongTangents(mesh.Data) == 0);
            }
        }
    }
    std::cout << "  -> Tangents of real models PASS!\n";
}
}

std::vector<TestCase> GetNormalMapTests()
{
    return {
        {"MeshTangentsFollowTextureCoordinates", TestMeshTangentsFollowTextureCoordinates},
        {"MeshTangentsSplitMirroredSeam", TestMeshTangentsSplitMirroredSeam},
        {"MeshTangentsNeedTheirInputs", TestMeshTangentsNeedTheirInputs},
        {"MeshTangentsSplitKeepsSkinWeights", TestMeshTangentsSplitKeepsSkinWeights},
        {"SceneImportNormalMap", TestSceneImportNormalMap},
        {"SceneImportTangentsOfModels", TestSceneImportTangentsOfModels},
    };
}
