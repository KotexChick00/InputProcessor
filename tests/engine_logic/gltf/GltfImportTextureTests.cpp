#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "GltfTestFiles.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <ECS/ECS.hpp>
#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

using namespace CoreEngine;
using namespace Model;

namespace
{
// Một tam giác với các khoá material, textures, samplers, images cho trước, đặt cạnh texture.png.
struct TexturedTriangleFiles
{
    std::filesystem::path Root = WriteModelFiles("ip_gltf_textures", {});
    GlbBuilder File;
    std::string Mesh;

    TexturedTriangleFiles()
    {
        std::filesystem::copy_file(
            std::filesystem::path(TEST_ASSET_DIR) / "features/textures/texture.png", Root / "texture.png"
        );
        const int positions = File.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
        Mesh = std::format(
            R"("nodes":[{{"name":"model","mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":{}}},"material":0}}]}}],)",
            positions
        );
    }
    ~TexturedTriangleFiles() { std::filesystem::remove_all(Root); }

    auto Load(const std::string& members, ConfiguredResources& resources) const
    {
        return ImportGltf(File.Write(Mesh + members), &resources, Root);
    }
};

void TestGltfImportTextures() {
    std::cout << "[RUN] Importing glTF textures...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    const auto materialOf = [](const Model::ImportedScene& scene, const std::string& name) {
        for (const auto& node : scene.Nodes) if (node.Name == name) return node.Meshes.at(0).Material;
        assert(false && "node not found");
        return Model::ImportedMaterial();
    };
    {
        ConfiguredResources resources;
        const auto scene = Model::GltfSceneImporter(&resources).ImportScene((assets / "features/gltf/texture_wrap.gltf").string().c_str(), 1000);
        assert(scene && resources.Created.size() == 6 && scene->Textures.size() == 6 && scene->Warnings.empty());
        const auto samplerOf = [&](const std::string& name) {
            const CoreEngine::ITexture* texture = materialOf(*scene, name).BaseColorTexture;
            for (const auto& known : scene->Textures)
                if (known.Texture == texture) return known;
            assert(false && "texture not recorded");
            return Model::ImportedTexture();
        };
        assert(samplerOf("file_clamp_s").Sampler.WrapSMethod == WrapMethod::ClampToEdge && !samplerOf("file_clamp_s").EmbeddedBytes);
        assert(samplerOf("embedded_mirror_t").Sampler.WrapTMethod == WrapMethod::MirroedRepeat);
        assert(samplerOf("embedded_mirror_t").EmbeddedBytes && (*samplerOf("embedded_mirror_t").EmbeddedBytes)[1] == 'P');
    }
    std::cout << "  -> glTF textures PASS!\n";
}

void TestGltfImportTextureSamplers()
{
    TexturedTriangleFiles files;
    const auto load = [&files](const std::string& members, ConfiguredResources& resources) {
        return files.Load(members, resources);
    };
    const std::string baseColor = R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],"textures":[{"source":0,"sampler":0}],)";

    {
        ConfiguredResources resources;
        const auto scene = load(baseColor + R"("samplers":[{"minFilter":9728,"magFilter":9728}],"images":[{"uri":"texture.png"}])", resources);
        assert(scene && scene->Textures.size() == 1 && resources.externalCount == 1 && resources.embeddedCount == 0);
        const auto& applied = resources.Created[0]->Applied;
        assert(applied.MinFilter == MinFilterMethod::Nearest && applied.MagFilter == MagFilterMethod::Nearest && applied.WrapSMethod == WrapMethod::Repeat);
        assert(scene->Textures[0].Sampler.MinFilter == MinFilterMethod::Nearest && !scene->Textures[0].EmbeddedBytes);
    }
    {
        // Sampler nêu đúng các giá trị mặc định: dùng chung texture với Editor, vốn không nêu sampler.
        ConfiguredResources resources;
        const auto scene = load(baseColor + R"("samplers":[{"minFilter":9987,"magFilter":9729,"wrapS":10497}],"images":[{"uri":"texture.png"}])", resources);
        assert(scene && resources.externalCount == 1 && resources.embeddedCount == 0);
    }
    std::cout << "  -> glTF texture samplers PASS!\n";
}

void TestGltfImportTextureUnreadableImages()
{
    TexturedTriangleFiles files;
    const auto load = [&files](const std::string& members, ConfiguredResources& resources) {
        return files.Load(members, resources);
    };
    const std::string baseColor =
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],"textures":[{"source":0,"sampler":0}],)";

    for (const char* image : { R"({"uri":"missing%20one.png"})", R"({"uri":"data:image/png;base64,***"})", R"({"uri":"data:image/png;base64,"})", R"({})" }) {
        ConfiguredResources resources;
        const auto scene = load(baseColor + R"("samplers":[{}],"images":[)" + image + "]", resources);
        assert(
            scene && scene->CountMeshes() == 1 && !scene->Nodes[0].Meshes[0].Material.BaseColorTexture &&
            scene->Textures.empty() && scene->Warnings.size() == 1
        );
        if (std::string(image).find("missing") != std::string::npos) assert(HasWarning(*scene, "missing one.png"));
    }
    std::cout << "  -> glTF unreadable images PASS!\n";
}

void TestGltfImportTextureNetworkPaths()
{
    TexturedTriangleFiles files;
    const auto load = [&files](const std::string& members, ConfiguredResources& resources) {
        return files.Load(members, resources);
    };
    const auto& root = files.Root;
    const std::string baseColor =
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],"textures":[{"source":0,"sampler":0}],)";

    // Đường dẫn mạng không được mở; ảnh cùng tên cạnh model được dùng thay.
    for (const char* uri : { "//host/share/texture.png", "\\\\\\\\host\\\\share\\\\texture.png", "http://host/texture.png", "file:///C:/art/texture.png", "../elsewhere/texture.png" }) {
        ConfiguredResources resources;
        const auto scene = load(baseColor + R"("samplers":[{}],"images":[{"uri":")" + uri + "\"}]", resources);
        assert(
            scene && scene->Nodes[0].Meshes[0].Material.BaseColorTexture &&
            std::filesystem::path(scene->Textures.at(0).Source).parent_path() == root
        );
    }
    std::cout << "  -> glTF network image paths PASS!\n";
}

void TestGltfImportTextureMaterialBlocks()
{
    TexturedTriangleFiles files;
    const auto load = [&files](const std::string& members, ConfiguredResources& resources) {
        return files.Load(members, resources);
    };

    {
        ConfiguredResources resources;
        const std::string textures = R"("textures":[{"source":0}],"images":[{"uri":"texture.png"}])";
        const auto gloss = load(R"("materials":[{"extensions":{"KHR_materials_pbrSpecularGlossiness":{"diffuseFactor":[1,0.5,0,0.25],"diffuseTexture":{"index":0},"specularGlossinessTexture":{"index":0}}}}],)" + textures, resources);
        const Model::ImportedMaterial& material = gloss->Nodes[0].Meshes[0].Material;
        assert(material.BaseColor == glm::vec4(1, 0.5f, 0, 0.25f) && material.BaseColorTexture);
        assert(std::get<Model::ImportedPhong>(material.Shading).SpecularTexture);
        const auto phong = load(R"("materials":[{"normalTexture":{"index":0,"scale":0.5},"extras":{"InputProcessor":{"ambient":[0.1,0.2,0.3],"specular":[0.5,0.5,0.5],"shininess":64,"specularTexture":{"index":0}}}}],)" + textures, resources);
        const Model::ImportedMaterial& own = phong->Nodes[0].Meshes[0].Material;
        const auto& ownPhong = std::get<Model::ImportedPhong>(own.Shading);
        assert(
            Vec3Equal(ownPhong.Ambient, {0.1f, 0.2f, 0.3f}) && Vec3Equal(ownPhong.Specular, glm::vec3(0.5f)) &&
            ownPhong.Shininess == 64 && ownPhong.SpecularTexture
        );
        assert(
            own.NormalTexture && own.NormalScale == 0.5f && own.Sides == Model::FaceSides::Single &&
            !SourceOf(*phong, own.NormalTexture).empty()
        );
        // Bộ UV khác và KHR_texture_transform chưa vẽ được: phải báo.
        const auto moved = load(R"("materials":[{"normalTexture":{"index":0,"texCoord":1},"pbrMetallicRoughness":{"baseColorTexture":{"index":0,"extensions":{"KHR_texture_transform":{"scale":[2,2]}}}}}],)" + textures, resources);
        assert(moved->Warnings.size() == 2 && HasWarning(*moved, "TEXCOORD_1") && HasWarning(*moved, "KHR_texture_transform"));
    }
    std::cout << "  -> glTF textures of material blocks PASS!\n";
}
}

std::vector<TestCase> GetGltfImportTextureTests()
{
    return {
        {"GltfImportTextures", TestGltfImportTextures},
        {"GltfImportTextureSamplers", TestGltfImportTextureSamplers},
        {"GltfImportTextureUnreadableImages", TestGltfImportTextureUnreadableImages},
        {"GltfImportTextureNetworkPaths", TestGltfImportTextureNetworkPaths},
        {"GltfImportTextureMaterialBlocks", TestGltfImportTextureMaterialBlocks},
    };
}
