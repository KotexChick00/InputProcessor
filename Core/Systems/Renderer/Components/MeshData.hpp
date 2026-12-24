#pragma once
#include <pch.h>
#include <numeric>
#include <glm/glm.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>

namespace CoreEngine
{
    // Colors are uploaded as 4 tightly packed floats.
    CORE_STATIC_ASSERT(sizeof(ColorRGBA) == 4 * sizeof(float), "ColorRGBA must be 4 packed floats to be uploaded as a vertex attribute!");

    // Per-vertex attributes of a mesh, one entry per vertex in every non-empty array.
    // Positions is required; the other attribute arrays are optional (empty) or as long as Positions.
    // Attribute locations used when uploading, shared with RenderModel and the shaders.
    inline constexpr unsigned int MESH_POSITION_LOCATION = 0;
    inline constexpr unsigned int MESH_NORMAL_LOCATION = 1;
    inline constexpr unsigned int MESH_TEXTURE_COORDINATE_LOCATION = 2;
    inline constexpr unsigned int MESH_COLOR_LOCATION = 3;
    inline constexpr unsigned int MESH_TANGENT_LOCATION = 4;
    inline constexpr unsigned int MESH_JOINT_INDICES_LOCATION = 5;
    inline constexpr unsigned int MESH_JOINT_WEIGHTS_LOCATION = 6;

    // Per-vertex attributes of a mesh, one entry per vertex in every non-empty array.
    // Positions is required; the other attribute arrays are optional (empty) or as long as Positions.
    // Attribute locations used when uploading: 0 Positions, 1 Normals, 2 TextureCoordinates, 3 Colors, 4 Tangents, 5 JointIndices,
    // 6 JointWeights.
    struct CORE_API MeshData
    {
        std::vector<glm::vec3> Positions;
        std::vector<glm::vec2> TextureCoordinates;
        std::vector<ColorRGBA> Colors; // ColorRGBA(r, g, b) has Alpha = 1
        std::vector<glm::vec3> Normals;
        // For normal maps: xyz is the unit direction in which the texture coordinate U grows, w (+1 or -1) the side of the
        // bitangent (the direction in which V grows): cross(normal, xyz) * w. From the model file or MeshTangentGenerator.
        std::vector<glm::vec4> Tangents;
        // For skinned meshes, both or neither: the joints of the Skin a vertex follows (up to 4, whole numbers) and how much
        // it follows each. The weights of a vertex are not negative and add up to 1.
        std::vector<glm::vec4> JointIndices;
        std::vector<glm::vec4> JointWeights;
        std::vector<unsigned int> Indices; // Empty means 0, 1, ..., Positions.size() - 1 (see FillDefaultIndices)

        CORE_FORCE_INLINE size_t GetVertexCount() const { return Positions.size(); }
        // Count of the indices that will be drawn: the default sequence has one index per vertex.
        CORE_FORCE_INLINE size_t GetIndexCount() const { return Indices.empty() ? Positions.size() : Indices.size(); }
        CORE_FORCE_INLINE bool IsEmpty() const { return Positions.empty(); }
        CORE_FORCE_INLINE bool HasJoints() const { return !JointIndices.empty() && !JointWeights.empty(); }

        // Sets Indices to 0, 1, ..., Positions.size() - 1 when it is empty.
        void FillDefaultIndices()
        {
            if (!Indices.empty())
            {
                return;
            }

            Indices.resize(Positions.size());
            std::iota(Indices.begin(), Indices.end(), 0u);
        }

        // True when there is at least one position, every optional attribute array is empty or matches it,
        // and every index refers to an existing vertex.
        bool IsValid() const
        {
            const size_t vertexCount = Positions.size();
            if (vertexCount == 0)
            {
                return false;
            }

            if (!IsOptionalArrayValid(TextureCoordinates.size(), vertexCount) ||
                !IsOptionalArrayValid(Colors.size(), vertexCount) ||
                !IsOptionalArrayValid(Normals.size(), vertexCount) ||
                !IsOptionalArrayValid(Tangents.size(), vertexCount) ||
                !IsOptionalArrayValid(JointIndices.size(), vertexCount) || JointIndices.size() != JointWeights.size())
            {
                return false;
            }

            return std::all_of(Indices.begin(), Indices.end(), [vertexCount](unsigned int index) { return index < vertexCount; });
        }

        void Clear()
        {
            Positions.clear();
            TextureCoordinates.clear();
            Colors.clear();
            Normals.clear();
            Tangents.clear();
            JointIndices.clear();
            JointWeights.clear();
            Indices.clear();
        }

    private:
        static bool IsOptionalArrayValid(size_t size, size_t vertexCount) { return size == 0 || size == vertexCount; }
    };
}
