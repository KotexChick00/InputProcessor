#include "../ActiveAssert.hpp"
#include "EngineLogicTests.hpp"
#include "TestHelpers.hpp"
#include "TestResources.hpp"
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

// alphaMode của glTF được đọc vào ImportedMaterial: alpha_modes.gltf có 2 quad OPAQUE (mặc định) và 1 quad BLEND;
// bản sao đổi BLEND thành MASK với alphaCutoff 0.3. Không cần texture nên importer chạy không có resource manager.
void TestSceneImportAlphaMode() {
    std::cout << "[RUN] Importing the glTF alphaMode of materials...\n";
    namespace fs = std::filesystem;
    const fs::path assets = TEST_ASSET_DIR;

    auto alphaOf = [](const Model::ImportedScene& scene, const std::string& meshName) {
        for (const auto& node : scene.Nodes)
        {
            for (const auto& mesh : node.Meshes)
            {
                if (mesh.Name == meshName) return mesh.Material;
            }
        }
        assert(false && "mesh not found");
        return Model::ImportedMaterial();
    };

    FileSceneImporter importer(nullptr);
    const std::string blendFile = (assets / "features/gltf/alpha_modes.gltf").string();
    auto blend = importer.ImportScene(blendFile.c_str(), 1000);
    assert(blend && blend->CountMeshes() == 3);
    assert(alphaOf(*blend, "orientation_quad").Alpha == Model::AlphaMode::Opaque);
    assert(alphaOf(*blend, "backdrop_quad").Alpha == Model::AlphaMode::Opaque);
    assert(alphaOf(*blend, "alpha_disc_quad").Alpha == Model::AlphaMode::Blend);

    const fs::path root = fs::temp_directory_path() / "ip_alpha_mask";
    fs::remove_all(root);
    fs::create_directories(root);
    fs::copy_file(assets / "features/gltf/alpha_modes.bin", root / "alpha_modes.bin");
    std::ifstream in(assets / "features/gltf/alpha_modes.gltf");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string blendMode = "\"alphaMode\": \"BLEND\"";
    const size_t at = text.find(blendMode);
    assert(at != std::string::npos);
    text.replace(at, blendMode.size(), "\"alphaMode\": \"MASK\", \"alphaCutoff\": 0.3");
    std::ofstream(root / "alpha_modes.gltf") << text;
    const std::string maskFile = (root / "alpha_modes.gltf").string();
    auto mask = importer.ImportScene(maskFile.c_str(), 1000);
    assert(mask && mask->CountMeshes() == 3);
    const Model::ImportedMaterial masked = alphaOf(*mask, "alpha_disc_quad");
    assert(masked.Alpha == Model::AlphaMode::Mask);
    assert(FloatEqual(masked.AlphaCutoff, 0.3f));
    fs::remove_all(root);
    std::cout << "  -> Alpha mode PASS!\n";
}

// ModelNodeBuilder chỉ bật blending cho material Blend: alpha_disc_quad (BLEND) có MeshConfigComponent blending bật,
// ghi depth tắt; hai quad Opaque không có; bản sao đổi sang MASK thì alpha_disc_quad cũng không blending.
void TestSceneImportAlphaBlending() {
    std::cout << "[RUN] Building Node tree with blending only for Blend materials...\n";
    namespace fs = std::filesystem;
    const fs::path assets = TEST_ASSET_DIR;
    FileSceneImporter importer(nullptr);

    auto blendingOf = [&](const std::string& file, const char* meshName) {
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 3);
        Unique<Node> root = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*scene, *root, "alpha");
        Node* node = root->FindChild(meshName, true);
        assert(node && node->HasComponent<MeshComponent>());
        if (!node->HasComponent<MeshConfigComponent>()) return std::pair<bool, bool>(false, false);
        const MeshConfigComponent* config = node->GetComponent<MeshConfigComponent>();
        return std::pair<bool, bool>(config->BlendOptions.Enabled, config->DepthOptions.Operation == CoreEngine::DepthOperation::ReadAndWrite);
    };

    auto cutoffOf = [&](const std::string& file, const char* meshName) {
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 3);
        Unique<Node> root = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*scene, *root, "alpha");
        Node* node = root->FindChild(meshName, true);
        assert(node && node->HasComponent<MeshMaterialComponent>());
        return node->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PbrMaterialData>()->AlphaCutoff;
    };

    const std::string blendFile = (assets / "features/gltf/alpha_modes.gltf").string();
    assert(cutoffOf(blendFile, "alpha_disc_quad") == 0.0f); // Blend không alpha test
    const auto disc = blendingOf(blendFile, "alpha_disc_quad");
    assert(disc.first && !disc.second); // blending bật, không ghi depth
    assert(!blendingOf(blendFile, "orientation_quad").first);
    assert(!blendingOf(blendFile, "backdrop_quad").first);

    const fs::path root = fs::temp_directory_path() / "ip_alpha_blending_mask";
    fs::remove_all(root);
    fs::create_directories(root);
    fs::copy_file(assets / "features/gltf/alpha_modes.bin", root / "alpha_modes.bin");
    std::ifstream in(assets / "features/gltf/alpha_modes.gltf");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string blendMode = "\"alphaMode\": \"BLEND\"";
    const size_t at = text.find(blendMode);
    assert(at != std::string::npos);
    text.replace(at, blendMode.size(), "\"alphaMode\": \"MASK\", \"alphaCutoff\": 0.3");
    std::ofstream(root / "alpha_modes.gltf") << text;
    const std::string maskFile = (root / "alpha_modes.gltf").string();
    assert(!blendingOf(maskFile, "alpha_disc_quad").first);
    assert(FloatEqual(cutoffOf(maskFile, "alpha_disc_quad"), 0.3f)); // Mask: alpha test theo alphaCutoff
    assert(cutoffOf(maskFile, "backdrop_quad") == 0.0f);
    fs::remove_all(root);
    std::cout << "  -> Alpha blending PASS!\n";
}

// doubleSided của glTF: false (mặc định) thì bỏ mặt sau, vẫn đọc/ghi depth như mesh đặc; true thì vẽ cả hai mặt.
// Định dạng khác không nêu mặt nào được vẽ: giữ như cũ, vẽ cả hai mặt.
void TestSceneImportDoubleSided() {
    std::cout << "[RUN] Building Node tree with culling only for single-sided glTF materials...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    FileSceneImporter importer(nullptr);
    const std::string file = (assets / "features/gltf/double_sided.gltf").string();
    {
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 3);
        Unique<Node> root = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*scene, *root, "sides");
        for (const char* name : { "single_sided", "mirrored" }) {
            const MeshConfigComponent* config = root->FindChild(name, true)->GetComponent<MeshConfigComponent>();
            assert(config && config->CullFaceOptions.Enabled && config->CullFaceOptions.CullFaceMode == CullFaceMode::Back);
            assert(!config->BlendOptions.Enabled && config->DepthOptions.Enabled);
            assert(config->DepthOptions.Operation == DepthOperation::ReadAndWrite && config->DepthOptions.PassFunc == DepthPassFunc::Less);
        }
        const MeshConfigComponent* both = root->FindChild("double_sided", true)->GetComponent<MeshConfigComponent>();
        assert(!both || !both->CullFaceOptions.Enabled);

        auto obj = importer.ImportScene((assets / "models/obj/spider.obj").string().c_str(), 1000);
        assert(obj);
        Unique<Node> objRoot = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*obj, *objRoot, "spider");
        objRoot->Traverse([](Node& node) { assert(!node.HasComponent<MeshConfigComponent>()); });
    }
    ECS::Shutdown();
    std::cout << "  -> Double-sided materials PASS!\n";
}

// COLLADA khai báo độ trong suốt bằng <transparent>/<transparency>, không bằng alpha của màu diffuse: file có diffuse
// alpha 0 mà không có <transparent> là vật liệu đục.
void TestSceneImportColladaDiffuseAlpha() {
    std::cout << "[RUN] Importing COLLADA materials takes the opacity from <transparent>, not the diffuse alpha...\n";
    const auto document = [](const std::string& transparency) {
        return R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><up_axis>Y_UP</up_axis></asset>
<library_effects><effect id="fx"><profile_COMMON><technique sid="common"><phong>
<diffuse><color>0.2 0.4 0.6 0</color></diffuse>)" + transparency + R"(
</phong></technique></profile_COMMON></effect></library_effects>
<library_materials><material id="mat"><instance_effect url="#fx"/></material></library_materials>
<library_geometries><geometry id="geo"><mesh>
<source id="pos"><float_array id="pos-array" count="9">0 0 0 1 0 0 0 1 0</float_array>
<technique_common><accessor source="#pos-array" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="vert"><input semantic="POSITION" source="#pos"/></vertices>
<triangles count="1" material="m"><input semantic="VERTEX" source="#vert" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="scene"><node id="node"><instance_geometry url="#geo"><bind_material><technique_common>
<instance_material symbol="m" target="#mat"/></technique_common></bind_material></instance_geometry></node></visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#scene"/></scene>
</COLLADA>
)";
    };
    const auto root = WriteModelFiles("ip_collada_alpha", {
        { "opaque.dae", document("") },
        { "blend.dae", document("<transparent><color>1 1 1 1</color></transparent><transparency><float>0.5</float></transparency>") } });

    Model::AssimpSceneImporter importer(nullptr);
    const auto materialOf = [&](const char* name) {
        const std::string file = (root / name).string();
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 1);
        for (const auto& node : scene->Nodes) {
            if (!node.Meshes.empty()) return node.Meshes[0].Material;
        }
        assert(false && "mesh not found");
        return Model::ImportedMaterial();
    };
    const Model::ImportedMaterial blend = materialOf("blend.dae");
    assert(blend.Alpha == Model::AlphaMode::Blend && FloatEqual(blend.BaseColor.a, 0.5f));
    const Model::ImportedMaterial opaque = materialOf("opaque.dae");
    assert(FloatEqual(opaque.BaseColor.r, 0.2f) && FloatEqual(opaque.BaseColor.g, 0.4f) && FloatEqual(opaque.BaseColor.b, 0.6f));
    assert(opaque.Alpha == Model::AlphaMode::Opaque && FloatEqual(opaque.BaseColor.a, 1.0f));
    std::filesystem::remove_all(root);
    std::cout << "  -> COLLADA diffuse alpha PASS!\n";
}

// Vật liệu Phong của các mesh, theo thứ tự trong file.
std::vector<Model::ImportedPhong> PhongMaterialsOf(const Model::ImportedScene& scene)
{
    std::vector<Model::ImportedPhong> result;
    for (const Model::ImportedNode& node : scene.Nodes)
    {
        for (const Model::ImportedMesh& mesh : node.Meshes)
        {
            result.push_back(std::get<Model::ImportedPhong>(mesh.Material.Shading));
        }
    }
    return result;
}

// Vật liệu Phong không có chỗ cho map độ trong suốt và map gồ ghề của file OBJ: phải báo, vì hình vẽ ra khác hẳn (lá cây
// thành tấm đặc). Map phát sáng thì được đọc; file không nêu màu (đen) thì lấy trắng, để map còn tác dụng.
void TestSceneImportSkippedMaps()
{
    std::cout << "[RUN] The maps of a material that the importer doesn't read are reported...\n";
    const auto root = WriteModelFiles(
        "ip_skipped_maps",
        {{"maps.obj",
          "mtllib maps.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\n"
          "usemtl leaf\nf 1/1 2/1 3/1\nusemtl brick\nf 1/1 2/1 3/1\nusemtl lamp\nf 1/1 2/1 3/1\n"
          "usemtl plain\nf 1/1 2/1 3/1\nusemtl twice\nf 1/1 2/1 3/1\n"},
         {"maps.mtl",
          "newmtl leaf\nmap_Kd texture.png\nmap_d texture.png\n"
          "newmtl brick\nmap_Kd texture.png\nmap_Bump texture.png\n"
          "newmtl lamp\nmap_Ke texture.png\n"
          // Map ambient thường chỉ lặp lại map màu; map gồ ghề trùng ảnh với normal map thì đã được đọc.
          "newmtl plain\nmap_Kd texture.png\nmap_Ka texture.png\nmap_Ks texture.png\n"
          "newmtl twice\nnorm texture.png\nmap_Bump texture.png\n"},
         {"texture.png", "only its name matters"}}
    );
    TestResources resources;
    Model::AssimpSceneImporter importer(&resources);
    const auto scene = importer.ImportScene((root / "maps.obj").string().c_str(), 1000);
    assert(scene && scene->CountMeshes() == 5);
    assert(HasWarning(*scene, "material 'leaf' has an opacity map"));
    assert(HasWarning(*scene, "material 'brick' has a bump map"));
    assert(scene->Warnings.size() == 2);
    const std::vector<Model::ImportedPhong> materials = PhongMaterialsOf(*scene);
    const Model::ImportedPhong& lamp = materials.at(2);
    assert(lamp.EmissiveTexture && lamp.Emissive == glm::vec3(1, 1, 1));
    std::filesystem::remove_all(root);
    std::cout << "  -> Skipped maps PASS!\n";
}

// Vệt sáng của vật liệu Phong lấy từ file: vật nhám phải nhám. File không nêu thì giữ mặc định của ImportedPhong, kể cả
// khi Assimp tự đặt một màu (trắng cho STL và PLY, xám cho vật liệu Lambert của COLLADA).
void TestSceneImportPhongHighlight()
{
    std::cout << "[RUN] Importing the specular color and the shininess of a material...\n";
    const std::string triangle = "\nf 1 2 3\n";
    const std::string document = R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><up_axis>Y_UP</up_axis></asset>
<library_effects>
<effect id="fx1"><profile_COMMON><technique sid="common"><lambert><diffuse><color>0.2 0.4 0.6 1</color></diffuse></lambert></technique></profile_COMMON></effect>
<effect id="fx2"><profile_COMMON><technique sid="common"><phong><diffuse><color>0.2 0.4 0.6 1</color></diffuse>
<specular><color>0.1 0.2 0.3 1</color></specular><shininess><float>64</float></shininess></phong></technique></profile_COMMON></effect>
</library_effects>
<library_materials><material id="mat1"><instance_effect url="#fx1"/></material><material id="mat2"><instance_effect url="#fx2"/></material></library_materials>
<library_geometries><geometry id="geo"><mesh>
<source id="pos"><float_array id="pos-array" count="9">0 0 0 1 0 0 0 1 0</float_array>
<technique_common><accessor source="#pos-array" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="vert"><input semantic="POSITION" source="#pos"/></vertices>
<triangles count="1" material="m"><input semantic="VERTEX" source="#vert" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="scene">
<node id="lambert" name="lambert"><instance_geometry url="#geo"><bind_material><technique_common><instance_material symbol="m" target="#mat1"/></technique_common></bind_material></instance_geometry></node>
<node id="phong" name="phong"><instance_geometry url="#geo"><bind_material><technique_common><instance_material symbol="m" target="#mat2"/></technique_common></bind_material></instance_geometry></node>
</visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#scene"/></scene>
</COLLADA>
)";
    const auto root = WriteModelFiles(
        "ip_phong_highlight",
        {{"paint.obj",
          "mtllib paint.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\n"
          "o matte\nusemtl matte" +
              triangle + "o shiny\nusemtl shiny" + triangle + "o noExponent\nusemtl noExponent" + triangle +
              "o onlyMap\nusemtl onlyMap\nf 1/1 2/1 3/1\n"},
         {"paint.mtl",
          "newmtl matte\nKs 0 0 0\nNs 200\n"
          "newmtl shiny\nKs 1 0.5 0.25\nNs 500\nillum 2\n"
          "newmtl noExponent\nKs 0.5 0.5 0.5\n"
          "newmtl onlyMap\nmap_Ks texture.png\n"},
         {"texture.png", "only its name matters"},
         {"bare.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"},
         {"both.dae", document}}
    );
    TestResources resources;
    // Vật liệu Phong của mesh đầu tiên trong node có tên này (rỗng: node nào cũng được). Model mẫu không cần ảnh.
    const auto phongOf = [&](const std::filesystem::path& file, const std::string& name) {
        Model::AssimpSceneImporter importer(file.parent_path() == root ? &resources : nullptr);
        const auto scene = importer.ImportScene(file.string().c_str(), 1000);
        assert(scene);
        for (const Model::ImportedNode& node : scene->Nodes)
        {
            if (!node.Meshes.empty() && (name.empty() || node.Name == name))
            {
                return std::get<Model::ImportedPhong>(node.Meshes[0].Material.Shading);
            }
        }
        assert(false && "mesh not found");
        return Model::ImportedPhong();
    };
    const auto check = [](const Model::ImportedPhong& phong, const glm::vec3& specular, float shininess) {
        assert(Vec3Equal(phong.Specular, specular) && FloatEqual(phong.Shininess, shininess, 0.01f));
    };
    const Model::ImportedPhong unset;
    check(phongOf(root / "paint.obj", "matte"), glm::vec3(0), 200);
    check(phongOf(root / "paint.obj", "shiny"), glm::vec3(1, 0.5f, 0.25f), 500);
    check(phongOf(root / "paint.obj", "noExponent"), glm::vec3(0.5f), unset.Shininess); // Assimp cho số mũ 0
    check(phongOf(root / "paint.obj", "onlyMap"), unset.Specular, unset.Shininess);     // Nhân với màu đen thì mất map
    assert(phongOf(root / "paint.obj", "onlyMap").SpecularTexture != nullptr);
    check(phongOf(root / "bare.obj", ""), unset.Specular, unset.Shininess);
    check(phongOf(root / "both.dae", "phong"), glm::vec3(0.1f, 0.2f, 0.3f), 64);
    assert(phongOf(root / "both.dae", "lambert").Specular == glm::vec3(0));

    // FBX để hệ số của màu riêng (SpecularFactor): con sói có màu trắng nhân 0.
    const std::filesystem::path models = std::filesystem::path(TEST_ASSET_DIR) / "models";
    assert(phongOf(models / "fbx" / "Wolf_One_fbx7.4_binary.fbx", "").Specular == glm::vec3(0));
    check(phongOf(models / "stl" / "Spider_binary.stl", ""), unset.Specular, unset.Shininess);
    check(phongOf(models / "ply" / "cube_uv.ply", ""), unset.Specular, unset.Shininess);
    std::filesystem::remove_all(root);
    std::cout << "  -> Phong highlight PASS!\n";
}

// Màu phát sáng của file vào vật liệu Phong, để một ngọn đèn mở ra không bị tối. Màu đen là không phát sáng.
void TestSceneImportEmissiveColor()
{
    std::cout << "[RUN] Importing the emissive color of a material...\n";
    const auto root = WriteModelFiles(
        "ip_emissive_color",
        {{"lamps.obj",
          "mtllib lamps.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\n"
          "usemtl bulb\nf 1/1 2/1 3/1\nusemtl wall\nf 1/1 2/1 3/1\nusemtl screen\nf 1/1 2/1 3/1\n"},
         {"lamps.mtl",
          "newmtl bulb\nKe 1 0.5 0\n"
          "newmtl wall\nKe 0 0 0\n"
          "newmtl screen\nKe 1 1 1\nmap_Ke texture.png\n"},
         {"texture.png", "only its name matters"}}
    );
    TestResources resources;
    const std::string file = (root / "lamps.obj").string();
    const auto scene = Model::AssimpSceneImporter(&resources).ImportScene(file.c_str(), 1000);
    assert(scene && scene->Warnings.empty());
    const std::vector<Model::ImportedPhong> materials = PhongMaterialsOf(*scene);
    assert(materials.size() == 3);
    const Model::ImportedPhong &bulb = materials[0], &wall = materials[1], &screen = materials[2];
    assert(bulb.Emissive == glm::vec3(1, 0.5f, 0) && !bulb.EmissiveTexture);
    assert(wall.Emissive == glm::vec3(0) && !wall.EmissiveTexture);
    assert(screen.EmissiveTexture && screen.Emissive == glm::vec3(1, 1, 1));
    std::filesystem::remove_all(root);
    std::cout << "  -> Emissive color PASS!\n";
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

std::vector<TestCase> GetSceneImportMaterialTests()
{
    return {
        {"SceneImportTextureCoordinates", TestSceneImportTextureCoordinates},
        {"SceneImportTextureFallback", TestSceneImportTextureFallback},
        {"SceneImportTextureOrigins", TestSceneImportTextureOrigins},
        {"SceneImportTextureWrap", TestSceneImportTextureWrap},
        {"SceneImportAlphaMode", TestSceneImportAlphaMode},
        {"SceneImportAlphaBlending", TestSceneImportAlphaBlending},
        {"SceneImportDoubleSided", TestSceneImportDoubleSided},
        {"SceneImportColladaDiffuseAlpha", TestSceneImportColladaDiffuseAlpha},
        {"SceneImportSkippedMaps", TestSceneImportSkippedMaps},
        {"SceneImportPhongHighlight", TestSceneImportPhongHighlight},
        {"SceneImportEmissiveColor", TestSceneImportEmissiveColor},
        {"SceneImportCoordinateSets", TestSceneImportCoordinateSets},
        {"SceneImportTextureNameEncoding", TestSceneImportTextureNameEncoding},
        {"SceneImportTextureSearchOrder", TestSceneImportTextureSearchOrder},
    };
}
