#pragma once
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <Model/Exporters/SceneExporterFactory.hpp>
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/ImageFile.hpp>
#include <Model/Formats/MetallicRoughnessPacker.hpp>
#include <Model/Formats/Obj/ObjSceneExporter.hpp>
#include <Model/Formats/Obj/ObjSceneImporter.hpp>
#include <stb_image.h>
#include <stb_image_write.h>
#include <array>
#include <iostream>
#include <limits>
#include <span>

namespace ObjExportTestHelpers
{
    inline std::filesystem::path EmptyFolder(const std::filesystem::path& name)
    {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / name;
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        return folder;
    }

    // Một node mang một mesh là tam giác (0,0,0) (1,0,0) (0,1,0).
    inline Model::ImportedScene ObjTriangle(const std::string& name = "triangle")
    {
        Model::ImportedScene scene;
        Model::ImportedNode& node = scene.Nodes.emplace_back();
        node.Name = name;
        Model::ImportedMesh& mesh = node.Meshes.emplace_back();
        mesh.Name = "shape";
        mesh.Data.Positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
        mesh.Data.Indices = {0, 1, 2};
        return scene;
    }

    // Tam giác có đủ normal, UV và màu đỉnh.
    inline Model::ImportedScene FullObjTriangle(const std::string& name = "triangle")
    {
        Model::ImportedScene scene = ObjTriangle(name);
        Model::ImportedMesh& mesh = scene.Nodes[0].Meshes[0];
        mesh.Data.Normals.assign(3, {0, 0, 1});
        mesh.Data.TextureCoordinates = {{0.25f, 0.75f}, {1, 0}, {0, 1}};
        mesh.Data.Colors = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
        mesh.HasVertexColors = true;
        return scene;
    }

    inline std::unique_ptr<Model::ImportedScene> ReadObj(const std::filesystem::path& file, ExportResources& resources)
    {
        return Model::ObjSceneImporter(&resources).ImportScene(ToUtf8(file).c_str(), 1000);
    }

    // Ghi scene ra folder/model.obj.
    inline std::filesystem::path ExportObj(const Model::ImportedScene& scene, const std::filesystem::path& folder)
    {
        const std::filesystem::path file = folder / "model.obj";
        const bool isWritten = Model::ObjSceneExporter().ExportScene(scene, ToUtf8(file).c_str());
        assert(isWritten);
        return file;
    }

    // Ghi rồi đọc lại. Ảnh của cảnh đọc lại còn nằm trong thư mục tạm cho tới lần gọi sau.
    inline std::unique_ptr<Model::ImportedScene> RoundTrip(const Model::ImportedScene& scene, ExportResources& resources)
    {
        auto read = ReadObj(ExportObj(scene, EmptyFolder("ip_obj_export")), resources);
        assert(read);
        return read;
    }

    inline const Model::ImportedMesh& MeshOf(const Model::ImportedScene& scene, const std::string& node)
    {
        const Model::ImportedNode& found = scene.Nodes[static_cast<size_t>(IndexOf(scene, node))];
        assert(found.Meshes.size() == 1);
        return found.Meshes[0];
    }

    inline bool ColorEquals(const CoreEngine::ColorRGBA& color, const glm::vec3& expected)
    {
        return Vec3Equal({color.Red, color.Green, color.Blue}, expected);
    }

    // PNG RGB 2 x 2, mọi điểm ảnh cùng màu.
    inline std::vector<unsigned char> ColorPng(unsigned char red, unsigned char green, unsigned char blue)
    {
        const std::array<unsigned char, 12> pixels{
            red, green, blue, red, green, blue, red, green, blue, red, green, blue};
        std::vector<unsigned char> png;
        const auto append = [](void* target, void* data, int size) {
            const auto* begin = static_cast<const unsigned char*>(data);
            auto& bytes = *static_cast<std::vector<unsigned char>*>(target);
            bytes.insert(bytes.end(), begin, begin + size);
        };
        const int isWritten = stbi_write_png_to_func(append, &png, 2, 2, 3, pixels.data(), 6);
        assert(isWritten);
        return png;
    }

    // Thêm ảnh nhúng vào cảnh.
    inline void Embed(
        Model::ImportedScene& scene,
        CoreEngine::ITexture& texture,
        const std::string& source,
        const std::vector<unsigned char>& bytes,
        const CoreEngine::TextureConfiguration& sampler = {}
    )
    {
        scene.Textures.push_back(
            {&texture, source, std::make_shared<const std::vector<unsigned char>>(bytes), sampler}
        );
    } // NOLINT(clang-analyzer-cplusplus.NewDeleteLeaks): scene.Textures giữ bytes (shared_ptr)
}
