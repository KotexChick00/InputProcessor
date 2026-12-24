#include "../ActiveAssert.hpp"
#include "EngineLogicTests.hpp"
#include "TestHelpers.hpp"
#include "TestResources.hpp"
#include <Model/Gltf/GltfSceneExporter.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpMaterialReader.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSceneImporter.hpp>
#include <Model/Importers/AssimpModelImporter/MetallicRoughnessPacker.hpp>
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

namespace
{
    using Bytes = std::vector<unsigned char>;

    // PNG xám width x height, mọi pixel bằng value.
    Bytes GrayPng(int width, int height, unsigned char value)
    {
        const Bytes pixels(static_cast<size_t>(width) * height, value);
        Bytes png;
        const auto append = [](void* target, void* data, int count) {
            const auto* begin = static_cast<const unsigned char*>(data);
            static_cast<Bytes*>(target)->insert(static_cast<Bytes*>(target)->end(), begin, begin + count);
        };
        const int isWritten = stbi_write_png_to_func(append, &png, width, height, 1, pixels.data(), width);
        assert(isWritten);
        return png;
    }

    Bytes GrayPng(int size, unsigned char value)
    {
        return GrayPng(size, size, value);
    }

    void WriteBytes(const std::filesystem::path& file, const Bytes& bytes)
    {
        std::ofstream stream(file, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        assert(stream);
    }

    // Ảnh ghép phải rộng và cao size, mọi pixel bằng (255, roughness, metallic).
    void CheckPacked(const std::shared_ptr<const Bytes>& png, int size, int roughness, int metallic)
    {
        assert(png);
        int width = 0, height = 0, channels = 0;
        stbi_set_flip_vertically_on_load(false);
        const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load_from_memory(png->data(), static_cast<int>(png->size()), &width, &height, &channels, 0),
            &stbi_image_free
        );
        assert(pixels && width == size && height == size && channels == 3);
        for (int i = 0; i < size * size; ++i)
        {
            const stbi_uc* pixel = pixels.get() + static_cast<size_t>(i) * 3;
            assert(pixel[0] == 255 && pixel[1] == roughness && pixel[2] == metallic);
        }
    }

    const Model::ImportedPbr& PbrOf(const Model::ImportedMaterial& material)
    {
        const auto* pbr = std::get_if<Model::ImportedPbr>(&material.Shading);
        assert(pbr);
        return *pbr;
    }

    std::vector<Model::ImportedMaterial> MaterialsOf(const Model::ImportedScene& scene)
    {
        std::vector<Model::ImportedMaterial> materials;
        for (const Model::ImportedNode& node : scene.Nodes)
        {
            for (const Model::ImportedMesh& mesh : node.Meshes)
            {
                materials.push_back(mesh.Material);
            }
        }
        return materials;
    }

    const Model::ImportedTexture& RecordOf(const Model::ImportedScene& scene, const CoreEngine::ITexture* texture)
    {
        const auto record = std::ranges::find(scene.Textures, texture, &Model::ImportedTexture::Texture);
        assert(record != scene.Textures.end());
        return *record;
    }

    CoreEngine::TextureColorSpace ColorSpaceOf(const CoreEngine::ITexture* texture)
    {
        const auto* configured = dynamic_cast<const ConfiguredTexture*>(texture);
        assert(configured);
        return configured->ColorSpace;
    }

    void SetMap(aiMaterial& material, aiTextureType type, const std::string& name)
    {
        const aiString path(name);
        material.AddProperty(&path, AI_MATKEY_TEXTURE(type, 0));
    }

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

    // aiScene chỉ có vật liệu và ảnh nhúng PNG: AssimpMaterialReader không xem gì khác.
    std::unique_ptr<aiScene> MakeScene(const std::vector<Bytes>& images, unsigned int materialCount)
    {
        auto scene = std::make_unique<aiScene>(); // giải phóng vật liệu và ảnh
        scene->mNumTextures = static_cast<unsigned int>(images.size());
        scene->mTextures = new aiTexture*[images.size()];
        for (size_t i = 0; i < images.size(); ++i)
        {
            auto* texture = new aiTexture;
            texture->mWidth = static_cast<unsigned int>(images[i].size());
            texture->mHeight = 0;
            texture->pcData = new aiTexel[images[i].size() / sizeof(aiTexel) + 1];
            std::memcpy(texture->pcData, images[i].data(), images[i].size());
            scene->mTextures[i] = texture;
        }
        scene->mNumMaterials = materialCount;
        scene->mMaterials = new aiMaterial*[materialCount];
        for (unsigned int i = 0; i < materialCount; ++i)
        {
            scene->mMaterials[i] = new aiMaterial;
        }
        return scene;
    }

    Model::ImportedMaterial ReadMaterial(Model::AssimpMaterialReader& reader, unsigned int index)
    {
        aiMesh mesh;
        mesh.mMaterialIndex = index;
        return reader.Read(mesh);
    }

    void TestSceneImportPbrDetection()
    {
        std::cout << "[RUN] Telling a metallic-roughness material from a Phong one...\n";
        const float factor = 0.0f;
        aiMaterial metallic;
        metallic.AddProperty(&factor, 1, AI_MATKEY_METALLIC_FACTOR);
        assert(Model::IsMetallicRoughness(metallic, false));

        aiMaterial roughness; // Assimp tự suy ra hệ số này từ ShininessExponent của FBX
        roughness.AddProperty(&factor, 1, AI_MATKEY_ROUGHNESS_FACTOR);
        assert(!Model::IsMetallicRoughness(roughness, true) && !Model::IsMetallicRoughness(roughness, false));

        aiMaterial metalness;
        SetMap(metalness, aiTextureType_METALNESS, "metal.png");
        assert(Model::IsMetallicRoughness(metalness, false) && Model::IsMetallicRoughness(metalness, true));

        aiMaterial roughnessMap;
        SetMap(roughnessMap, aiTextureType_DIFFUSE_ROUGHNESS, "rough.png");
        assert(Model::IsMetallicRoughness(roughnessMap, false));

        // Vật liệu Phong cũ của FBX: Assimp xếp map ReflectionFactor vào ô metalness.
        aiMaterial reflection;
        SetMap(reflection, aiTextureType_METALNESS, "shine.png");
        const aiString path("shine.png");
        reflection.AddProperty(&path, "$raw.ReflectionFactor|file", aiTextureType_UNKNOWN, 0);
        assert(!Model::IsMetallicRoughness(reflection, true));

        assert(!Model::IsMetallicRoughness(aiMaterial(), false) && !Model::IsMetallicRoughness(aiMaterial(), true));
        std::cout << "  -> PBR detection PASS!\n";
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

    void TestSceneImportPbrObj()
    {
        std::cout << "[RUN] Importing the metallic-roughness materials of an OBJ file...\n";
        const std::vector<std::string> names = {
            "factors", "rough", "metalmap", "roughmap", "samefile", "missing", "colored", "phong"};
        std::string obj = "mtllib pbr.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\n";
        for (const std::string& name : names)
        {
            obj += "usemtl " + name + "\nf 1/1 2/1 3/1\n";
        }
        const auto root = WriteModelFiles(
            "ip_pbr_obj",
            {{"pbr.obj", obj},
             {"pbr.mtl",
              "newmtl factors\nPm 0.25\nPr 0.5\nKd 0.5 0.5 0.5\nKe 1 0 0\n"
              "newmtl rough\nPr 0.5\n"
              "newmtl metalmap\nmap_Pm metal.png\n"
              "newmtl roughmap\nmap_Pr rough.png\n"
              "newmtl samefile\nmap_Pm orm.png\nmap_Pr orm.png\n"
              "newmtl missing\nmap_Pm nowhere.png\n"
              "newmtl colored\nPm 0.5\nmap_Kd color.png\nmap_Ke color.png\nmap_Ks color.png\n"
              "newmtl phong\nmap_Kd color.png\n"}}
        );
        WriteBytes(root / "metal.png", GrayPng(2, 200));
        WriteBytes(root / "rough.png", GrayPng(4, 50));
        WriteBytes(root / "orm.png", GrayPng(2, 100));
        WriteBytes(root / "color.png", GrayPng(2, 100));

        ExportResources resources;
        const auto scene =
            Model::AssimpSceneImporter(&resources).ImportScene((root / "pbr.obj").string().c_str(), 1000);
        assert(scene && scene->CountMeshes() == names.size());
        const std::vector<Model::ImportedMaterial> materials = MaterialsOf(*scene);

        const Model::ImportedPbr& factors = PbrOf(materials[0]);
        assert(FloatEqual(factors.Metallic, 0.25f) && FloatEqual(factors.Roughness, 0.5f));
        assert(materials[0].BaseColor == glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
        assert(factors.Emissive == glm::vec3(1, 0, 0) && factors.EmissiveStrength == 1.0f);
        assert(!factors.MetallicRoughnessTexture && !factors.OcclusionTexture);

        assert(std::holds_alternative<Model::ImportedPhong>(materials[1].Shading));

        const Model::ImportedPbr& metal = PbrOf(materials[2]);
        assert(metal.Metallic == 1.0f && metal.Roughness == 1.0f);
        CheckPacked(RecordOf(*scene, metal.MetallicRoughnessTexture).EmbeddedBytes, 2, 255, 200);
        assert(ColorSpaceOf(metal.MetallicRoughnessTexture) == CoreEngine::TextureColorSpace::Linear);

        const Model::ImportedPbr& rough = PbrOf(materials[3]);
        assert(rough.Metallic == 0.0f && rough.Roughness == 1.0f);
        CheckPacked(RecordOf(*scene, rough.MetallicRoughnessTexture).EmbeddedBytes, 4, 50, 255);

        const Model::ImportedPbr& same = PbrOf(materials[4]);
        assert(same.Metallic == 1.0f && same.Roughness == 1.0f);
        const Model::ImportedTexture& whole = RecordOf(*scene, same.MetallicRoughnessTexture);
        assert(whole.Source.ends_with("orm.png") && !whole.EmbeddedBytes);
        assert(ColorSpaceOf(whole.Texture) == CoreEngine::TextureColorSpace::Linear);

        const Model::ImportedPbr& missing = PbrOf(materials[5]);
        assert(missing.Metallic == 0.0f && !missing.MetallicRoughnessTexture);
        assert(HasWarning(*scene, "nowhere.png' can't be read"));

        const Model::ImportedPbr& colored = PbrOf(materials[6]);
        assert(ColorSpaceOf(materials[6].BaseColorTexture) == CoreEngine::TextureColorSpace::Srgb);
        assert(ColorSpaceOf(colored.EmissiveTexture) == CoreEngine::TextureColorSpace::Srgb);
        assert(colored.Emissive == glm::vec3(1.0f)); // có map mà màu đen
        assert(std::holds_alternative<Model::ImportedPhong>(materials[7].Shading));
        assert(ColorSpaceOf(materials[7].BaseColorTexture) == CoreEngine::TextureColorSpace::Linear);
        assert(materials[6].BaseColorTexture != materials[7].BaseColorTexture);
        assert(HasWarning(*scene, "material 'colored' has a specular map"));
        assert(scene->Warnings.size() == 2);
        std::filesystem::remove_all(root);
        std::cout << "  -> OBJ PBR materials PASS!\n";
    }

    // Một ảnh nhúng dùng cho cả màu (sRGB) và số (tuyến tính), ở cả vật liệu PBR và Phong; cường độ emissive của file
    // vẫn có tác dụng khi màu đen được thay bằng trắng.
    void TestSceneImportPbrEmbedded()
    {
        std::cout << "[RUN] Sharing an embedded image between color spaces and material kinds...\n";
        const auto scene = MakeScene({GrayPng(2, 128)}, 2);
        const float metallic = 0.5f, intensity = 3.0f;
        const aiColor3D black(0.0f, 0.0f, 0.0f);
        for (unsigned int i = 0; i < 2; ++i)
        {
            aiMaterial& material = *scene->mMaterials[i];
            material.AddProperty(&black, 1, AI_MATKEY_COLOR_EMISSIVE);
            material.AddProperty(&intensity, 1, AI_MATKEY_EMISSIVE_INTENSITY);
            SetMap(material, aiTextureType_DIFFUSE, "*0");
            SetMap(material, aiTextureType_EMISSIVE, "*0");
        }
        scene->mMaterials[0]->AddProperty(&metallic, 1, AI_MATKEY_METALLIC_FACTOR);
        SetMap(*scene->mMaterials[0], aiTextureType_AMBIENT_OCCLUSION, "*0");

        ExportResources resources;
        Model::ImportedScene result;
        Model::AssimpMaterialReader reader(&resources, *scene, "", result);
        const Model::ImportedMaterial first = ReadMaterial(reader, 0);
        const Model::ImportedMaterial second = ReadMaterial(reader, 1);

        const Model::ImportedPbr& pbr = PbrOf(first);
        assert(pbr.Emissive == glm::vec3(1.0f) && pbr.EmissiveStrength == 3.0f);
        assert(ColorSpaceOf(first.BaseColorTexture) == CoreEngine::TextureColorSpace::Srgb);
        assert(ColorSpaceOf(pbr.EmissiveTexture) == CoreEngine::TextureColorSpace::Srgb);
        assert(ColorSpaceOf(pbr.OcclusionTexture) == CoreEngine::TextureColorSpace::Linear);

        const auto* phong = std::get_if<Model::ImportedPhong>(&second.Shading);
        assert(phong && phong->Emissive == glm::vec3(3.0f));
        assert(ColorSpaceOf(second.BaseColorTexture) == CoreEngine::TextureColorSpace::Linear);
        assert(first.BaseColorTexture != second.BaseColorTexture);
        assert(result.Textures.size() == 2 && result.Warnings.empty());
        std::cout << "  -> Embedded image in two color spaces PASS!\n";
    }

    void TestMetallicRoughnessPack()
    {
        std::cout << "[RUN] Packing a metallic and a roughness map...\n";
        const Bytes metallic = GrayPng(2, 200), roughness = GrayPng(4, 50);
        const Bytes noise = {'n', 'o', 't', ' ', 'a', 'n', ' ', 'i', 'm', 'a', 'g', 'e'};
        CheckPacked(Model::MetallicRoughnessPacker::Pack(&metallic, &roughness), 4, 50, 200);
        CheckPacked(Model::MetallicRoughnessPacker::Pack(nullptr, &roughness), 4, 50, 255);
        CheckPacked(Model::MetallicRoughnessPacker::Pack(&metallic, nullptr), 2, 255, 200);
        assert(!Model::MetallicRoughnessPacker::Pack(&noise, &roughness));
        assert(!Model::MetallicRoughnessPacker::Pack(&metallic, &noise));
        std::cout << "  -> Packing PASS!\n";
    }

    // Ảnh ghép rộng bằng ảnh rộng hơn và cao bằng ảnh cao hơn: hai ảnh nhỏ có thể cho một ảnh khổng lồ. Quá 16384 mỗi
    // chiều thì không ghép, vật liệu giữ hệ số của file.
    void TestSceneImportPbrPackTooLarge()
    {
        std::cout << "[RUN] Refusing a packed image that is too large...\n";
        constexpr int TooLong = 16385;
        const Bytes wide = GrayPng(TooLong, 1, 200), tall = GrayPng(1, TooLong, 50);
        assert(!Model::MetallicRoughnessPacker::Pack(&wide, &tall));
        assert(!Model::MetallicRoughnessPacker::Pack(&wide, nullptr));
        assert(!Model::MetallicRoughnessPacker::Pack(nullptr, &tall));

        // Cả hai map, rồi chỉ một map quá dài: ảnh đọc được nên lời cảnh báo không nói là không đọc được.
        for (const bool hasBoth : {true, false})
        {
            const auto scene = MakeScene({wide, tall}, 1);
            aiMaterial& source = *scene->mMaterials[0];
            const aiString name("huge");
            source.AddProperty(&name, AI_MATKEY_NAME);
            const float metallic = 0.3f, roughness = 0.6f;
            source.AddProperty(&metallic, 1, AI_MATKEY_METALLIC_FACTOR);
            source.AddProperty(&roughness, 1, AI_MATKEY_ROUGHNESS_FACTOR);
            SetMap(source, aiTextureType_METALNESS, "*0");
            if (hasBoth)
            {
                SetMap(source, aiTextureType_DIFFUSE_ROUGHNESS, "*1");
            }
            ExportResources resources;
            Model::ImportedScene result;
            Model::AssimpMaterialReader reader(&resources, *scene, "", result);
            const Model::ImportedMaterial material = ReadMaterial(reader, 0);
            const Model::ImportedPbr& pbr = PbrOf(material);
            assert(!pbr.MetallicRoughnessTexture && result.Textures.empty());
            assert(pbr.Metallic == metallic && pbr.Roughness == roughness);
            assert(result.Warnings.size() == 1);
            assert(HasWarning(result, "material 'huge': its metallic and roughness maps can't be combined"));
        }
        std::cout << "  -> Too large packed image PASS!\n";
    }

    // Ảnh ghép không có file nào: export phải lấy được nó từ ImportedScene::Textures.
    void TestSceneImportPbrPackedExport()
    {
        std::cout << "[RUN] Exporting a packed metallic-roughness image to glTF...\n";
        const auto root = WriteModelFiles(
            "ip_pbr_export",
            {{"two.obj",
              "mtllib two.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\n"
              "o first\nusemtl paint\nf 1/1 2/1 3/1\no second\nusemtl paint\nf 1/1 2/1 3/1\n"},
             {"two.mtl", "newmtl paint\nmap_Pm metal.png\nmap_Pr rough.png\n"}}
        );
        WriteBytes(root / "metal.png", GrayPng(2, 200));
        WriteBytes(root / "rough.png", GrayPng(4, 50));
        {
            ExportResources resources;
            const auto scene =
                Model::AssimpSceneImporter(&resources).ImportScene((root / "two.obj").string().c_str(), 1000);
            assert(scene && scene->CountMeshes() == 2 && scene->Warnings.empty());
            // Hai mesh cùng vật liệu: một ảnh ghép, và hai map không được nạp riêng.
            assert(scene->Textures.size() == 1);
            assert(scene->Textures[0].Source.find("metallic roughness") != std::string::npos);
            CheckPacked(scene->Textures[0].EmbeddedBytes, 4, 50, 200);
            for (const Model::ImportedMaterial& material : MaterialsOf(*scene))
            {
                assert(PbrOf(material).MetallicRoughnessTexture == scene->Textures[0].Texture);
            }

            const Unique<CoreEngine::Node> tree = CoreEngine::Node::Create("Scene");
            assert(Model::ModelNodeBuilder::Build(*scene, *tree, "model"));
            const Model::ImportedScene read = Model::NodeTreeReader::Read(
                *tree, [&](const CoreEngine::ITexture* wanted) { return RecordOf(*scene, wanted); }
            );
            const std::string file = (root / "two.glb").string();
            const bool isWritten = Model::GltfSceneExporter().ExportScene(read, file.c_str());
            assert(isWritten);
            const auto again = FileSceneImporter(&resources).ImportScene(file.c_str(), 1000);
            assert(again && again->CountMeshes() == 2);
            for (const Model::ImportedMaterial& material : MaterialsOf(*again))
            {
                assert(PbrOf(material).MetallicRoughnessTexture);
            }
        }
        CoreEngine::ECS::Shutdown();
        std::filesystem::remove_all(root);

        // Hai map là ảnh nhúng trong file model (FBX).
        const auto embedded = MakeScene({GrayPng(2, 200), GrayPng(4, 50)}, 1);
        SetMap(*embedded->mMaterials[0], aiTextureType_METALNESS, "*0");
        SetMap(*embedded->mMaterials[0], aiTextureType_DIFFUSE_ROUGHNESS, "*1");
        ExportResources resources;
        Model::ImportedScene result;
        Model::AssimpMaterialReader reader(&resources, *embedded, "", result);
        const Model::ImportedMaterial material = ReadMaterial(reader, 0);
        assert(result.Warnings.empty() && result.Textures.size() == 1);
        assert(result.Textures[0].Texture == PbrOf(material).MetallicRoughnessTexture);
        assert(result.Textures[0].Source.find("metallic roughness") != std::string::npos);
        CheckPacked(result.Textures[0].EmbeddedBytes, 4, 50, 200);
        std::cout << "  -> Packed image export PASS!\n";
    }
}

std::vector<TestCase> GetAssimpPbrTests()
{
    return {
        {"SceneImportPbrDetection", TestSceneImportPbrDetection},
        {"SceneImportPbrFbx", TestSceneImportPbrFbx},
        {"SceneImportPbrFbxMaya", TestSceneImportPbrFbxMaya},
        {"SceneImportPbrFbxSwitches", TestSceneImportPbrFbxSwitches},
        {"SceneImportPbrObj", TestSceneImportPbrObj},
        {"SceneImportPbrEmbedded", TestSceneImportPbrEmbedded},
        {"MetallicRoughnessPack", TestMetallicRoughnessPack},
        {"SceneImportPbrPackTooLarge", TestSceneImportPbrPackTooLarge},
        {"SceneImportPbrPackedExport", TestSceneImportPbrPackedExport},
    };
}
