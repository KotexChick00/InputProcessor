#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <ECS/ECS.hpp>
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>

using namespace CoreEngine;
using namespace Model;

namespace
{
// UV của mesh theo quy ước Assimp (gốc dưới-trái, V hướng lên), khớp OpenglTexture lật ảnh khi nạp: file glTF
// ghi V hướng xuống nên V trong MeshData phải là 1 - V của file. triangle.gltf có UV == (x, y) của đỉnh.
void TestSceneImportTextureCoordinates() {
    std::cout << "[RUN] Importing texture coordinates in the Assimp convention...\n";
    TestResources resources;
    FileSceneImporter importer(&resources);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/triangle.gltf").string();
    auto scene = importer.ImportScene(file.c_str(), 1000);
    assert(scene && scene->CountMeshes() == 1);

    size_t checked = 0;
    for (const auto& node : scene->Nodes) {
        for (const auto& mesh : node.Meshes) {
            const auto& data = mesh.Data;
            assert(data.TextureCoordinates.size() == data.Positions.size() && data.Positions.size() == 3);
            for (size_t i = 0; i < data.Positions.size(); ++i) {
                assert(FloatEqual(data.TextureCoordinates[i].x, data.Positions[i].x));
                assert(FloatEqual(data.TextureCoordinates[i].y, 1.0f - data.Positions[i].y));
                ++checked;
            }
        }
    }
    assert(checked == 3);
    std::cout << "  -> Texture coordinates PASS!\n";
}

// FBX hay ghi đường dẫn texture gãy (tuyệt đối trên máy tác giả): importer phải tìm lại theo tên file, cạnh model
// hoặc trong thư mục "textures". Dựng bản sao textured.gltf có uri trỏ vào thư mục không tồn tại.
void TestSceneImportTextureFallback() {
    std::cout << "[RUN] Importing a model whose texture path is broken...\n";
    namespace fs = std::filesystem;
    const fs::path assets = TEST_ASSET_DIR;
    const fs::path root = fs::temp_directory_path() / "ip_texture_fallback";
    // Lần 1 texture nằm cạnh model, lần 2 nằm trong thư mục "textures" cạnh model.
    for (const char* sub : { "", "textures" }) {
        fs::remove_all(root);
        fs::create_directories(root / sub);
        fs::copy_file(assets / "features/gltf/triangle.bin", root / "triangle.bin");
        fs::copy_file(assets / "features/textures/texture.png", root / sub / "texture.png");
        std::ifstream in(assets / "features/gltf/textured.gltf");
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const std::string original = "\"../textures/texture.png\"";
        const size_t at = text.find(original);
        assert(at != std::string::npos);
        text.replace(at, original.size(), "\"Nowhere/Deep/texture.png\"");
        std::ofstream(root / "broken.gltf") << text;
        TestResources resources;
        FileSceneImporter importer(&resources);
        const std::string file = (root / "broken.gltf").string();
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && resources.externalCount == 1);
    }
    fs::remove_all(root);
    std::cout << "  -> Texture fallback PASS!\n";
}

// ImportedScene::Textures cho exporter biết texture từ đâu mà có: byte gốc của ảnh nhúng, và cách lấy mẫu (ITexture
// không cho đọc lại).
void TestSceneImportTextureOrigins() {
    std::cout << "[RUN] Recording where the textures of a model came from...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    ConfiguredResources resources;
    Model::AssimpSceneImporter importer(&resources);

    const auto embedded = importer.ImportScene((assets / "features/glb/embedded.glb").string().c_str(), 1000);
    assert(embedded && embedded->Textures.size() == 1);
    const Model::ImportedTexture& image = embedded->Textures[0];
    assert(
        image.Source == "embedded image 0" && image.Texture == embedded->Nodes[0].Meshes[0].Material.BaseColorTexture
    );
    assert(image.EmbeddedBytes && image.EmbeddedBytes->size() > 8);
    assert(std::equal(image.EmbeddedBytes->begin(), image.EmbeddedBytes->begin() + 4, std::vector<unsigned char>{ 0x89, 'P', 'N', 'G' }.begin()));

    const auto wrapped = importer.ImportScene((assets / "features/gltf/texture_wrap.gltf").string().c_str(), 1000);
    assert(wrapped && wrapped->Textures.size() == 6); // không còn texture của file trước
    for (const Model::ImportedNode& node : wrapped->Nodes) {
        if (node.Name != "file_clamp_s") continue;
        const auto found = std::find_if(
            wrapped->Textures.begin(), wrapped->Textures.end(), [&](const Model::ImportedTexture& texture) {
                return texture.Texture == node.Meshes[0].Material.BaseColorTexture;
            }
        );
        assert(found != wrapped->Textures.end() && !found->EmbeddedBytes);
        assert(found->Sampler.WrapSMethod == WrapMethod::ClampToEdge && found->Sampler.WrapTMethod == WrapMethod::Repeat);
        assert(std::filesystem::path(found->Source).filename() == "texture.png");
        std::cout << "  -> Texture origins PASS!\n";
        return;
    }
    assert(false && "file_clamp_s not found");
}

// wrapS/wrapT của sampler glTF được đặt cho texture. Trong texture_wrap.gltf một ảnh dùng nhiều sampler: mỗi cách wrap
// là một texture riêng, cùng ảnh và cùng wrap thì dùng chung. Ảnh là file ngoài ("file_*") hoặc nhúng ("embedded_*").
void TestSceneImportTextureWrap() {
    std::cout << "[RUN] Importing the wrap modes of glTF samplers...\n";
    ConfiguredResources resources;
    FileSceneImporter importer(&resources);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/texture_wrap.gltf").string();
    auto scene = importer.ImportScene(file.c_str(), 1000);
    assert(scene && scene->CountMeshes() == 7);

    auto materialOf = [&](const std::string& nodeName) {
        for (const auto& node : scene->Nodes) {
            if (node.Name == nodeName) return node.Meshes.at(0).Material;
        }
        assert(false && "node not found");
        return Model::ImportedMaterial();
    };
    auto hasWrap = [&](const std::string& nodeName, WrapMethod wrapS, WrapMethod wrapT) {
        const auto* texture = static_cast<const ConfiguredTexture*>(materialOf(nodeName).BaseColorTexture);
        assert(texture);
        return texture->Applied.WrapSMethod == wrapS && texture->Applied.WrapTMethod == wrapT;
    };
    for (const std::string image : { "file", "embedded" }) {
        assert(hasWrap(image + "_repeat", WrapMethod::Repeat, WrapMethod::Repeat)); // không có sampler
        assert(hasWrap(image + "_clamp_s", WrapMethod::ClampToEdge, WrapMethod::Repeat));
        assert(hasWrap(image + "_mirror_t", WrapMethod::Repeat, WrapMethod::MirroedRepeat));
    }
    assert(materialOf("file_clamp_s").BaseColorTexture == materialOf("file_clamp_s_again").BaseColorTexture);
    assert(resources.Created.size() == 6);
    // Editor vẫn biết texture đến từ file nào, dù wrap khác nhau.
    assert(!SourceOf(*scene, materialOf("file_repeat").BaseColorTexture).empty());
    assert(
        SourceOf(*scene, materialOf("file_clamp_s").BaseColorTexture) ==
        SourceOf(*scene, materialOf("file_repeat").BaseColorTexture)
    );
    std::cout << "  -> Texture wrap PASS!\n";
}

// COLLADA đánh số bộ UV bằng `set` của file, và Assimp giữ số đó: bộ duy nhất có thể nằm ở kênh 1. Mesh dùng kênh đầu
// tiên có dữ liệu; chỉ báo khi file có đúng bộ mà vật liệu cần nhưng mesh lại được vẽ bằng bộ khác.
void TestSceneImportCoordinateSets()
{
    std::cout << "[RUN] Importing a mesh whose texture coordinates aren't in the first set...\n";
    // sets: các input TEXCOORD của tam giác; indices: đỉnh và UV; binding: bộ mà vật liệu dùng.
    const auto document = [](const std::string& sets, const std::string& indices, const std::string& binding) {
        return R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><up_axis>Y_UP</up_axis></asset>
<library_images><image id="img"><init_from>texture.png</init_from></image></library_images>
<library_effects><effect id="fx"><profile_COMMON>
<newparam sid="surface"><surface type="2D"><init_from>img</init_from></surface></newparam>
<newparam sid="sampler"><sampler2D><source>surface</source></sampler2D></newparam>
<technique sid="common"><phong><diffuse><texture texture="sampler" texcoord="CHANNEL1"/></diffuse></phong></technique>
</profile_COMMON></effect></library_effects>
<library_materials><material id="mat" name="mat"><instance_effect url="#fx"/></material></library_materials>
<library_geometries><geometry id="geo"><mesh>
<source id="pos"><float_array id="pos-array" count="9">0 0 0 1 0 0 0 1 0</float_array>
<technique_common><accessor source="#pos-array" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<source id="uv"><float_array id="uv-array" count="6">0.25 0 1 0 0 1</float_array>
<technique_common><accessor source="#uv-array" count="3" stride="2"><param name="S" type="float"/><param name="T" type="float"/></accessor></technique_common></source>
<source id="other"><float_array id="other-array" count="6">0.75 0 0 0 0 0</float_array>
<technique_common><accessor source="#other-array" count="3" stride="2"><param name="S" type="float"/><param name="T" type="float"/></accessor></technique_common></source>
<vertices id="vert"><input semantic="POSITION" source="#pos"/></vertices>
<triangles count="1" material="m"><input semantic="VERTEX" source="#vert" offset="0"/>)" +
            sets + "<p>" + indices + R"(</p></triangles>
</mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="scene"><node id="node"><instance_geometry url="#geo"><bind_material><technique_common>
<instance_material symbol="m" target="#mat">)" +
            binding +
            R"(</instance_material></technique_common></bind_material></instance_geometry></node></visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#scene"/></scene>
</COLLADA>
)";
    };
    const std::string first = R"(<input semantic="TEXCOORD" source="#uv" offset="1" set="0"/>)";
    const std::string second = R"(<input semantic="TEXCOORD" source="#uv" offset="1" set="1"/>)";
    const std::string both = first + R"(<input semantic="TEXCOORD" source="#other" offset="2" set="1"/>)";
    const std::string useSecond = R"(<bind_vertex_input semantic="CHANNEL1" input_semantic="TEXCOORD" input_set="1"/>)";
    const auto root = WriteModelFiles(
        "ip_coordinate_sets",
        {{"second.dae", document(second, "0 0 1 1 2 2", useSecond)},
         {"unbound.dae", document(first, "0 0 1 1 2 2", "")}, // Assimp đoán bộ 1 từ tên CHANNEL1
         {"both.dae", document(both, "0 0 0 1 1 1 2 2 2", useSecond)},
         {"texture.png", "only its name matters"}}
    );
    TestResources resources;
    Model::AssimpSceneImporter importer(&resources);
    const auto countWarnings = [&](const char* name) {
        const auto scene = importer.ImportScene((root / name).string().c_str(), 1000);
        assert(scene && scene->CountMeshes() == 1);
        for (const Model::ImportedNode& node : scene->Nodes)
        {
            for (const Model::ImportedMesh& mesh : node.Meshes)
            {
                assert(mesh.Data.TextureCoordinates.size() == 3);
                assert(FloatEqual(mesh.Data.TextureCoordinates[0].x, 0.25f)); // Bộ "uv", không phải "other"
                assert(mesh.Material.BaseColorTexture != nullptr);
            }
        }
        assert(scene->Warnings.empty() || HasWarning(*scene, "on the coordinate set 1"));
        return scene->Warnings.size();
    };
    assert(countWarnings("second.dae") == 0);
    assert(countWarnings("unbound.dae") == 0);
    assert(countWarnings("both.dae") == 1);
    std::filesystem::remove_all(root);
    std::cout << "  -> Coordinate sets PASS!\n";
}

// File MTL cũ ghi tên ảnh bằng bảng mã ANSI, không phải UTF-8: ảnh vẫn phải tìm được, và khi không có ảnh thì chỉ là một
// cảnh báo chứ không làm hỏng cả model.
void TestSceneImportTextureNameEncoding()
{
    std::cout << "[RUN] Importing a model whose texture name isn't UTF-8...\n";
    const std::string triangle = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nusemtl paint\nf 1/1 2/1 3/1\n";
    const auto root = WriteModelFiles(
        "ip_texture_name_encoding",
        {{"found.obj", "mtllib found.mtl\n" + triangle},
         {"found.mtl", "newmtl paint\nmap_Kd maps\\caf\xE9.png\n"},
         {"missing.obj", "mtllib missing.mtl\n" + triangle},
         {"missing.mtl", "newmtl paint\nmap_Kd th\xE9.png\n"}}
    );
    std::filesystem::create_directories(root / "textures");
    std::ofstream(root / "textures" / u8"café.png") << "only its name matters";

    // Như resource manager thật: đường dẫn là UTF-8, ảnh không có thì trả về nullptr.
    class ExistingImages : public ConfiguredResources
    {
    public:
        CoreEngine::ITexture* CreateTexture(
            const std::string& path,
            CoreEngine::TextureColorSpace colorSpace,
            const CoreEngine::TextureConfiguration& sampler
        ) override
        {
            const bool exists = std::filesystem::exists(std::u8string(path.begin(), path.end()));
            return exists ? FromFile(path, colorSpace, sampler) : nullptr;
        }
    };
    ExistingImages resources;
    Model::AssimpSceneImporter importer(&resources);
    const auto found = importer.ImportScene((root / "found.obj").string().c_str(), 1000);
    assert(found && found->Warnings.empty() && found->Textures.size() == 1);
    assert(found->Textures[0].Source.ends_with("textures/caf\xC3\xA9.png"));

    const auto missing = importer.ImportScene((root / "missing.obj").string().c_str(), 1000);
    assert(missing && missing->CountMeshes() == 1 && missing->Textures.empty());
    assert(missing->Warnings.size() == 1 && HasWarning(*missing, "th\xC3\xA9.png' can't be read"));
    std::filesystem::remove_all(root);
    std::cout << "  -> Texture name encoding PASS!\n";
}

// Thứ tự tìm: đường dẫn như file ghi, rồi tên file cạnh model, rồi thư mục "textures". Ảnh trùng tên ở chỗ sau không được
// thắng ảnh ở chỗ trước.
void TestSceneImportTextureSearchOrder()
{
    std::cout << "[RUN] Choosing between textures of the same name...\n";
    namespace fs = std::filesystem;
    const fs::path root = WriteModelFiles("ip_texture_order", {{"wood.png", "beside"}});
    for (const char* folder : {"maps", "textures"})
    {
        fs::create_directories(root / folder);
        std::ofstream(root / folder / "wood.png") << folder;
    }
    const auto resolve = [&](const std::string& name) {
        return fs::path(Model::TexturePathResolver::Resolve(root, name));
    };
    assert(resolve("maps/wood.png") == root / "maps" / "wood.png");
    // Đường dẫn của máy tác giả, dấu ngăn kiểu Windows hay POSIX: chỉ còn tên file.
    for (const char* name : {"Z:\\author\\art\\wood.png", "/home/author/wood.png", "gone\\wood.png", "wood.png"})
    {
        assert(resolve(name) == root / "wood.png");
    }
    fs::remove(root / "wood.png");
    assert(resolve("gone/wood.png") == root / "textures" / "wood.png");
    // Không có ở đâu: giữ đường dẫn của file, để cảnh báo nêu đúng nó.
    assert(resolve("gone/stone.png") == root / "gone" / "stone.png");
    fs::remove_all(root);
    std::cout << "  -> Texture search order PASS!\n";
}
}

std::vector<TestCase> GetSceneImportTextureTests()
{
    return {
        {"SceneImportTextureCoordinates", TestSceneImportTextureCoordinates},
        {"SceneImportTextureFallback", TestSceneImportTextureFallback},
        {"SceneImportTextureOrigins", TestSceneImportTextureOrigins},
        {"SceneImportTextureWrap", TestSceneImportTextureWrap},
        {"SceneImportCoordinateSets", TestSceneImportCoordinateSets},
        {"SceneImportTextureNameEncoding", TestSceneImportTextureNameEncoding},
        {"SceneImportTextureSearchOrder", TestSceneImportTextureSearchOrder},
    };
}
