#include "../ActiveAssert.hpp"
#include "EngineLogicTests.hpp"
#include "TestHelpers.hpp"
#include "TestResources.hpp"
#include <Model/Gltf/GltfSceneExporter.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSceneImporter.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSkinReader.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <assimp/scene.h>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{
    struct TestBone
    {
        std::string Name;
        std::vector<aiVertexWeight> Weights;
        aiMatrix4x4 Offset;
    };

    // Một mesh chỉ có số đỉnh và các bone: bộ đọc skin không xem gì khác.
    std::unique_ptr<aiMesh> MakeSkinnedMesh(unsigned int vertexCount, const std::vector<TestBone>& bones)
    {
        auto mesh = std::make_unique<aiMesh>(); // giải phóng các bone
        mesh->mName.Set("body");
        mesh->mNumVertices = vertexCount;
        mesh->mNumBones = static_cast<unsigned int>(bones.size());
        mesh->mBones = new aiBone*[bones.size()];
        for (size_t i = 0; i < bones.size(); ++i)
        {
            auto* bone = new aiBone;
            bone->mName.Set(bones[i].Name);
            bone->mOffsetMatrix = bones[i].Offset;
            bone->mNumWeights = static_cast<unsigned int>(bones[i].Weights.size());
            bone->mWeights = new aiVertexWeight[bones[i].Weights.size()];
            std::ranges::copy(bones[i].Weights, bone->mWeights);
            mesh->mBones[i] = bone;
        }
        return mesh;
    }

    // Các node "b0", "b1"... có số thứ tự 0, 1...
    Model::NodeIndices BoneNodes(int count)
    {
        Model::NodeIndices nodes;
        for (int i = 0; i < count; ++i)
        {
            nodes.emplace("b" + std::to_string(i), i);
        }
        return nodes;
    }

    std::string WolfFile()
    {
        return (std::filesystem::path(TEST_ASSET_DIR) / "models/fbx/Wolf_One_fbx7.4_binary.fbx").string();
    }

    std::vector<glm::mat4> WorldMatrices(const Model::ImportedScene& scene)
    {
        std::vector<glm::mat4> worlds;
        for (const Model::ImportedNode& node : scene.Nodes) // node cha luôn đứng trước node con
        {
            const glm::mat4 local = glm::translate(glm::mat4(1.0f), node.Position) * glm::mat4_cast(node.Rotation) *
                glm::scale(glm::mat4(1.0f), node.Scale);
            worlds.push_back(node.Parent < 0 ? local : worlds[static_cast<size_t>(node.Parent)] * local);
        }
        return worlds;
    }

    void TestSceneImportSkinWeights()
    {
        std::cout << "[RUN] Choosing the joint weights of a vertex...\n";
        // Đỉnh 0: năm khớp, khớp nhẹ nhất đứng đầu; đỉnh 1: không có; đỉnh 2: -1 và 0.5
        const auto mesh = MakeSkinnedMesh(
            3,
            {{"b0", {{0, 0.05f}, {2, -1.0f}}, {}},
             {"b1", {{0, 0.1f}, {2, 0.5f}}, {}},
             {"b2", {{0, 0.15f}}, {}},
             {"b3", {{0, 0.3f}}, {}},
             {"b4", {{0, 0.4f}}, {}}}
        );
        const Model::NodeIndices nodes = BoneNodes(5);
        Model::ImportedScene result;
        Model::AssimpSkinReader reader(nodes, result);
        std::vector<glm::vec4> joints, weights;
        assert(reader.Read(*mesh, joints, weights) == 0);
        assert(joints.size() == 3 && weights.size() == 3);
        assert(FloatEqual(weights[0].x + weights[0].y + weights[0].z + weights[0].w, 1.0f));
        assert(FloatEqual(weights[0].x, 0.4f / 0.95f));
        assert(joints[0] == glm::vec4(4, 3, 2, 1));
        assert(joints[1] == glm::vec4(0) && weights[1] == glm::vec4(1, 0, 0, 0));
        assert(FloatEqual(weights[2].x, 1.0f) && joints[2].x == 1.0f);
        assert(HasWarning(result, "more than 4") && HasWarning(result, "no skin weight"));
        assert(HasWarning(result, "negative") && result.Warnings.size() == 3);
        assert((result.Skins[0].Joints == std::vector<int>{0, 1, 2, 3, 4}));

        // Trọng số NaN coi là 0; đỉnh nằm ngoài mesh bị bỏ
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const auto broken = MakeSkinnedMesh(1, {{"b0", {{0, nan}, {7, 1.0f}}, {}}, {"b1", {{0, 0.5f}}, {}}});
        assert(reader.Read(*broken, joints, weights) == 1);
        assert(joints.size() == 1 && joints[0].x == 1.0f && weights[0] == glm::vec4(1, 0, 0, 0));

        // Mesh không có bone: các mảng của lần đọc trước không còn
        assert(reader.Read(*MakeSkinnedMesh(3, {}), joints, weights) == -1 && joints.empty() && weights.empty());
        std::cout << "  -> Skin weights PASS!\n";
    }

    void TestSceneImportSkinRefused()
    {
        std::cout << "[RUN] Skins that can't be used...\n";
        const Model::NodeIndices nodes = BoneNodes(300);
        const auto check = [&](const std::vector<TestBone>& bones, const std::string& warning) {
            Model::ImportedScene result;
            std::vector<glm::vec4> joints, weights;
            const auto mesh = MakeSkinnedMesh(1, bones);
            assert(Model::AssimpSkinReader(nodes, result).Read(*mesh, joints, weights) == -1);
            assert(result.Skins.empty() && joints.empty() && weights.empty());
            assert(result.Warnings.size() == 1 && HasWarning(result, warning) && HasWarning(result, "bind pose"));
        };
        std::vector<TestBone> many;
        many.reserve(257);
        for (int i = 0; i < 257; ++i)
        {
            many.push_back({"b" + std::to_string(i), {{0, 1.0f}}, {}});
        }
        check(many, "limit 256");
        check({{"b0", {{0, 1.0f}}, {}}, {"stranger", {}, {}}}, "is not a node");
        aiMatrix4x4 projective;
        projective.d1 = 1.0f;
        check({{"b0", {{0, 1.0f}}, projective}}, "fourth row");
        aiMatrix4x4 broken;
        broken.b2 = std::numeric_limits<float>::quiet_NaN();
        check({{"b0", {{0, 1.0f}}, broken}}, "not finite");

        // glTF đòi mỗi khớp của skin là một node khác nhau, nên một skin như vậy không xuất ra được
        check({{"b1", {{0, 1.0f}}, {}}, {"b0", {}, {}}, {"b1", {}, {}}}, "two joints on the node 'b1'");

        // Đúng 256 khớp thì được
        many.pop_back();
        Model::ImportedScene result;
        std::vector<glm::vec4> joints, weights;
        assert(Model::AssimpSkinReader(nodes, result).Read(*MakeSkinnedMesh(1, many), joints, weights) == 0);
        std::cout << "  -> Refused skins PASS!\n";
    }

    void TestSceneImportSkinShared()
    {
        std::cout << "[RUN] Meshes that share a skin...\n";
        const Model::NodeIndices nodes = BoneNodes(2);
        Model::ImportedScene result;
        Model::AssimpSkinReader reader(nodes, result);
        std::vector<glm::vec4> joints, weights;
        aiMatrix4x4 moved;
        moved.b4 = -1.0f;
        assert(reader.Read(*MakeSkinnedMesh(1, {{"b0", {{0, 1.0f}}, {}}, {"b1", {}, moved}}), joints, weights) == 0);
        assert(reader.Read(*MakeSkinnedMesh(1, {{"b0", {}, {}}, {"b1", {{0, 1.0f}}, moved}}), joints, weights) == 0);
        assert(result.Skins.size() == 1);
        assert(result.Skins[0].InverseBindMatrices[1][3] == glm::vec4(0, -1, 0, 1)); // glm theo cột
        assert(reader.Read(*MakeSkinnedMesh(1, {{"b0", {{0, 1.0f}}, {}}, {"b1", {}, {}}}), joints, weights) == 1);
        assert(result.Skins.size() == 2);
        std::cout << "  -> Shared skins PASS!\n";
    }

    // File FBX thật, đơn vị centimet: ma trận bind phải được đổi sang mét như node và đỉnh.
    void TestSceneImportSkinWolf()
    {
        std::cout << "[RUN] Reading the skin of an FBX file...\n";
        const auto scene = Model::AssimpSceneImporter(nullptr).ImportScene(WolfFile().c_str(), 100000);
        assert(scene && !scene->Skins.empty());
        assert(!HasWarning(*scene, "skin"));
        // File này có đỉnh theo hơn 4 khớp, và chỉ có cảnh báo đó
        assert(scene->Warnings.size() == 1 && HasWarning(*scene, "more than 4 joint weights"));

        const std::vector<glm::mat4> worlds = WorldMatrices(*scene);
        glm::vec3 low(std::numeric_limits<float>::max()), high(std::numeric_limits<float>::lowest());
        size_t skinnedCount = 0;
        for (const Model::ImportedNode& node : scene->Nodes)
        {
            for (const Model::ImportedMesh& mesh : node.Meshes)
            {
                if (mesh.Skin < 0)
                {
                    assert(!mesh.Data.HasJoints());
                    continue;
                }
                ++skinnedCount;
                const Model::ImportedSkin& skin = scene->Skins[static_cast<size_t>(mesh.Skin)];
                assert(skin.Joints.size() == skin.InverseBindMatrices.size());
                // Kể cả đỉnh do MeshTangentGenerator nhân đôi
                assert(mesh.Data.JointIndices.size() == mesh.Data.GetVertexCount());
                assert(mesh.Data.JointWeights.size() == mesh.Data.GetVertexCount());
                for (size_t v = 0; v < mesh.Data.Positions.size(); ++v)
                {
                    const glm::vec4& weights = mesh.Data.JointWeights[v];
                    assert(FloatEqual(weights.x + weights.y + weights.z + weights.w, 1.0f));
                    glm::vec4 position(0.0f);
                    for (int k = 0; k < 4; ++k)
                    {
                        const auto joint = static_cast<size_t>(mesh.Data.JointIndices[v][k]);
                        assert(joint < skin.Joints.size());
                        position += weights[k] *
                            (worlds[static_cast<size_t>(skin.Joints[joint])] * skin.InverseBindMatrices[joint] *
                             glm::vec4(mesh.Data.Positions[v], 1.0f));
                    }
                    low = glm::min(low, glm::vec3(position));
                    high = glm::max(high, glm::vec3(position));
                }
            }
        }
        assert(skinnedCount > 0);
        const float diagonal = glm::length(high - low);
        assert(diagonal > 0.05f && diagonal < 50.0f);
        const glm::vec3 margin = (high - low) * 0.5f;
        for (const Model::ImportedSkin& skin : scene->Skins)
        {
            for (const int joint : skin.Joints)
            {
                const glm::vec3 position(worlds[static_cast<size_t>(joint)][3]);
                assert(glm::all(glm::greaterThanEqual(position, low - margin)));
                assert(glm::all(glm::lessThanEqual(position, high + margin)));
            }
        }
        std::cout << "  -> FBX skin PASS!\n";
    }

    void TestSceneImportSkinExport()
    {
        std::cout << "[RUN] Exporting an FBX file with a skin to glTF...\n";
        const std::filesystem::path folder = WriteModelFiles("ip_assimp_skin_export", {});
        {
            ExportResources resources;
            const auto scene = Model::AssimpSceneImporter(&resources).ImportScene(WolfFile().c_str(), 100000);
            assert(scene && !scene->Skins.empty() && !scene->Animations.empty());
            const Unique<CoreEngine::Node> root = CoreEngine::Node::Create("Scene");
            assert(Model::ModelNodeBuilder::Build(*scene, *root, "model"));
            const Model::ImportedScene read =
                Model::NodeTreeReader::Read(*root, [&](const CoreEngine::ITexture* wanted) {
                    const auto known = std::ranges::find(scene->Textures, wanted, &Model::ImportedTexture::Texture);
                    return known != scene->Textures.end() ? *known : Model::ImportedTexture();
                });
            assert(read.Skins.size() == scene->Skins.size() && !HasWarning(read, "skin"));
            const std::string file = (folder / "wolf.glb").string();
            const bool isWritten = Model::GltfSceneExporter().ExportScene(read, file.c_str());
            assert(isWritten);
            const auto again = FileSceneImporter(&resources).ImportScene(file.c_str(), 100000);
            assert(again && again->Skins.size() == scene->Skins.size());
            assert(again->Animations.size() == scene->Animations.size());
        }
        CoreEngine::ECS::Shutdown();
        std::filesystem::remove_all(folder);
        std::cout << "  -> FBX skin export PASS!\n";
    }

    void TestSceneImportSkinFlattened()
    {
        std::cout << "[RUN] Skins of a model merged into one node...\n";
        const auto scene = Model::AssimpSceneImporter(nullptr).ImportScene(WolfFile().c_str(), 1);
        assert(scene && scene->Flattened && scene->Skins.empty());
        assert(HasWarning(*scene, "skin(s) are not read"));
        for (const Model::ImportedMesh& mesh : scene->Nodes[0].Meshes)
        {
            assert(mesh.Skin < 0 && !mesh.Data.HasJoints());
        }
        std::cout << "  -> Flattened skins PASS!\n";
    }
} // namespace

std::vector<TestCase> GetAssimpSkinTests()
{
    return {
        {"SceneImportSkinWeights", TestSceneImportSkinWeights},
        {"SceneImportSkinRefused", TestSceneImportSkinRefused},
        {"SceneImportSkinShared", TestSceneImportSkinShared},
        {"SceneImportSkinWolf", TestSceneImportSkinWolf},
        {"SceneImportSkinExport", TestSceneImportSkinExport},
        {"SceneImportSkinFlattened", TestSceneImportSkinFlattened},
    };
}
