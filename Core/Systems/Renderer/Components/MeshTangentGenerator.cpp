#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <mikktspace.h>

namespace CoreEngine
{
    // What the MikkTSpace callbacks read and write: a "face" is a triangle, a corner is an entry of Indices.
    struct TangentContext
    {
        const MeshData& Mesh;
        std::vector<glm::vec4> CornerTangents; // One per index

        static TangentContext& From(const SMikkTSpaceContext* context) { return *static_cast<TangentContext*>(context->m_pUserData); }
        unsigned int GetVertex(int face, int corner) const { return Mesh.Indices[static_cast<size_t>(face) * 3 + static_cast<size_t>(corner)]; }
    };

    static bool ComputeCornerTangents(TangentContext& tangents)
    {
        SMikkTSpaceInterface callbacks = {};
        callbacks.m_getNumFaces = [](const SMikkTSpaceContext* context) {
            return static_cast<int>(TangentContext::From(context).Mesh.Indices.size() / 3);
        };
        callbacks.m_getNumVerticesOfFace = [](const SMikkTSpaceContext*, const int) {
            return 3;
        };
        callbacks.m_getPosition = [](const SMikkTSpaceContext* context, float result[], const int face, const int corner) {
            const TangentContext& tangents = TangentContext::From(context);
            const glm::vec3& position = tangents.Mesh.Positions[tangents.GetVertex(face, corner)];
            std::copy(&position.x, &position.x + 3, result);
        };
        callbacks.m_getNormal = [](const SMikkTSpaceContext* context, float result[], const int face, const int corner) {
            const TangentContext& tangents = TangentContext::From(context);
            const glm::vec3& normal = tangents.Mesh.Normals[tangents.GetVertex(face, corner)];
            std::copy(&normal.x, &normal.x + 3, result);
        };
        callbacks.m_getTexCoord = [](const SMikkTSpaceContext* context, float result[], const int face, const int corner) {
            const TangentContext& tangents = TangentContext::From(context);
            const glm::vec2& textureCoordinate = tangents.Mesh.TextureCoordinates[tangents.GetVertex(face, corner)];
            std::copy(&textureCoordinate.x, &textureCoordinate.x + 2, result);
        };
        callbacks.m_setTSpaceBasic = [](const SMikkTSpaceContext* context, const float tangent[], const float sign, const int face, const int corner) {
            TangentContext::From(context).CornerTangents[static_cast<size_t>(face) * 3 + static_cast<size_t>(corner)] = glm::vec4(tangent[0], tangent[1], tangent[2], sign);
        };

        SMikkTSpaceContext context = {};
        context.m_pInterface = &callbacks;
        context.m_pUserData = &tangents;
        return genTangSpaceDefault(&context) != 0;
    }

    // Adds a copy of the vertex to every attribute the mesh has, except Tangents; returns its index.
    static unsigned int DuplicateVertex(MeshData& mesh, unsigned int vertex)
    {
        const auto duplicate = [vertex](auto& values) {
            if (!values.empty())
            {
                const auto value = values[vertex]; // Not a reference: push_back may move the array
                values.push_back(value);
            }
        };
        duplicate(mesh.Positions);
        duplicate(mesh.TextureCoordinates);
        duplicate(mesh.Colors);
        duplicate(mesh.Normals);
        duplicate(mesh.JointIndices);
        duplicate(mesh.JointWeights);
        return static_cast<unsigned int>(mesh.Positions.size() - 1);
    }

    bool MeshTangentGenerator::Generate(MeshData& mesh)
    {
        if (!mesh.IsValid() || mesh.Normals.empty() || mesh.TextureCoordinates.empty() || mesh.GetIndexCount() % 3 != 0)
        {
            return false;
        }

        mesh.FillDefaultIndices();
        TangentContext tangents = {mesh, std::vector<glm::vec4>(mesh.Indices.size(), glm::vec4(0.f))};
        if (!ComputeCornerTangents(tangents))
        {
            return false;
        }

        // MikkTSpace gives a tangent per corner. The corners of a vertex mostly agree; those that don't use a copy of the
        // vertex, found by following nextCopy from the original one.
        static constexpr unsigned int NO_COPY = std::numeric_limits<unsigned int>::max();
        std::vector<unsigned int> nextCopy(mesh.GetVertexCount(), NO_COPY);
        mesh.Tangents.assign(mesh.GetVertexCount(), glm::vec4(0.f)); // w = 0: not given to a corner yet
        for (size_t corner = 0; corner < mesh.Indices.size(); ++corner)
        {
            const glm::vec4& tangent = tangents.CornerTangents[corner];
            unsigned int vertex = mesh.Indices[corner];
            while (mesh.Tangents[vertex].w != 0.f && mesh.Tangents[vertex] != tangent)
            {
                if (nextCopy[vertex] == NO_COPY)
                {
                    const unsigned int copy = DuplicateVertex(mesh, vertex);
                    mesh.Tangents.push_back(glm::vec4(0.f));
                    nextCopy.push_back(NO_COPY);
                    nextCopy[vertex] = copy;
                }
                vertex = nextCopy[vertex];
            }
            mesh.Tangents[vertex] = tangent;
            mesh.Indices[corner] = vertex;
        }
        return true;
    }
}
