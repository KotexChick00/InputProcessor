#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include "AssimpPbrTestHelpers.hpp"
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Fallback/Assimp/AssimpMaterialReader.hpp>
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/MetallicRoughnessPacker.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <assimp/scene.h>
#include <stb_image.h>
#include <stb_image_write.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace AssimpPbrTestHelpers;

namespace
{
    std::string ToBase64(const Bytes& bytes)
    {
        const char* const digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string text;
        for (size_t i = 0; i < bytes.size(); i += 3)
        {
            const size_t count = std::min<size_t>(3, bytes.size() - i);
            unsigned int group = 0;
            for (size_t j = 0; j < 3; ++j)
            {
                group = group << 8 | (j < count ? bytes[i + j] : 0U);
            }
            for (size_t j = 0; j < 4; ++j)
            {
                text += j <= count ? digits[group >> (18 - 6 * j) & 63U] : '=';
            }
        }
        return text;
    }

    void Connect(std::string& connections, int child, int parent, const std::string& property = "")
    {
        connections += "\tC: \"";
        connections += property.empty() ? "OO" : "OP";
        connections += "\"," + std::to_string(child) + "," + std::to_string(parent);
        if (!property.empty())
        {
            connections += ", \"" + property + "\"";
        }
        connections += "\n";
    }

    // Model thứ index (dưới 10): một tam giác với vật liệu "phong" riêng, mã 60<index>. properties: các dòng P: của nó.
    void AppendFbxMesh(
        std::string& objects,
        std::string& connections,
        int index,
        const std::string& name,
        const std::string& properties
    )
    {
        const std::string number = std::to_string(index);
        objects.append("\tGeometry: 30").append(number).append(", \"Geometry::g").append(number);
        objects += R"(", "Mesh" {
		Vertices: *9 { a: 0,0,0,100,0,0,0,100,0 }
		PolygonVertexIndex: *3 { a: 0,1,-3 }
		LayerElementMaterial: 0 {
			MappingInformationType: "AllSame"
			ReferenceInformationType: "IndexToDirect"
			Materials: *1 { a: 0 }
		}
		Layer: 0 {
			LayerElement:  {
				Type: "LayerElementMaterial"
				TypedIndex: 0
			}
		}
	}
	Model: 40)";
        objects.append(number).append(", \"Model::").append(name).append("\", \"Mesh\" { }\n");
        objects.append("\tMaterial: 60").append(number).append(", \"Material::").append(name);
        objects.append("\", \"\" {\n\t\tShadingModel: \"phong\"\n\t\tProperties70:  { ");
        objects.append(properties).append(" }\n\t}\n");
        Connect(connections, 400 + index, 0);
        Connect(connections, 300 + index, 400 + index);
        Connect(connections, 600 + index, 400 + index);
    }

    std::string FbxText(const std::string& objects, const std::string& connections)
    {
        return "; FBX 7.4.0 project file\nFBXHeaderExtension:  { FBXVersion: 7400 }\n"
               "GlobalSettings:  { Properties70:  { P: \"UnitScaleFactor\", \"double\", \"Number\", \"\",1 } }\n"
               "Objects:  {\n" +
            objects + "}\nConnections:  {\n" + connections + "}\n";
    }

    std::string FbxNumber(const std::string& property, const std::string& value)
    {
        return "P: \"" + property + "\", \"double\", \"Number\", \"\"," + value + "\n";
    }

    struct FbxMaterial
    {
        std::string Name;
        std::string Properties;
        // { thuộc tính của vật liệu, file ảnh nối vào nó }
        std::vector<std::pair<std::string, std::string>> Maps;
    };

    // Đọc một file FBX có một tam giác cho mỗi vật liệu (nhiều nhất 10). Ảnh của các map là PNG xám một màu: 200 cho
    // "metal.png", 50 cho "rough.png", 90 cho các ảnh khác.
    std::unique_ptr<Model::ImportedScene> ImportFbxMaterials(
        const std::vector<FbxMaterial>& materials, CoreEngine::BaseResourceManager& resources
    )
    {
        std::string objects, connections;
        std::vector<std::string> files;
        for (size_t i = 0; i < materials.size(); ++i)
        {
            const FbxMaterial& material = materials[i];
            AppendFbxMesh(objects, connections, static_cast<int>(i), material.Name, material.Properties);
            for (const auto& [property, file] : material.Maps)
            {
                const int texture = 500 + static_cast<int>(files.size());
                const std::string number = std::to_string(texture);
                objects.append("\tTexture: ").append(number).append(", \"Texture::t").append(number);
                objects.append("\", \"\" {\n\t\tFileName: \"").append(file);
                objects.append("\"\n\t\tRelativeFilename: \"").append(file).append("\"\n\t}\n");
                Connect(connections, texture, 600 + static_cast<int>(i), property);
                files.push_back(file);
            }
        }
        const auto root = WriteModelFiles("ip_pbr_fbx_maps", {{"maps.fbx", FbxText(objects, connections)}});
        for (const std::string& file : files)
        {
            WriteBytes(root / file, GrayPng(2, file == "metal.png" ? 200 : file == "rough.png" ? 50 : 90));
        }
        auto scene = Model::AssimpSceneImporter(&resources).ImportScene((root / "maps.fbx").string().c_str(), 1000);
        std::filesystem::remove_all(root);
        assert(scene && scene->CountMeshes() == materials.size());
        return scene;
    }

    // Cùng các trường hợp trên nhưng qua FBXConverter thật, để biết nó đặt những khóa nào. "old": map ReflectionFactor;
    // "layered": cũng vậy qua một LayeredTexture; "maya": map metalness; "mixed": hệ số metallic kèm map ReflectionFactor;
    // "embedded": map ReflectionFactor nhúng trong file, khi đó Assimp ghi hai đường dẫn khác nhau cho cùng một ảnh; "both":
    // map metalness thật kèm map ReflectionFactor.
    void TestSceneImportPbrFbx()
    {
        std::cout << "[RUN] Reading the materials of an FBX file...\n";
        std::string objects, connections;
        const std::vector<std::string> names = {"old", "layered", "maya", "mixed", "embedded", "both"};
        for (int i = 0; i < 6; ++i)
        {
            const std::string factor = names[i] == "mixed" ? R"(P: "Maya|metallic", "double", "Number", "",0.3)" : "";
            AppendFbxMesh(objects, connections, i, names[i], factor);
        }
        objects += R"(	Texture: 500, "Texture::t", "" {
		FileName: "texture.png"
		RelativeFilename: "texture.png"
	}
	LayeredTexture: 700, "LayeredTexture::l", "" { }
	Texture: 501, "Texture::e", "" {
		FileName: "embedded.png"
		RelativeFilename: "embedded.png"
	}
	Video: 800, "Video::v", "Clip" {
		RelativeFilename: "embedded.png"
		Content: , ")" +
            ToBase64(GrayPng(2, 200)) + "\"\n\t}\n";
        Connect(connections, 500, 600, "ReflectionFactor");
        Connect(connections, 500, 700);
        Connect(connections, 700, 601, "ReflectionFactor");
        Connect(connections, 500, 602, "Maya|metalness");
        Connect(connections, 500, 603, "ReflectionFactor");
        Connect(connections, 800, 501);
        Connect(connections, 501, 604, "ReflectionFactor");
        Connect(connections, 500, 605, "ReflectionFactor");
        Connect(connections, 500, 605, "Maya|metalness");

        const auto root = WriteModelFiles("ip_pbr_fbx", {{"materials.fbx", FbxText(objects, connections)}});
        WriteBytes(root / "texture.png", GrayPng(2, 200));
        ExportResources resources;
        const auto scene =
            Model::AssimpSceneImporter(&resources).ImportScene((root / "materials.fbx").string().c_str(), 1000);
        assert(scene && scene->CountMeshes() == 6);
        const auto materialOf = [&](const std::string& name) -> const Model::ImportedMaterial& {
            const Model::ImportedNode& node = scene->Nodes[IndexOf(*scene, name)];
            assert(node.Meshes.size() == 1);
            return node.Meshes[0].Material;
        };
        assert(std::holds_alternative<Model::ImportedPhong>(materialOf("old").Shading));
        assert(std::holds_alternative<Model::ImportedPhong>(materialOf("layered").Shading));
        assert(std::holds_alternative<Model::ImportedPhong>(materialOf("embedded").Shading));
        const Model::ImportedPbr& maya = PbrOf(materialOf("maya"));
        assert(maya.Metallic == 1.0f && maya.MetallicRoughnessTexture);
        const Model::ImportedPbr& mixed = PbrOf(materialOf("mixed"));
        assert(FloatEqual(mixed.Metallic, 0.3f) && !mixed.MetallicRoughnessTexture);
        assert(PbrOf(materialOf("both")).MetallicRoughnessTexture);
        std::filesystem::remove_all(root);
        std::cout << "  -> FBX materials PASS!\n";
    }

    // Vật liệu Standard Surface của Maya và PBR của 3ds Max: roughness của mặt ở "specularRoughness" (diffuseRoughness
    // là đại lượng khác), normal map ở "normalCamera" hoặc "norm_map". "bump_map" của 3ds Max có thể là bản đồ độ cao.
    void TestSceneImportPbrFbxMaya()
    {
        std::cout << "[RUN] Reading the Maya and 3ds Max PBR materials of an FBX file...\n";
        ExportResources resources;
        const auto scene = ImportFbxMaterials(
            {{"standard",
              "",
              {{"Maya|baseColor", "color.png"},
               {"Maya|metalness", "metal.png"},
               {"Maya|diffuseRoughness", "diffuse_rough.png"},
               {"Maya|specularRoughness", "rough.png"},
               {"Maya|normalCamera", "normal.png"}}},
             {"nometal",
              FbxNumber("Maya|metalness", "1"),
              {{"Maya|baseColor", "color.png"}, {"Maya|specularRoughness", "rough.png"}}},
             {"norm", "", {{"3dsMax|main|norm_map", "normal.png"}}},
             {"plain", "", {{"NormalMap", "normal.png"}, {"Maya|normalCamera", "other.png"}}},
             {"bump", "", {{"3dsMax|Parameters|bump_map", "height.png"}}}},
            resources
        );
        const std::vector<Model::ImportedMaterial> materials = MaterialsOf(*scene);

        const Model::ImportedPbr& standard = PbrOf(materials[0]);
        assert(standard.Metallic == 1.0f && standard.Roughness == 1.0f);
        CheckPacked(RecordOf(*scene, standard.MetallicRoughnessTexture).EmbeddedBytes, 2, 50, 200);
        assert(SourceOf(*scene, materials[0].NormalTexture).ends_with("normal.png"));
        assert(ColorSpaceOf(materials[0].NormalTexture) == CoreEngine::TextureColorSpace::Linear);

        const Model::ImportedPbr& noMetal = PbrOf(materials[1]);
        assert(noMetal.Roughness == 1.0f);
        CheckPacked(RecordOf(*scene, noMetal.MetallicRoughnessTexture).EmbeddedBytes, 2, 50, 255);

        assert(SourceOf(*scene, materials[2].NormalTexture).ends_with("normal.png"));
        assert(SourceOf(*scene, materials[3].NormalTexture).ends_with("normal.png")); // "NormalMap" đi trước
        assert(!materials[4].NormalTexture);
        assert(HasWarning(*scene, "material 'bump' has a 3ds Max bump map"));
        assert(scene->Warnings.size() == 1);
        std::cout << "  -> Maya and 3ds Max PBR materials PASS!\n";
    }

    // Vật liệu Stingray của Maya tắt map bằng "use_*_map" = 0 mà vẫn để ảnh nối vào.
    void TestSceneImportPbrFbxSwitches()
    {
        std::cout << "[RUN] Skipping the maps that a Stingray material switches off...\n";
        const auto stingray = [](const std::string& name, const std::string& use) {
            std::string properties = FbxNumber("Maya|metallic", "0") + FbxNumber("Maya|roughness", "0.4");
            for (const char* map : {"color", "metallic", "roughness", "emissive", "ao", "normal"})
            {
                properties += FbxNumber(std::string("Maya|use_") + map + "_map", use);
            }
            return FbxMaterial{
                name,
                properties,
                {{"Maya|TEX_color_map", "color.png"},
                 {"Maya|TEX_metallic_map", "metal.png"},
                 {"Maya|TEX_roughness_map", "rough.png"},
                 {"Maya|TEX_emissive_map", "emissive.png"},
                 {"Maya|TEX_ao_map", "ao.png"},
                 {"Maya|TEX_normal_map", "normal.png"}}};
        };
        ExportResources resources;
        const auto scene = ImportFbxMaterials({stingray("off", "0"), stingray("on", "1")}, resources);
        const std::vector<Model::ImportedMaterial> materials = MaterialsOf(*scene);

        const Model::ImportedPbr& off = PbrOf(materials[0]);
        assert(off.Metallic == 0.0f && FloatEqual(off.Roughness, 0.4f));
        assert(!materials[0].BaseColorTexture && !materials[0].NormalTexture);
        assert(!off.MetallicRoughnessTexture && !off.EmissiveTexture && !off.OcclusionTexture);

        const Model::ImportedPbr& on = PbrOf(materials[1]);
        assert(on.Metallic == 1.0f && on.Roughness == 1.0f);
        assert(materials[1].BaseColorTexture && materials[1].NormalTexture);
        assert(on.MetallicRoughnessTexture && on.EmissiveTexture && on.OcclusionTexture);
        assert(scene->Warnings.empty());
        std::cout << "  -> Switched off maps PASS!\n";
    }
}

std::vector<TestCase> GetAssimpPbrFbxTests()
{
    return {
        {"SceneImportPbrFbx", TestSceneImportPbrFbx},
        {"SceneImportPbrFbxMaya", TestSceneImportPbrFbxMaya},
        {"SceneImportPbrFbxSwitches", TestSceneImportPbrFbxSwitches},
    };
}
