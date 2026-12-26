#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "GltfTestFiles.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include "GltfSkinTestHelpers.hpp"
#include <ECS/ECS.hpp>
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

using namespace CoreEngine;
using namespace Model;
using namespace GltfSkinTestHelpers;

namespace
{
    // Where the pose puts every vertex of every skinned mesh of the tree, in the order of the tree.
    std::vector<glm::vec3> PosedVertices(Node& root)
    {
        const SkinPose pose = SkinPose::Collect();
        std::vector<glm::vec3> vertices;
        root.Traverse([&](Node& node) {
            const MeshComponent* mesh = node.GetComponent<MeshComponent>();
            const std::optional<SkinPalette> palette = mesh ? pose.FindPalette(*mesh) : std::nullopt;
            if (!palette) return;
            const MeshData& data = mesh->GetMeshData();
            for (size_t i = 0; i < data.Positions.size(); ++i)
            {
                glm::mat4 matrix(0.0f);
                for (int k = 0; k < 4; ++k)
                {
                    matrix +=
                        data.JointWeights[i][k] * palette->JointMatrices[static_cast<size_t>(data.JointIndices[i][k])];
                }
                vertices.emplace_back(matrix * glm::vec4(data.Positions[i], 1.0f));
            }
        });
        return vertices;
    }

    ImportedScene ReadTree(const Node& root)
    {
        return NodeTreeReader::Read(root, [](ITexture*) { return ImportedTexture{}; });
    }

    std::vector<const ImportedMesh*> SkinnedMeshes(const ImportedScene& scene)
    {
        std::vector<const ImportedMesh*> meshes;
        for (const ImportedNode& node : scene.Nodes)
        {
            for (const ImportedMesh& mesh : node.Meshes)
            {
                if (mesh.Skin >= 0 || mesh.Data.HasJoints()) meshes.push_back(&mesh);
            }
        }
        return meshes;
    }

    void AssertSameSkins(const ImportedScene& before, const ImportedScene& after)
    {
        assert(before.Skins.size() == after.Skins.size());
        for (size_t i = 0; i < before.Skins.size(); ++i)
        {
            const ImportedSkin &a = before.Skins[i], &b = after.Skins[i];
            assert(a.Joints.size() == b.Joints.size() && a.InverseBindMatrices.size() == b.InverseBindMatrices.size());
            for (size_t j = 0; j < a.Joints.size(); ++j)
            {
                assert(
                    before.Nodes[static_cast<size_t>(a.Joints[j])].Name ==
                    after.Nodes[static_cast<size_t>(b.Joints[j])].Name
                );
                for (int column = 0; column < 4; ++column)
                {
                    assert(Near(a.InverseBindMatrices[j][column], b.InverseBindMatrices[j][column]));
                }
            }
        }
        const auto left = SkinnedMeshes(before), right = SkinnedMeshes(after);
        assert(left.size() == right.size() && !left.empty());
        for (size_t i = 0; i < left.size(); ++i)
        {
            assert(left[i]->Skin == right[i]->Skin);
            assert(left[i]->Data.JointIndices == right[i]->Data.JointIndices);
            assert(left[i]->Data.JointWeights.size() == right[i]->Data.JointWeights.size());
            for (size_t v = 0; v < left[i]->Data.JointWeights.size(); ++v)
            {
                assert(Near(left[i]->Data.JointWeights[v], right[i]->Data.JointWeights[v]));
            }
        }
    }

    // glTF asks the joints of a skin for a common node. A joint dragged out of its model has none in the file unless the
    // export writes one.
    void TestGltfExportSkinSeparateTrees()
    {
        std::cout << "[RUN] Exporting a skin with joints in separate trees...\n";
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_gltf_export_trees";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        ECS::Shutdown();
        {
            const Unique<Node> root = Node::Create("Scene");
            const Node* model = ModelNodeBuilder::Build(*Import(SkinFile()), *root, "model");
            const bool isMoved = model->FindChild("joint1", true)->SetParent(root.get());
            assert(isMoved);
            const std::vector<glm::vec3> expected = PosedVertices(*root);

            const ImportedScene read = ReadTree(*root);
            assert(HasWarning(read, "no common parent") && read.Skins.size() == 1);
            const auto topOf = [&read](int node) {
                while (read.Nodes[static_cast<size_t>(node)].Parent >= 0)
                    node = read.Nodes[static_cast<size_t>(node)].Parent;
                return node;
            };
            for (const int joint : read.Skins[0].Joints)
            {
                assert(topOf(joint) == topOf(read.Skins[0].Joints[0]));
            }
            for (size_t i = 0; i < read.Nodes.size(); ++i)
            {
                assert(read.Nodes[i].Parent < static_cast<int>(i));
            }

            const std::string file = (folder / "trees.glb").string();
            const bool isWritten = GltfSceneExporter().ExportScene(read, file.c_str());
            assert(isWritten);
            ExportResources resources;
            const auto again = FileSceneImporter(&resources).ImportScene(file.c_str(), 1000);
            assert(again && again->Warnings.empty());
            AssertSameSkins(read, *again);

            const Unique<Node> second = Node::Create("Again");
            ModelNodeBuilder::Build(*again, *second, "model");
            const std::vector<glm::vec3> actual = PosedVertices(*second);
            assert(!expected.empty() && actual.size() == expected.size());
            for (size_t i = 0; i < actual.size(); ++i)
            {
                assert(glm::length(actual[i] - expected[i]) < 1e-3f);
            }
        }
        ECS::Shutdown();
        std::filesystem::remove_all(folder);
        std::cout << "  -> glTF skin separate trees PASS!\n";
    }

    void TestGltfExportSkin()
    {
        std::cout << "[RUN] Exporting skins...\n";
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "ip_gltf_export_skin";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        const std::string fox = (std::filesystem::path(TEST_ASSET_DIR) / "features/khronos/Fox/Fox.glb").string();
        ECS::Shutdown();
        {
            ExportResources resources;
            auto two = Import(SkinFile());
            auto many = FileSceneImporter(&resources).ImportScene(fox.c_str(), 1000);
            for (const ImportedScene* source :
                 {static_cast<const ImportedScene*>(two.get()), static_cast<const ImportedScene*>(many.get())})
            {
                assert(source && !source->Skins.empty());
                const Unique<Node> first = Node::Create("Scene");
                ModelNodeBuilder::Build(*source, *first, "model");
                // A pose other than the bind pose
                const std::string turned = source->Nodes[static_cast<size_t>(source->Skins[0].Joints.back())].Name;
                first->FindChild(turned, true)
                    ->GetComponent<TransformComponent>()
                    ->SetRotationEuler({0.0f, 0.0f, 0.5f});
                const ImportedScene read = ReadTree(*first);
                assert(!HasWarning(read, "skin"));
                const std::vector<glm::vec3> expected = PosedVertices(*first);
                assert(!expected.empty());

                for (const char* name : {"skin.gltf", "skin.glb"})
                {
                    const std::string file = (folder / name).string();
                    const bool isWritten = GltfSceneExporter().ExportScene(read, file.c_str());
                    assert(isWritten);
                    const auto again = FileSceneImporter(&resources).ImportScene(file.c_str(), 1000);
                    assert(again && again->Warnings.empty());
                    AssertSameSkins(read, *again);

                    const Unique<Node> second = Node::Create("Again");
                    ModelNodeBuilder::Build(*again, *second, "model");
                    const std::vector<glm::vec3> actual = PosedVertices(*second);
                    assert(actual.size() == expected.size());
                    for (size_t i = 0; i < actual.size(); ++i)
                    {
                        assert(glm::length(actual[i] - expected[i]) < 1e-3f);
                    }
                }
            }
        }
        ECS::Shutdown();
        {
            const Unique<Node> root = Node::Create("Scene");
            const Node* model = ModelNodeBuilder::Build(*Import(SkinFile()), *root, "model");
            Node* joint0 = model->FindChild("joint0", true);
            Node* joint1 = model->FindChild("joint1", true);
            Node* mesh = model->FindChild("mesh", true);
            const std::string file = (folder / "cut.glb").string();
            const auto isRigidFile = [&file](const ImportedScene& scene) {
                const bool isWritten = GltfSceneExporter().ExportScene(scene, file.c_str());
                ExportResources resources;
                const auto again = FileSceneImporter(&resources).ImportScene(file.c_str(), 1000);
                return isWritten && again && again->Skins.empty() && SkinnedMeshes(*again).empty();
            };
            const auto count = [](const ImportedScene& scene, const std::string& text) {
                return std::count_if(scene.Warnings.begin(), scene.Warnings.end(), [&](const std::string& warning) {
                    return warning.find(text) != std::string::npos;
                });
            };

            // Only a part of the model: the joints of the mesh, or the mesh of the joints, stay behind
            const ImportedScene meshOnly = ReadTree(*mesh);
            assert(HasWarning(meshOnly, "the skin of its mesh is not written") && isRigidFile(meshOnly));
            const ImportedScene skeleton = ReadTree(*joint0);
            assert(count(skeleton, "whose mesh is not exported") == 1 && skeleton.Skins.empty());

            joint0->DestroyChild(joint1);
            const ImportedScene cut = ReadTree(*root);
            assert(count(cut, "the skin of its mesh is not written") == 1 && isRigidFile(cut));

            mesh->RemoveComponent<SkinnedMeshComponent>();
            const ImportedScene unbound = ReadTree(*mesh);
            assert(!HasWarning(unbound, "skin") && SkinnedMeshes(unbound).empty() && isRigidFile(unbound));
        }
        ECS::Shutdown();

        // What a file can't hold: two skins in the meshes of one node, a joint index past the skin
        const auto isRefused = [&folder](auto change) {
            auto scene = Import(SkinFile());
            const auto node = std::find_if(scene->Nodes.begin(), scene->Nodes.end(), [](const ImportedNode& each) {
                return each.Name == "mesh";
            });
            change(*node);
            return !GltfSceneExporter().ExportScene(*scene, (folder / "refused.glb").string().c_str());
        };
        const bool isWholeRefused = isRefused([](ImportedNode&) { });
        const bool isTwoSkinsRefused = isRefused([](ImportedNode& node) {
            node.Meshes.push_back(node.Meshes[0]);
            node.Meshes[1].Skin = -1;
        });
        const bool isBadJointRefused =
            isRefused([](ImportedNode& node) { node.Meshes[0].Data.JointIndices[0].x = 2.0f; });
        assert(!isWholeRefused && isTwoSkinsRefused && isBadJointRefused);
        std::filesystem::remove_all(folder);
        std::cout << "  -> glTF skin export PASS!\n";
    }
}

std::vector<TestCase> GetGltfExportSkinTests()
{
    return {
        {"GltfExportSkin", TestGltfExportSkin},
        {"GltfExportSkinSeparateTrees", TestGltfExportSkinSeparateTrees},
    };
}
