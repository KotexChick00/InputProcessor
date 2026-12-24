#include "../ActiveAssert.hpp"
#include "EngineLogicTests.hpp"
#include "GltfTestFiles.hpp"
#include "TestHelpers.hpp"
#include <ECS/ECS.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

using namespace CoreEngine;
using namespace Model;

namespace
{
    // A triangle on two joints, as the parts of a glTF file. joint0 is at the origin, joint1 one meter above it.
    struct SkinFile
    {
        GltfComponentType JointType = GltfComponentType::UnsignedByte;
        GltfComponentType WeightType = GltfComponentType::Float;
        std::vector<uint16_t> Joints{0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0};
        std::vector<float> Weights{1, 0, 0, 0, 0.2f, 0.8f, 0, 0, 1, 0, 0, 0};
        bool HasJoints = true;
        bool HasWeights = true;
        bool HasMatrices = true;
        std::vector<float> Matrices{
            1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1};
        const char* MatrixType = "MAT4";
        std::string SkinJoints = "[1,2]";
        std::string MeshNodeExtra = R"(,"skin":0)";
        std::string MoreNodes; // ,{...} appended to "nodes"
        std::string SceneNodes = "[0]";
        std::string Attributes; // ,"NAME":n appended to the primitive; ATTR stands for the weights accessor

        std::string Build() const
        {
            GlbBuilder file;
            const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 2, 0}, "VEC3");
            std::string attributes = std::format(R"("POSITION":{})", positions);
            if (HasJoints)
            {
                int joints = 0;
                if (JointType == GltfComponentType::UnsignedByte)
                {
                    std::vector<uint8_t> bytes;
                    for (const uint16_t joint : Joints) bytes.push_back(static_cast<uint8_t>(joint));
                    joints = file.Add(bytes, JointType, "VEC4");
                }
                else if (JointType == GltfComponentType::UnsignedShort)
                {
                    joints = file.Add(Joints, JointType, "VEC4");
                }
                else
                {
                    joints = file.AddFloats(std::vector<float>(Joints.begin(), Joints.end()), "VEC4");
                }
                attributes += std::format(R"(,"JOINTS_0":{})", joints);
            }
            if (HasWeights)
            {
                int weights = 0;
                if (WeightType == GltfComponentType::UnsignedByte)
                {
                    std::vector<uint8_t> bytes;
                    for (const float weight : Weights) bytes.push_back(static_cast<uint8_t>(std::lround(weight * 255)));
                    weights = file.Add(bytes, WeightType, "VEC4", true);
                }
                else if (WeightType == GltfComponentType::UnsignedShort)
                {
                    std::vector<uint16_t> words;
                    for (const float weight : Weights)
                        words.push_back(static_cast<uint16_t>(std::lround(weight * 65535)));
                    weights = file.Add(words, WeightType, "VEC4", true);
                }
                else
                {
                    weights = file.AddFloats(Weights, "VEC4");
                }
                attributes += std::format(R"(,"WEIGHTS_0":{})", weights);
                std::string more = Attributes;
                for (size_t at = more.find("ATTR"); at != std::string::npos; at = more.find("ATTR"))
                    more.replace(at, 4, std::to_string(weights));
                attributes += more;
            }
            std::string skin = std::format(R"("joints":{})", SkinJoints);
            if (HasMatrices)
            {
                skin += std::format(
                    R"(,"inverseBindMatrices":{})", file.Add(Matrices, GltfComponentType::Float, MatrixType)
                );
            }

            return file.Write(
                std::format(
                    R"("scene":0,"scenes":[{{"nodes":{}}}],"nodes":[{{"name":"root","children":[1,3]}},{{"name":"joint0","children":[2]}},)"
                    R"({{"name":"joint1","translation":[0,1,0]}},{{"name":"mesh","mesh":0{}}}{}],)"
                    R"("meshes":[{{"primitives":[{{"attributes":{{{}}}}}]}}],"skins":[{{{}}}])",
                    SceneNodes,
                    MeshNodeExtra,
                    MoreNodes,
                    attributes,
                    skin
                )
            );
        }
    };

    std::unique_ptr<ImportedScene> Import(const SkinFile& file, size_t maxEntities = 1000)
    {
        return ImportGltf(file.Build(), nullptr, {}, maxEntities);
    }

    // The mesh of the node called "mesh".
    const ImportedMesh& MeshOf(const ImportedScene& scene)
    {
        const auto node = std::find_if(scene.Nodes.begin(), scene.Nodes.end(), [](const ImportedNode& each) {
            return each.Name == "mesh";
        });
        assert(node != scene.Nodes.end() && node->Meshes.size() == 1);
        return node->Meshes[0];
    }

    bool Near(const glm::vec4& a, const glm::vec4& b)
    {
        return glm::all(glm::lessThan(glm::abs(a - b), glm::vec4(1e-4f)));
    }

    void TestGltfImportSkin()
    {
        std::cout << "[RUN] Importing a glTF skin...\n";
        for (const auto jointType : {GltfComponentType::UnsignedByte, GltfComponentType::UnsignedShort})
        {
            for (const auto weightType :
                 {GltfComponentType::Float, GltfComponentType::UnsignedByte, GltfComponentType::UnsignedShort})
            {
                SkinFile file;
                file.JointType = jointType;
                file.WeightType = weightType;
                const auto scene = Import(file);
                assert(scene && scene->Warnings.empty());
                assert(scene->Skins.size() == 1 && scene->Skins[0].Joints == std::vector<int>({1, 2}));
                assert(scene->Skins[0].InverseBindMatrices.size() == 2);
                assert(scene->Skins[0].InverseBindMatrices[1][3] == glm::vec4(0, -1, 0, 1));
                const ImportedMesh& mesh = MeshOf(*scene);
                assert(mesh.Skin == 0 && mesh.Data.HasJoints() && mesh.Data.IsValid());
                // Flat normals give every corner its own vertex, in the order of the file
                assert(
                    Near(mesh.Data.JointIndices[1], {0, 1, 0, 0}) && Near(mesh.Data.JointWeights[1], {0.2f, 0.8f, 0, 0})
                );
                assert(Near(mesh.Data.JointIndices[2], {1, 0, 0, 0}) && Near(mesh.Data.JointWeights[2], {1, 0, 0, 0}));
            }
        }

        SkinFile withoutMatrices;
        withoutMatrices.HasMatrices = false;
        const auto identity = Import(withoutMatrices);
        assert(identity && identity->Skins[0].InverseBindMatrices == std::vector<glm::mat4>(2, glm::mat4(1.0f)));

        SkinFile twice; // Two meshes share the skin
        twice.SceneNodes = "[0,4]";
        twice.MoreNodes = R"(,{"name":"other","mesh":0,"skin":0})";
        const auto shared = Import(twice);
        assert(shared && shared->Skins.size() == 1 && shared->CountMeshes() == 2);
        for (const ImportedNode& node : shared->Nodes)
        {
            for (const ImportedMesh& mesh : node.Meshes) assert(mesh.Skin == 0);
        }

        ECS::Shutdown();
        {
            const Unique<Node> root = Node::Create("Scene");
            const Node* model = ModelNodeBuilder::Build(*Import(SkinFile()), *root, "model");
            Node* joint0 = model->FindChild("joint0", true);
            Node* joint1 = model->FindChild("joint1", true);
            const Node* mesh = model->FindChild("mesh", true);
            const SkinnedMeshComponent* skinned = mesh->GetComponent<SkinnedMeshComponent>();
            assert(skinned && skinned->GetSkin() && skinned->GetSkin()->InverseBindMatrices.size() == 2);
            for (const auto& [node, index] : {std::pair{joint0, 0u}, std::pair{joint1, 1u}})
            {
                const JointComponent* joint = node->GetComponent<JointComponent>();
                assert(joint && joint->GetBindings().size() == 1);
                assert(joint->GetBindings()[0].Skin == skinned->GetSkin() && joint->GetBindings()[0].Index == index);
            }
            // The bind pose: every joint's matrix is the identity
            const SkinPalette palette = SkinPose::Collect().GetPalette(*skinned->GetSkin(), glm::mat4(1.0f));
            assert(palette.JointMatrices == std::vector<glm::mat4>(2, glm::mat4(1.0f)));
        }
        ECS::Shutdown();
        std::cout << "  -> glTF skin PASS!\n";
    }

    void TestGltfImportSkinWeights()
    {
        std::cout << "[RUN] Importing odd skin weights...\n";
        SkinFile doubled;
        doubled.Weights = {2, 0, 0, 0, 2, 2, 0, 0, 0.5f, 0, 0, 0};
        const auto normalized = Import(doubled);
        assert(normalized && normalized->Warnings.empty());
        assert(Near(MeshOf(*normalized).Data.JointWeights[1], {0.5f, 0.5f, 0, 0}));
        assert(Near(MeshOf(*normalized).Data.JointWeights[2], {1, 0, 0, 0}));

        SkinFile empty;
        empty.Joints = {0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0};
        empty.Weights = {1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0};
        const auto unweighted = Import(empty);
        assert(unweighted && HasWarning(*unweighted, "no skin weight"));
        assert(Near(MeshOf(*unweighted).Data.JointIndices[1], {0, 0, 0, 0}));
        assert(Near(MeshOf(*unweighted).Data.JointWeights[1], {1, 0, 0, 0}));

        for (const float bad : {-1.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
        {
            SkinFile file;
            file.Weights[4] = bad; // Of vertex 1, beside a weight of 0.8 on joint 1
            const auto scene = Import(file);
            assert(scene && HasWarning(*scene, "negative or not numbers"));
            assert(Near(MeshOf(*scene).Data.JointWeights[1], {0, 1, 0, 0}));
        }

        SkinFile unused; // An index past the skin with weight 0 is no error
        unused.Joints = {0, 9, 9, 9, 0, 1, 0, 0, 1, 0, 0, 0};
        const auto zeroed = Import(unused);
        assert(zeroed && Near(MeshOf(*zeroed).Data.JointIndices[0], {0, 0, 0, 0}));
        std::cout << "  -> Odd skin weights PASS!\n";
    }

    void TestGltfImportSkinRefused()
    {
        std::cout << "[RUN] Refusing broken skins...\n";
        const auto refused = [](auto change) {
            SkinFile file;
            change(file);
            return Import(file) == nullptr;
        };
        const bool isWholeRefused = refused([](SkinFile&) { });
        assert(!isWholeRefused);
        const std::vector<void (*)(SkinFile&)> breaking{
            [](SkinFile& file) { file.Joints[0] = 5; },
            [](SkinFile& file) { file.HasWeights = false; },
            [](SkinFile& file) { file.HasJoints = false; },
            [](SkinFile& file) { file.JointType = GltfComponentType::Float; },
            [](SkinFile& file) { file.MatrixType = "VEC4"; },
            [](SkinFile& file) { file.Matrices.resize(16); },
            [](SkinFile& file) { file.Matrices[5] = std::numeric_limits<float>::quiet_NaN(); },
            [](SkinFile& file) { file.SkinJoints = "[1,99]"; },
            [](SkinFile& file) { file.SkinJoints = "[1,1]"; },
            [](SkinFile& file) { file.SkinJoints = "[]"; },
            [](SkinFile& file) { file.MeshNodeExtra = R"(,"skin":1)"; },
        };
        for (const auto change : breaking)
        {
            const bool isRefused = refused(change);
            assert(isRefused);
        }
        std::cout << "  -> Broken skins PASS!\n";
    }

    void TestGltfImportSkinWarnings()
    {
        std::cout << "[RUN] Reporting what of a skin isn't read...\n";
        const auto isRigid = [](const ImportedScene& scene) {
            for (const ImportedNode& node : scene.Nodes)
            {
                for (const ImportedMesh& mesh : node.Meshes)
                {
                    if (mesh.Skin != -1 || mesh.Data.HasJoints()) return false;
                }
            }
            return scene.Skins.empty();
        };

        SkinFile second;
        second.Attributes = R"(,"JOINTS_1":1,"WEIGHTS_1":ATTR)";
        const auto extra = Import(second);
        assert(extra && HasWarning(*extra, "JOINTS_1") && extra->Skins.size() == 1);

        SkinFile large; // 257 joints: the two of the file and 255 more
        large.SkinJoints = "[1,2";
        large.HasMatrices = false;
        large.SceneNodes = "[0";
        for (int node = 4; node < 259; ++node)
        {
            large.MoreNodes += ",{}";
            large.SceneNodes += "," + std::to_string(node);
            large.SkinJoints += "," + std::to_string(node);
        }
        large.SkinJoints += "]";
        large.SceneNodes += "]";
        const auto tooMany = Import(large);
        assert(tooMany && HasWarning(*tooMany, "257 joints") && isRigid(*tooMany));

        SkinFile bare; // A skin on a node whose mesh has no joints
        bare.HasJoints = false;
        bare.HasWeights = false;
        const auto noJoints = Import(bare);
        assert(noJoints && HasWarning(*noJoints, "no JOINTS_0") && MeshOf(*noJoints).Skin == -1);

        SkinFile outside; // joint node 4 is in no scene
        outside.MoreNodes = ",{}";
        outside.SkinJoints = "[1,4]";
        const auto missing = Import(outside);
        assert(missing && HasWarning(*missing, "outside the scene") && isRigid(*missing));

        const auto flat = Import(SkinFile(), 1);
        assert(flat && flat->Flattened && HasWarning(*flat, "skin(s) are not read") && isRigid(*flat));

        SkinFile unskinned; // Joint arrays without a skin on the node are nothing to report
        unskinned.MeshNodeExtra = "";
        const auto ignored = Import(unskinned);
        assert(ignored && ignored->Warnings.empty() && isRigid(*ignored));
        std::cout << "  -> Skin warnings PASS!\n";
    }

    void TestGltfImportSkinDamaged()
    {
        std::cout << "[RUN] Importing damaged skinned files...\n";
        const std::string whole = SkinFile().Build();
        for (size_t length = 0; length < whole.size(); length += 7) ImportGltf(whole.substr(0, length));
        for (size_t i = 0; i < whole.size(); ++i)
        {
            for (const char value : {'0', '9', '-', '\0', static_cast<char>(0xFF)})
            {
                std::string damaged = whole;
                damaged[i] = value;
                ImportGltf(damaged); // Refused or read, never anything else than a GltfError
            }
        }
        std::cout << "  -> Damaged skinned files PASS!\n";
    }
}

std::vector<TestCase> GetGltfSkinTests()
{
    return {
        {"GltfImportSkin", TestGltfImportSkin},
        {"GltfImportSkinWeights", TestGltfImportSkinWeights},
        {"GltfImportSkinRefused", TestGltfImportSkinRefused},
        {"GltfImportSkinWarnings", TestGltfImportSkinWarnings},
        {"GltfImportSkinDamaged", TestGltfImportSkinDamaged},
    };
}
