#include <Editor/Scene/MeshPrimitives.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>

namespace Editor
{
    using CoreEngine::ColorRGBA;
    using CoreEngine::MeshData;

    namespace
    {
        const ColorRGBA VertexColor = ColorRGBA(0.8f, 0.8f, 0.8f);

        void AddVertex(MeshData& mesh, const glm::vec3& position, const glm::vec3& normal, const glm::vec2& uv)
        {
            mesh.Positions.push_back(position);
            mesh.Normals.push_back(normal);
            mesh.TextureCoordinates.push_back(uv);
            mesh.Colors.push_back(VertexColor);
        }

        void AddQuad(MeshData& mesh, unsigned int a, unsigned int b, unsigned int c, unsigned int d)
        {
            for (unsigned int index : {a, b, c, a, c, d})
            {
                mesh.Indices.push_back(index);
            }
        }
    }

    const char* GetPrimitiveShapeName(PrimitiveShape shape)
    {
        switch (shape)
        {
        case PrimitiveShape::Cube:     return "Cube";
        case PrimitiveShape::Plane:    return "Plane";
        case PrimitiveShape::Sphere:   return "Sphere";
        case PrimitiveShape::Cylinder: return "Cylinder";
        default:                       return "Unknown";
        }
    }

    MeshData MeshPrimitives::Make(PrimitiveShape shape)
    {
        switch (shape)
        {
        case PrimitiveShape::Plane:    return MakePlane();
        case PrimitiveShape::Sphere:   return MakeSphere();
        case PrimitiveShape::Cylinder: return MakeCylinder();
        default:                       return MakeCube();
        }
    }

    MeshData MeshPrimitives::MakeCube()
    {
        // Outward normal and one in-plane axis per face; the other axis is cross(normal, axis).
        static const glm::vec3 Normals[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        static const glm::vec3 Axes[6] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}};
        static const glm::vec2 Uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};

        MeshData mesh;
        for (int face = 0; face < 6; ++face)
        {
            const glm::vec3 normal = Normals[face];
            const glm::vec3 u = Axes[face] * 0.5f;
            const glm::vec3 v = glm::cross(normal, Axes[face]) * 0.5f;
            const glm::vec3 center = normal * 0.5f;
            const glm::vec3 corners[4] = {center - u - v, center + u - v, center + u + v, center - u + v};
            const unsigned int first = static_cast<unsigned int>(mesh.Positions.size());
            for (int corner = 0; corner < 4; ++corner)
            {
                AddVertex(mesh, corners[corner], normal, Uvs[corner]);
            }
            AddQuad(mesh, first, first + 1, first + 2, first + 3);
        }
        CoreEngine::MeshTangentGenerator::Generate(mesh);
        return mesh;
    }

    MeshData MeshPrimitives::MakePlane(float size)
    {
        MeshData mesh;
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const float half = size * 0.5f;
        AddVertex(mesh, {-half, 0.0f, half}, up, {0, 0});
        AddVertex(mesh, {half, 0.0f, half}, up, {1, 0});
        AddVertex(mesh, {half, 0.0f, -half}, up, {1, 1});
        AddVertex(mesh, {-half, 0.0f, -half}, up, {0, 1});
        AddQuad(mesh, 0, 1, 2, 3);
        CoreEngine::MeshTangentGenerator::Generate(mesh);
        return mesh;
    }

    // The angle of a segment around the Y axis, radians. The last vertex of a ring is at the angle of the first one, not
    // at 2 pi, whose sine isn't 0: the two must share one position, or the solid is open along the seam.
    static float GetSegmentAngle(unsigned int segment, unsigned int segments)
    {
        return static_cast<float>(segment % segments) / segments * 2.0f * glm::pi<float>();
    }

    MeshData MeshPrimitives::MakeSphere(unsigned int segments, unsigned int rings)
    {
        MeshData mesh;
        const float pi = glm::pi<float>();
        for (unsigned int ring = 0; ring <= rings; ++ring)
        {
            const float v = static_cast<float>(ring) / rings;
            const float polar = v * pi; // 0 at the top
            // Exactly 0 at both poles (sin(pi) isn't): their vertices must share one position, otherwise the triangles
            // collapsed there have a tiny, random area that turns the tangents around.
            const float radius = ring == 0 || ring == rings ? 0.0f : std::sin(polar);
            for (unsigned int segment = 0; segment <= segments; ++segment)
            {
                const float u = static_cast<float>(segment) / segments;
                const float azimuth = GetSegmentAngle(segment, segments);
                const glm::vec3 normal(radius * std::sin(azimuth), std::cos(polar), radius * std::cos(azimuth));
                AddVertex(mesh, normal * 0.5f, normal, {u, 1.0f - v});
            }
        }

        const unsigned int stride = segments + 1;
        for (unsigned int ring = 0; ring < rings; ++ring)
        {
            for (unsigned int segment = 0; segment < segments; ++segment)
            {
                const unsigned int top = ring * stride + segment;
                const unsigned int bottom = top + stride;
                AddQuad(mesh, top, bottom, bottom + 1, top + 1);
            }
        }
        CoreEngine::MeshTangentGenerator::Generate(mesh);
        return mesh;
    }

    MeshData MeshPrimitives::MakeCylinder(unsigned int segments)
    {
        MeshData mesh;

        // Side
        for (unsigned int segment = 0; segment <= segments; ++segment)
        {
            const float u = static_cast<float>(segment) / segments;
            const float angle = GetSegmentAngle(segment, segments);
            const glm::vec3 normal(std::sin(angle), 0.0f, std::cos(angle));
            AddVertex(mesh, normal * 0.5f + glm::vec3(0.0f, 0.5f, 0.0f), normal, {u, 1.0f});
            AddVertex(mesh, normal * 0.5f - glm::vec3(0.0f, 0.5f, 0.0f), normal, {u, 0.0f});
        }
        for (unsigned int segment = 0; segment < segments; ++segment)
        {
            const unsigned int top = segment * 2;
            AddQuad(mesh, top, top + 1, top + 3, top + 2);
        }

        // Caps: a center vertex and a ring for each
        for (float side : {1.0f, -1.0f})
        {
            const glm::vec3 normal(0.0f, side, 0.0f);
            const unsigned int center = static_cast<unsigned int>(mesh.Positions.size());
            AddVertex(mesh, normal * 0.5f, normal, {0.5f, 0.5f});
            for (unsigned int segment = 0; segment <= segments; ++segment)
            {
                const float angle = GetSegmentAngle(segment, segments);
                const glm::vec3 offset(std::sin(angle) * 0.5f, 0.0f, std::cos(angle) * 0.5f);
                AddVertex(mesh, offset + normal * 0.5f, normal, {0.5f + offset.x, 0.5f + offset.z});
            }
            for (unsigned int segment = 0; segment < segments; ++segment)
            {
                const unsigned int a = center + 1 + segment;
                const unsigned int b = a + 1;
                // Counter-clockwise seen from the outside of each cap
                if (side > 0.0f)
                {
                    mesh.Indices.insert(mesh.Indices.end(), {center, a, b});
                }
                else
                {
                    mesh.Indices.insert(mesh.Indices.end(), {center, b, a});
                }
            }
        }
        CoreEngine::MeshTangentGenerator::Generate(mesh);
        return mesh;
    }
}
