#pragma once
#include "../../ActiveAssert.hpp"
#include "GltfTestFiles.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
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

namespace GltfSkinTestHelpers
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

    inline std::unique_ptr<ImportedScene> Import(const SkinFile& file, size_t maxEntities = 1000)
    {
        return ImportGltf(file.Build(), nullptr, {}, maxEntities);
    }

    inline bool Near(const glm::vec4& a, const glm::vec4& b)
    {
        return glm::all(glm::lessThan(glm::abs(a - b), glm::vec4(1e-4f)));
    }
}
