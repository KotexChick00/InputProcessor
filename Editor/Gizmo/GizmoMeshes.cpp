#include <Editor/Gizmo/GizmoMeshes.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>

namespace Editor
{
    using CoreEngine::ColorRGBA;
    using CoreEngine::MeshData;

    namespace
    {
        constexpr float ShaftHalfWidth = 0.012f;
        constexpr float ShaftLength = 0.82f;

        unsigned int AddVertex(MeshData& mesh, const glm::vec3& position, const ColorRGBA& color)
        {
            mesh.Positions.push_back(position);
            mesh.Colors.push_back(color);
            return static_cast<unsigned int>(mesh.Positions.size() - 1);
        }

        // Axis-aligned box.
        void AddBox(MeshData& mesh, const glm::vec3& minimum, const glm::vec3& maximum, const ColorRGBA& color)
        {
            const unsigned int first = static_cast<unsigned int>(mesh.Positions.size());
            for (int corner = 0; corner < 8; ++corner)
            {
                AddVertex(mesh, glm::vec3((corner & 1) ? maximum.x : minimum.x, (corner & 2) ? maximum.y : minimum.y, (corner & 4) ? maximum.z : minimum.z), color);
            }
            static const unsigned int Faces[6][4] = {{0, 2, 6, 4}, {1, 5, 7, 3}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 6, 7, 5}};
            for (const auto& face : Faces)
            {
                for (unsigned int index : {face[0], face[1], face[2], face[0], face[2], face[3]})
                {
                    mesh.Indices.push_back(first + index);
                }
            }
        }

        // Cone along +X from base (radius) to tip.
        void AddConeX(MeshData& mesh, float baseX, float tipX, float radius, const ColorRGBA& color)
        {
            constexpr unsigned int Segments = 16;
            const unsigned int tip = AddVertex(mesh, glm::vec3(tipX, 0.0f, 0.0f), color);
            const unsigned int center = AddVertex(mesh, glm::vec3(baseX, 0.0f, 0.0f), color);
            const unsigned int first = static_cast<unsigned int>(mesh.Positions.size());
            for (unsigned int segment = 0; segment < Segments; ++segment)
            {
                const float angle = static_cast<float>(segment) / Segments * glm::two_pi<float>();
                AddVertex(mesh, glm::vec3(baseX, std::cos(angle) * radius, std::sin(angle) * radius), color);
            }
            for (unsigned int segment = 0; segment < Segments; ++segment)
            {
                const unsigned int a = first + segment;
                const unsigned int b = first + (segment + 1) % Segments;
                mesh.Indices.insert(mesh.Indices.end(), {tip, a, b, center, b, a});
            }
        }

        // Ring around the X axis.
        void AddRingX(MeshData& mesh, float radius, float thickness, const ColorRGBA& color, const glm::vec3& offset = glm::vec3(0.0f))
        {
            constexpr unsigned int Segments = 64;
            constexpr unsigned int Sides = 6;
            const unsigned int first = static_cast<unsigned int>(mesh.Positions.size());
            for (unsigned int segment = 0; segment < Segments; ++segment)
            {
                const float angle = static_cast<float>(segment) / Segments * glm::two_pi<float>();
                const glm::vec3 direction(0.0f, std::cos(angle), std::sin(angle));
                for (unsigned int side = 0; side < Sides; ++side)
                {
                    const float sideAngle = static_cast<float>(side) / Sides * glm::two_pi<float>();
                    const glm::vec3 position = direction * (radius + std::cos(sideAngle) * thickness) + glm::vec3(std::sin(sideAngle) * thickness, 0.0f, 0.0f);
                    AddVertex(mesh, position + offset, color);
                }
            }
            for (unsigned int segment = 0; segment < Segments; ++segment)
            {
                const unsigned int next = (segment + 1) % Segments;
                for (unsigned int side = 0; side < Sides; ++side)
                {
                    const unsigned int nextSide = (side + 1) % Sides;
                    const unsigned int a = first + segment * Sides + side;
                    const unsigned int b = first + next * Sides + side;
                    const unsigned int c = first + next * Sides + nextSide;
                    const unsigned int d = first + segment * Sides + nextSide;
                    mesh.Indices.insert(mesh.Indices.end(), {a, b, c, a, c, d});
                }
            }
        }

        void AddShaftX(MeshData& mesh, float from, float to, float halfWidth, const ColorRGBA& color)
        {
            AddBox(mesh, glm::vec3(from, -halfWidth, -halfWidth), glm::vec3(to, halfWidth, halfWidth), color);
        }
    }

    MeshData GizmoMeshes::MakeArrow(const ColorRGBA& color)
    {
        MeshData mesh;
        AddShaftX(mesh, 0.0f, ShaftLength, ShaftHalfWidth, color);
        AddConeX(mesh, ShaftLength, 1.0f, 0.065f, color);
        return mesh;
    }

    MeshData GizmoMeshes::MakeCubeArrow(const ColorRGBA& color)
    {
        MeshData mesh;
        AddShaftX(mesh, 0.0f, 0.9f, ShaftHalfWidth, color);
        AddBox(mesh, glm::vec3(0.9f, -0.055f, -0.055f), glm::vec3(1.01f, 0.055f, 0.055f), color);
        return mesh;
    }

    MeshData GizmoMeshes::MakeRing(const ColorRGBA& color)
    {
        MeshData mesh;
        AddRingX(mesh, 1.0f, 0.014f, color);
        return mesh;
    }

    MeshData GizmoMeshes::MakeCenterCube(const ColorRGBA& color)
    {
        MeshData mesh;
        AddBox(mesh, glm::vec3(-0.07f), glm::vec3(0.07f), color);
        return mesh;
    }

    MeshData GizmoMeshes::MakeLightRays(const ColorRGBA& color)
    {
        // Built along +X like the handles, then turned so +X becomes -Z.
        MeshData rays;
        AddShaftX(rays, 0.0f, 1.6f, 0.012f, color);
        AddConeX(rays, 1.6f, 1.85f, 0.07f, color);
        for (int index = 0; index < 4; ++index)
        {
            const float angle = index * glm::half_pi<float>();
            const glm::vec3 offset(0.0f, std::cos(angle) * 0.3f, std::sin(angle) * 0.3f);
            const size_t first = rays.Positions.size();
            AddShaftX(rays, 0.15f, 1.1f, 0.008f, color);
            AddConeX(rays, 1.1f, 1.25f, 0.04f, color);
            for (size_t vertex = first; vertex < rays.Positions.size(); ++vertex)
            {
                rays.Positions[vertex] += offset;
            }
        }
        AddRingX(rays, 0.3f, 0.01f, color);

        // +X -> -Z, +Y -> +Y, +Z -> +X (a rotation about Y)
        for (glm::vec3& position : rays.Positions)
        {
            position = glm::vec3(position.z, position.y, -position.x);
        }
        return rays;
    }

    void GizmoMeshes::SetColor(MeshData& mesh, const ColorRGBA& color)
    {
        for (ColorRGBA& vertexColor : mesh.Colors)
        {
            vertexColor = color;
        }
    }
}
