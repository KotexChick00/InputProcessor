#pragma once
#include "../TestHelpers.hpp"
#include "PlyTestFiles.hpp"
#include "../TestResources.hpp"
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/PolygonTriangulator.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <iostream>
#include <limits>

namespace PlyImportTestHelpers
{
    inline const std::string OneTriangle =
        "element vertex 3\nproperty float x\nproperty float y\nproperty float z\n"
        "element face 1\nproperty list uchar int vertex_indices\n";

    inline const std::string OneTriangleAscii = "0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n";

    // Hình vuông trong mặt phẳng XY: bốn đỉnh, normal +Z khi withNormals.
    inline std::string SquareElements(
        const std::string& vertexProperties,
        const std::string& faceProperties = "",
        bool withNormals = true,
        int faces = 2
    )
    {
        return std::string("element vertex 4\nproperty float x\nproperty float y\nproperty float z\n") +
            (withNormals ? "property float nx\nproperty float ny\nproperty float nz\n" : "") + vertexProperties +
            "element face " + std::to_string(faces) + "\nproperty list uchar int vertex_indices\n" + faceProperties;
    }

    // Bốn dòng đỉnh của hình vuông, extra[i] nối vào dòng i.
    inline std::string SquareVertices(const std::array<std::string, 4>& extra = {}, bool withNormals = true)
    {
        const char* const corners[] = {"0 0 0", "1 0 0", "1 1 0", "0 1 0"};
        std::string rows;
        for (size_t i = 0; i < 4; ++i)
        {
            rows += std::string(corners[i]) + (withNormals ? " 0 0 1 " : " ") + extra[i] + "\n";
        }
        return rows;
    }

    inline const std::string SquareFaces = "3 0 1 2\n3 0 2 3\n";

    inline const Model::ImportedMesh& OnlyMesh(const std::unique_ptr<Model::ImportedScene>& scene)
    {
        assert(scene && scene->Nodes.size() == 1 && scene->Nodes[0].Meshes.size() == 1);
        return scene->Nodes[0].Meshes[0];
    }
}
