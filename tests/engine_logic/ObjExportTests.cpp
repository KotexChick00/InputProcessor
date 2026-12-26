#include "TestHelpers.hpp"
#include "TestResources.hpp"
#include "EngineLogicTests.hpp"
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

namespace
{
    std::filesystem::path EmptyFolder(const std::filesystem::path& name)
    {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / name;
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        return folder;
    }

    // Một node mang một mesh là tam giác (0,0,0) (1,0,0) (0,1,0).
    Model::ImportedScene ObjTriangle(const std::string& name = "triangle")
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
    Model::ImportedScene FullObjTriangle(const std::string& name = "triangle")
    {
        Model::ImportedScene scene = ObjTriangle(name);
        Model::ImportedMesh& mesh = scene.Nodes[0].Meshes[0];
        mesh.Data.Normals.assign(3, {0, 0, 1});
        mesh.Data.TextureCoordinates = {{0.25f, 0.75f}, {1, 0}, {0, 1}};
        mesh.Data.Colors = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
        mesh.HasVertexColors = true;
        return scene;
    }

    std::unique_ptr<Model::ImportedScene> ReadObj(const std::filesystem::path& file, ExportResources& resources)
    {
        return Model::ObjSceneImporter(&resources).ImportScene(ToUtf8(file).c_str(), 1000);
    }

    // Ghi scene ra folder/model.obj.
    std::filesystem::path ExportObj(const Model::ImportedScene& scene, const std::filesystem::path& folder)
    {
        const std::filesystem::path file = folder / "model.obj";
        const bool isWritten = Model::ObjSceneExporter().ExportScene(scene, ToUtf8(file).c_str());
        assert(isWritten);
        return file;
    }

    // Ghi rồi đọc lại. Ảnh của cảnh đọc lại còn nằm trong thư mục tạm cho tới lần gọi sau.
    std::unique_ptr<Model::ImportedScene> RoundTrip(const Model::ImportedScene& scene, ExportResources& resources)
    {
        auto read = ReadObj(ExportObj(scene, EmptyFolder("ip_obj_export")), resources);
        assert(read);
        return read;
    }

    const Model::ImportedMesh& MeshOf(const Model::ImportedScene& scene, const std::string& node)
    {
        const Model::ImportedNode& found = scene.Nodes[static_cast<size_t>(IndexOf(scene, node))];
        assert(found.Meshes.size() == 1);
        return found.Meshes[0];
    }

    // Vị trí ba góc của tam giác thứ triangle.
    std::array<glm::vec3, 3> Corners(const CoreEngine::MeshData& data, size_t triangle = 0)
    {
        return {data.Positions.at(data.Indices.at(3 * triangle)),
                data.Positions.at(data.Indices.at(3 * triangle + 1)),
                data.Positions.at(data.Indices.at(3 * triangle + 2))};
    }

    bool ColorEquals(const CoreEngine::ColorRGBA& color, const glm::vec3& expected)
    {
        return Vec3Equal({color.Red, color.Green, color.Blue}, expected);
    }

    // PNG RGB 2 x 2, mọi điểm ảnh cùng màu.
    std::vector<unsigned char> ColorPng(unsigned char red, unsigned char green, unsigned char blue)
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

    // Điểm ảnh đầu của ảnh, đọc thành RGB.
    std::array<int, 3> FirstPixel(const std::string& bytes)
    {
        int width = 0, height = 0, channels = 0;
        stbi_uc* pixels = stbi_load_from_memory(
            reinterpret_cast<const stbi_uc*>(bytes.data()),
            static_cast<int>(bytes.size()),
            &width,
            &height,
            &channels,
            3
        );
        assert(pixels);
        const std::array<int, 3> pixel{pixels[0], pixels[1], pixels[2]};
        stbi_image_free(pixels);
        return pixel;
    }

    // Thêm ảnh nhúng vào cảnh.
    void Embed(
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

    void WriteBytes(const std::filesystem::path& file, const std::vector<unsigned char>& bytes)
    {
        std::filesystem::create_directories(file.parent_path());
        std::ofstream stream(file, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        assert(stream);
    }

    std::string Text(const std::vector<unsigned char>& bytes)
    {
        return {bytes.begin(), bytes.end()};
    }

    size_t CountText(const std::string& text, const std::string& part)
    {
        size_t count = 0;
        for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size()))
        {
            ++count;
        }
        return count;
    }
}

static void TestObjExportRoundTrip()
{
    assert(Model::SceneExporterFactory::GetSpec("a.OBJ") == Model::SceneExporterSpec::Obj);
    assert(!Model::SceneExporterFactory::Create(Model::SceneExporterSpec::Obj)->HoldsScene());

    // Hai node "a" và một node tên rỗng; một mesh có UV, normal, màu; một mesh không có gì.
    Model::ImportedScene scene = FullObjTriangle("a");
    Model::ImportedNode bare = ObjTriangle("a").Nodes[0];
    bare.Position = {0, 0, 2};
    scene.Nodes.push_back(bare);
    Model::ImportedNode unnamed = ObjTriangle("").Nodes[0];
    unnamed.Position = {0, 0, 4};
    scene.Nodes.push_back(unnamed);

    const std::filesystem::path folder = EmptyFolder("ip_obj_export");
    const std::filesystem::path file = ExportObj(scene, folder);
    assert(ReadFileBytes(file).starts_with("# InputProcessor OBJ, unit: m, up: Y\nmtllib model.mtl\n"));
    assert(!std::filesystem::exists(folder / "model_textures"));

    ExportResources resources;
    const auto back = ReadObj(file, resources);
    assert(back && back->Warnings.empty());
    assert(IndexOf(*back, "a") > 0 && IndexOf(*back, "a.001") > 0 && IndexOf(*back, "object") > 0);

    const CoreEngine::MeshData& source = scene.Nodes[0].Meshes[0].Data;
    const Model::ImportedMesh& full = MeshOf(*back, "a");
    assert(full.HasVertexColors && full.Data.Positions.size() == 3);
    for (size_t i = 0; i < 3; ++i)
    {
        assert(Vec3Equal(full.Data.Positions[i], source.Positions[i]));
        assert(Vec3Equal(full.Data.Normals[i], source.Normals[i]));
        assert(full.Data.TextureCoordinates[i] == source.TextureCoordinates[i]);
        assert(ColorEquals(full.Data.Colors[i], {source.Colors[i].Red, source.Colors[i].Green, source.Colors[i].Blue}));
    }
    // Mesh không có màu thành trắng, không UV.
    const Model::ImportedMesh& plain = MeshOf(*back, "a.001");
    assert(plain.Data.TextureCoordinates.empty());
    assert(Vec3Equal(plain.Data.Positions[0], {0, 0, 2}));
    for (const CoreEngine::ColorRGBA& color : plain.Data.Colors)
    {
        assert(ColorEquals(color, {1, 1, 1}));
    }
    assert(Vec3Equal(MeshOf(*back, "object").Data.Positions[0], {0, 0, 4}));

    // Node cha có transform và scale âm: vị trí theo tọa độ cảnh, chiều mặt khớp normal.
    Model::ImportedScene nested = FullObjTriangle("child");
    nested.Nodes.insert(nested.Nodes.begin(), Model::ImportedNode{});
    nested.Nodes[0].Position = {10, 0, 0};
    nested.Nodes[0].Scale = {-1, 1, 1};
    nested.Nodes[1].Parent = 0;
    const auto moved = RoundTrip(nested, resources);
    const CoreEngine::MeshData& mirrored = MeshOf(*moved, "child").Data;
    const auto corners = Corners(mirrored);
    assert(Vec3Equal(corners[0], {10, 0, 0}));
    const glm::vec3 winding = glm::normalize(glm::cross(corners[1] - corners[0], corners[2] - corners[0]));
    assert(Vec3Equal(winding, {0, 0, 1}) && Vec3Equal(mirrored.Normals.at(0), {0, 0, 1}));

    // Mesh skin ghi ở tư thế các khớp.
    Model::ImportedScene skinned = FullObjTriangle("skinned");
    skinned.Nodes[0].Position = {100, 0, 0};
    Model::ImportedNode& joint = skinned.Nodes.emplace_back();
    joint.Rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(1, 0, 0));
    skinned.Skins.push_back({"skin", {1}, {glm::mat4(1.0f)}});
    Model::ImportedMesh& mesh = skinned.Nodes[0].Meshes[0];
    mesh.Skin = 0;
    mesh.Data.JointIndices.assign(3, glm::vec4(0.0f));
    mesh.Data.JointWeights.assign(3, glm::vec4(1.0f, 0.0f, 0.0f, 0.0f));
    const auto posed = RoundTrip(skinned, resources);
    assert(Vec3Equal(MeshOf(*posed, "skinned").Data.Positions.at(2), {0, 0, 1}));
    assert(Vec3Equal(MeshOf(*posed, "skinned").Data.Normals.at(2), {0, -1, 0}));
    std::cout << "  -> OBJ export round trip PASS!\n";
}

static void TestObjExportNames()
{
    // Tên mà file OBJ, MTL đọc lại đúng như đã ghi.
    const std::vector<std::pair<std::string, std::string>> names = {
        {"two\nlines", "two_lines"},
        {"a #1", "a _1"},
        {"a_ _1", "a_ _1"},
        {"a_ #1", "a_ _1.001"},
        {"#first", "_first"},
        {"end\\", "end_"},
        {"  padded\t", "padded_"},
        {"  ", "object"},
        {"-o", "-o"},
        {"c#", "c#"},
    };
    Model::ImportedScene scene;
    for (const auto& [name, expected] : names)
    {
        Model::ImportedNode node = ObjTriangle(name).Nodes[0];
        node.Meshes[0].Name = name;
        node.Meshes[0].Material.BaseColor.r = static_cast<float>(scene.Nodes.size()) / 16.0f;
        scene.Nodes.push_back(node);
    }
    ExportResources resources;
    const auto back = RoundTrip(scene, resources);
    assert(back->Warnings.empty() && back->Nodes.size() == names.size() + 1);
    for (size_t i = 0; i < names.size(); ++i)
    {
        assert(back->Nodes[i + 1].Name == names[i].second);
        const Model::ImportedMesh& mesh = back->Nodes[i + 1].Meshes.at(0);
        assert(mesh.Name == (names[i].second == "object" ? "material_8" : names[i].second));
        assert(FloatEqual(mesh.Material.BaseColor.r, static_cast<float>(i) / 16.0f));
    }

    // Tên file .mtl, thư mục ảnh và ảnh: "#" sau khoảng trắng và "-" đứng đầu được thay.
    TestTexture texture;
    Model::ImportedScene textured = FullObjTriangle();
    textured.Nodes[0].Meshes[0].Material.BaseColorTexture = &texture;
    Embed(textured, texture, "-clamp #2", ColorPng(10, 20, 30));
    for (const auto& [stem, written] :
         std::vector<std::pair<std::string, std::string>>{{"-s #1", "_s _1"}, {"#top", "_top"}, {" lead", "lead"}})
    {
        const std::filesystem::path folder = EmptyFolder("ip_obj_export_names");
        const std::filesystem::path file = folder / (stem + ".obj");
        const bool isWritten = Model::ObjSceneExporter().ExportScene(textured, ToUtf8(file).c_str());
        assert(isWritten);
        assert(std::filesystem::exists(folder / (written + ".mtl")));
        assert(std::filesystem::exists(folder / (written + "_textures") / "_clamp _2.png"));
        const auto read = ReadObj(file, resources);
        assert(read && read->Warnings.empty());
        assert(MeshOf(*read, "triangle").Material.BaseColorTexture);
    }
    std::cout << "  -> OBJ export names PASS!\n";
}

static void TestObjExportMaterials()
{
    ExportResources resources;
    {
        // Phong đủ trường, sampler kẹp mép.
        std::array<TestTexture, 4> textures;
        Model::ImportedScene scene = FullObjTriangle();
        Model::ImportedMaterial& material = scene.Nodes[0].Meshes[0].Material;
        material.BaseColor = {0.5f, 0.25f, 1.0f, 0.4f};
        material.Alpha = Model::AlphaMode::Blend;
        material.BaseColorTexture = &textures[0];
        material.NormalTexture = &textures[1];
        material.NormalScale = 2.0f;
        Model::ImportedPhong phong;
        phong.Specular = {0.1f, 0.2f, 0.3f};
        phong.Shininess = 64.0f;
        phong.SpecularTexture = &textures[2];
        phong.Emissive = {0.25f, 0.5f, 0.75f};
        phong.EmissiveTexture = &textures[3];
        material.Shading = phong;
        CoreEngine::TextureConfiguration clamped;
        clamped.WrapSMethod = clamped.WrapTMethod = CoreEngine::WrapMethod::ClampToEdge;
        Embed(scene, textures[0], "color", ColorPng(1, 2, 3), clamped);
        Embed(scene, textures[1], "normal", ColorPng(128, 128, 255));
        Embed(scene, textures[2], "specular", ColorPng(4, 5, 6));
        Embed(scene, textures[3], "emissive", ColorPng(7, 8, 9));

        const auto back = RoundTrip(scene, resources);
        assert(back->Warnings.empty());
        const Model::ImportedMaterial& read = MeshOf(*back, "triangle").Material;
        assert(read.BaseColor == material.BaseColor && read.Alpha == Model::AlphaMode::Blend);
        assert(read.NormalScale == 2.0f);
        const auto& readPhong = std::get<Model::ImportedPhong>(read.Shading);
        assert(readPhong.Specular == phong.Specular && readPhong.Shininess == 64.0f);
        assert(readPhong.Emissive == phong.Emissive);
        assert(ImageBytesOf(*back, read.BaseColorTexture) == Text(*scene.Textures[0].EmbeddedBytes));
        assert(ImageBytesOf(*back, read.NormalTexture) == Text(*scene.Textures[1].EmbeddedBytes));
        assert(ImageBytesOf(*back, readPhong.SpecularTexture) == Text(*scene.Textures[2].EmbeddedBytes));
        assert(ImageBytesOf(*back, readPhong.EmissiveTexture) == Text(*scene.Textures[3].EmbeddedBytes));
        const auto& applied = static_cast<const ConfiguredTexture*>(read.BaseColorTexture)->Applied;
        assert(applied.WrapSMethod == CoreEngine::WrapMethod::ClampToEdge);
        assert(applied.WrapTMethod == CoreEngine::WrapMethod::ClampToEdge);
        const auto& repeated = static_cast<const ConfiguredTexture*>(read.NormalTexture)->Applied;
        assert(repeated.WrapSMethod == CoreEngine::TextureConfiguration().WrapSMethod);
    }
    std::cout << "  -> OBJ export Phong material PASS!\n";
}

static void TestObjExportMaterialsPbrMaps()
{
    ExportResources resources;
    // PBR: map thay cho hệ số, nên hệ số được nhân sẵn vào ảnh. Với 0.5, hai ảnh xám giống nhau và chỉ được ghi một.
    for (const auto& [metallic, blue] : {std::pair{0.5f, 100}, std::pair{0.25f, 50}})
    {
        TestTexture packed;
        Model::ImportedScene scene = FullObjTriangle();
        Model::ImportedPbr pbr;
        pbr.Metallic = metallic;
        pbr.MetallicRoughnessTexture = &packed;
        scene.Nodes[0].Meshes[0].Material.Shading = pbr;
        Embed(scene, packed, "packed", ColorPng(255, 100, 200));
        const std::filesystem::path folder = EmptyFolder("ip_obj_export");
        const auto back = ReadObj(ExportObj(scene, folder), resources);
        assert(back && back->Warnings.empty());
        const auto& read = std::get<Model::ImportedPbr>(MeshOf(*back, "triangle").Material.Shading);
        assert(read.Metallic == 1.0f && read.Roughness == 1.0f);
        const std::array<int, 3> pixel = FirstPixel(ImageBytesOf(*back, read.MetallicRoughnessTexture));
        assert(pixel[1] == 100 && pixel[2] == blue);

        // Tên file của một map trong .mtl.
        const std::string mtl = ReadFileBytes(folder / "model.mtl");
        const auto fileOf = [&](const std::string& keyword) {
            const size_t line = mtl.find("\n" + keyword + " ");
            assert(line != std::string::npos);
            const size_t first = line + keyword.size() + 2;
            return mtl.substr(first, mtl.find('\n', first) - first);
        };
        const std::string metallicFile = fileOf("map_Pm"), roughnessFile = fileOf("map_Pr");
        assert((metallicFile != roughnessFile) == (blue != 100));
        assert(FirstPixel(ReadFileBytes(folder / metallicFile))[0] == blue);
        assert(FirstPixel(ReadFileBytes(folder / roughnessFile))[0] == 100);
    }
    std::cout << "  -> OBJ export PBR maps PASS!\n";
}

static void TestObjExportMaterialsPbrFactors()
{
    ExportResources resources;
    {
        // Emissive quá 1; vẫn là PBR khi Metallic 0 và không map; màu đỉnh được mã hóa rồi giải mã.
        Model::ImportedScene scene = FullObjTriangle();
        Model::ImportedMesh& mesh = scene.Nodes[0].Meshes[0];
        mesh.Data.Colors = {{0.5f, 0.25f, 0.125f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
        mesh.Material.BaseColor = {0.5f, 0.5f, 0.5f, 1.0f};
        Model::ImportedPbr pbr;
        pbr.Metallic = 0.0f;
        pbr.Roughness = 0.25f;
        pbr.Emissive = {1.0f, 0.5f, 0.0f};
        pbr.EmissiveStrength = 2.0f;
        mesh.Material.Shading = pbr;
        const std::filesystem::path folder = EmptyFolder("ip_obj_export");
        const std::filesystem::path file = ExportObj(scene, folder);
        assert(ReadFileBytes(file).find("v 0 0 0 0.7297") != std::string::npos);
        const auto back = ReadObj(file, resources);
        assert(back && back->Warnings.empty());
        const Model::ImportedMesh& readMesh = MeshOf(*back, "triangle");
        assert(readMesh.Material.BaseColor == mesh.Material.BaseColor);
        const auto& read = std::get<Model::ImportedPbr>(readMesh.Material.Shading);
        assert(read.Metallic == 0.0f && read.Roughness == 0.25f);
        assert(Vec3Equal(read.Emissive, {2.0f, 1.0f, 0.0f}));
        assert(ColorEquals(readMesh.Data.Colors.at(0), {0.5f, 0.25f, 0.125f}));
    }
    std::cout << "  -> OBJ export PBR factors PASS!\n";
}

static void TestObjExportMaterialsPbrTextures()
{
    ExportResources resources;
    {
        // PBR: map màu nền, normal và emissive; ảnh màu được đọc lại là sRGB.
        std::array<TestTexture, 3> textures;
        Model::ImportedScene scene = FullObjTriangle();
        Model::ImportedMaterial& material = scene.Nodes[0].Meshes[0].Material;
        material.BaseColorTexture = &textures[0];
        material.NormalTexture = &textures[1];
        material.NormalScale = 0.5f;
        Model::ImportedPbr pbr;
        pbr.Emissive = {1.0f, 1.0f, 1.0f};
        pbr.EmissiveTexture = &textures[2];
        material.Shading = pbr;
        Embed(scene, textures[0], "color", ColorPng(1, 2, 3));
        Embed(scene, textures[1], "normal", ColorPng(128, 128, 255));
        Embed(scene, textures[2], "emissive", ColorPng(7, 8, 9));

        const auto back = RoundTrip(scene, resources);
        assert(back->Warnings.empty());
        const Model::ImportedMaterial& read = MeshOf(*back, "triangle").Material;
        const auto& readPbr = std::get<Model::ImportedPbr>(read.Shading);
        assert(read.NormalScale == 0.5f);
        assert(ImageBytesOf(*back, read.BaseColorTexture) == Text(*scene.Textures[0].EmbeddedBytes));
        assert(ImageBytesOf(*back, read.NormalTexture) == Text(*scene.Textures[1].EmbeddedBytes));
        assert(ImageBytesOf(*back, readPbr.EmissiveTexture) == Text(*scene.Textures[2].EmbeddedBytes));
        const auto colorSpaceOf = [](const CoreEngine::ITexture* texture) {
            return static_cast<const ConfiguredTexture*>(texture)->ColorSpace;
        };
        assert(colorSpaceOf(read.BaseColorTexture) == CoreEngine::TextureColorSpace::Srgb);
        assert(colorSpaceOf(readPbr.EmissiveTexture) == CoreEngine::TextureColorSpace::Srgb);
        assert(colorSpaceOf(read.NormalTexture) == CoreEngine::TextureColorSpace::Linear);
    }
    std::cout << "  -> OBJ export PBR textures PASS!\n";
}

static void TestObjExportMaterialsShared()
{
    ExportResources resources;
    {
        // Vật liệu giống hệt ghi một lần; chỉ khác ảnh thì ghi hai.
        std::array<TestTexture, 2> textures;
        Model::ImportedScene scene = FullObjTriangle("one");
        scene.Nodes.push_back(FullObjTriangle("two").Nodes[0]);
        const std::filesystem::path folder = EmptyFolder("ip_obj_export");
        ExportObj(scene, folder);
        assert(CountText(ReadFileBytes(folder / "model.mtl"), "newmtl ") == 1);

        scene.Nodes[0].Meshes[0].Material.BaseColorTexture = &textures[0];
        scene.Nodes[1].Meshes[0].Material.BaseColorTexture = &textures[1];
        Embed(scene, textures[0], "one", ColorPng(1, 1, 1));
        Embed(scene, textures[1], "two", ColorPng(2, 2, 2));
        ExportObj(scene, folder);
        const std::string mtl = ReadFileBytes(folder / "model.mtl");
        assert(CountText(mtl, "newmtl ") == 2);
        // Tên mesh trùng được thêm số.
        assert(mtl.find("newmtl shape\n") != std::string::npos);
        assert(mtl.find("newmtl shape.001\n") != std::string::npos);
        const auto back = ReadObj(folder / "model.obj", resources);
        assert(back && MeshOf(*back, "one").Material.BaseColorTexture);
        assert(MeshOf(*back, "one").Material.BaseColorTexture != MeshOf(*back, "two").Material.BaseColorTexture);
    }
    std::cout << "  -> OBJ export shared materials PASS!\n";
}

static void TestObjExportMaterialsUnnamedMesh()
{
    ExportResources resources;
    {
        // Mesh không tên thì "material_N", không trùng với mesh mang đúng tên đó.
        Model::ImportedScene scene = ObjTriangle("named");
        scene.Nodes[0].Meshes[0].Name = "material_2";
        scene.Nodes.push_back(ObjTriangle("unnamed").Nodes[0]);
        scene.Nodes[1].Meshes[0].Name = "";
        scene.Nodes[1].Meshes[0].Material.BaseColor = {1, 0, 0, 1};
        const auto back = RoundTrip(scene, resources);
        assert(MeshOf(*back, "named").Name == "material_2");
        assert(MeshOf(*back, "unnamed").Name == "material_2.001");
    }
    std::cout << "  -> OBJ export unnamed mesh PASS!\n";
}

static void TestObjExportMaterialsImageNames()
{
    ExportResources resources;
    {
        // Hai ảnh khác nhau cùng tên file ra hai file; xuất đè lên chính thư mục mà cảnh đang đọc ảnh.
        const std::filesystem::path folder = EmptyFolder("ip_obj_export_images");
        const std::filesystem::path used = folder / "model_textures" / "wood.png";
        const std::filesystem::path other = folder / "other" / "wood.png";
        const std::vector<unsigned char> usedBytes = ColorPng(10, 10, 10), otherBytes = ColorPng(20, 20, 20);
        WriteBytes(used, usedBytes);
        WriteBytes(other, otherBytes);
        std::array<TestTexture, 2> textures;
        Model::ImportedScene scene = FullObjTriangle("other");
        scene.Nodes.push_back(FullObjTriangle("used").Nodes[0]);
        scene.Nodes[0].Meshes[0].Material.BaseColorTexture = &textures[0];
        scene.Nodes[1].Meshes[0].Material.BaseColorTexture = &textures[1];
        scene.Textures.push_back({&textures[0], ToUtf8(other), nullptr, {}});
        scene.Textures.push_back({&textures[1], ToUtf8(used), nullptr, {}});
        const auto back = ReadObj(ExportObj(scene, folder), resources);
        assert(back);
        assert(ReadFileBytes(used) == Text(usedBytes));
        assert(ImageBytesOf(*back, MeshOf(*back, "other").Material.BaseColorTexture) == Text(otherBytes));
        assert(ImageBytesOf(*back, MeshOf(*back, "used").Material.BaseColorTexture) == Text(usedBytes));
        // Ảnh đang đọc từ thư mục giữ tên của nó, dù ảnh kia xin tên đó trước.
        assert(SourceOf(*back, MeshOf(*back, "used").Material.BaseColorTexture).ends_with("model_textures/wood.png"));
        assert(
            std::distance(
                std::filesystem::directory_iterator(used.parent_path()), std::filesystem::directory_iterator()
            ) == 2
        );
        std::filesystem::remove_all(folder);
    }
    std::cout << "  -> OBJ export materials PASS!\n";
}

static void TestObjExportRefused()
{
    const std::filesystem::path folder = EmptyFolder("ip_obj_export_refused");
    const std::filesystem::path file = folder / "model.obj";
    std::ofstream(file, std::ios::binary) << "old obj";
    std::ofstream(folder / "model.mtl", std::ios::binary) << "old mtl";
    const auto isRefused = [&](const Model::ImportedScene& scene, const std::filesystem::path& target) {
        return !Model::ObjSceneExporter().ExportScene(scene, ToUtf8(target).c_str());
    };

    assert(isRefused(Model::ImportedScene{}, file));
    Model::ImportedScene hidden = ObjTriangle();
    hidden.Nodes[0].IsVisible = false;
    assert(isRefused(hidden, file));
    Model::ImportedScene infinite = ObjTriangle();
    infinite.Nodes[0].Meshes[0].Data.Positions[1].x = std::numeric_limits<float>::infinity();
    assert(isRefused(infinite, file));
    Model::ImportedScene stray = ObjTriangle();
    stray.Nodes[0].Meshes[0].Data.Positions.emplace_back(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f);
    assert(isRefused(stray, file));
    Model::ImportedScene badCoordinate = FullObjTriangle();
    badCoordinate.Nodes[0].Meshes[0].Data.TextureCoordinates[0].x = std::numeric_limits<float>::quiet_NaN();
    assert(isRefused(badCoordinate, file));
    Model::ImportedScene badColor = ObjTriangle();
    badColor.Nodes[0].Meshes[0].Material.BaseColor.g = std::numeric_limits<float>::infinity();
    assert(isRefused(badColor, file));
    Model::ImportedScene outOfRange = ObjTriangle();
    outOfRange.Nodes[0].Meshes[0].Data.Indices = {0, 1, 3};
    assert(isRefused(outOfRange, file));

    TestTexture texture;
    Model::ImportedScene unknown = ObjTriangle();
    unknown.Nodes[0].Meshes[0].Material.BaseColorTexture = &texture;
    assert(isRefused(unknown, file)); // texture không biết nguồn
    Model::ImportedScene missing = unknown;
    missing.Textures.push_back({&texture, ToUtf8(folder / "missing.png"), nullptr, {}});
    assert(isRefused(missing, file));
    Model::ImportedScene broken = ObjTriangle();
    Model::ImportedPbr pbr;
    pbr.MetallicRoughnessTexture = &texture;
    broken.Nodes[0].Meshes[0].Material.Shading = pbr;
    Embed(broken, texture, "broken", {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n', 1, 2, 3});
    assert(isRefused(broken, file));

    // Đích là thư mục: ảnh và .mtl đã ghi tạm phải được dọn.
    Model::ImportedScene textured = ObjTriangle();
    textured.Nodes[0].Meshes[0].Material.BaseColorTexture = &texture;
    Embed(textured, texture, "image", ColorPng(1, 2, 3));
    std::filesystem::create_directory(folder / "taken.obj");
    assert(isRefused(textured, folder / "taken.obj"));
    assert(!std::filesystem::exists(folder / "taken_textures") && !std::filesystem::exists(folder / "taken.mtl"));
    std::filesystem::remove(folder / "taken.obj");

    assert(ReadFileBytes(file) == "old obj" && ReadFileBytes(folder / "model.mtl") == "old mtl");
    assert(std::distance(std::filesystem::directory_iterator(folder), std::filesystem::directory_iterator()) == 2);
    std::filesystem::remove_all(folder);
    std::cout << "  -> OBJ export refused PASS!\n";
}

static void TestObjExportDropped()
{
    const Model::ObjSceneExporter exporter;
    assert(!exporter.HoldsScene());
    assert(exporter.FindDropped(ObjTriangle()).empty());
    // Những gì OBJ giữ được không bị báo.
    assert(exporter.FindDropped(FullObjTriangle()).empty());

    // Mỗi thay đổi dưới đây cho đúng một câu, chứa đoạn chữ đi kèm.
    TestTexture texture;
    using Change = std::function<void(Model::ImportedScene&)>;
    const auto material = [](Model::ImportedScene& scene) -> Model::ImportedMaterial& {
        return scene.Nodes[0].Meshes[0].Material;
    };
    const auto pbrOf = [&](Model::ImportedScene& scene) -> Model::ImportedPbr& {
        return std::get<Model::ImportedPbr>(material(scene).Shading = Model::ImportedPbr{});
    };
    const auto phongOf = [&](Model::ImportedScene& scene) -> Model::ImportedPhong& {
        return std::get<Model::ImportedPhong>(material(scene).Shading);
    };
    const auto sampled = [&](Model::ImportedScene& scene, const CoreEngine::TextureConfiguration& sampler) {
        material(scene).BaseColorTexture = &texture;
        scene.Textures.push_back({&texture, "image", nullptr, sampler});
    };
    const std::vector<std::pair<std::string, Change>> changes = {
        {"hidden",
         [](Model::ImportedScene& scene) {
             scene.Nodes.push_back(ObjTriangle().Nodes[0]);
             scene.Nodes[1].IsVisible = false;
         }},
        {"node tree",
         [](Model::ImportedScene& scene) {
             scene.Nodes.insert(scene.Nodes.begin(), Model::ImportedNode{});
             scene.Nodes[1].Parent = 0;
         }},
        {"occlusion", [&](Model::ImportedScene& scene) { pbrOf(scene).OcclusionTexture = &texture; }},
        {"unlit", [&](Model::ImportedScene& scene) { pbrOf(scene).IsUnlit = true; }},
        {"cutoff", [&](Model::ImportedScene& scene) { material(scene).Alpha = Model::AlphaMode::Mask; }},
        {"Blend", [&](Model::ImportedScene& scene) { material(scene).Alpha = Model::AlphaMode::Blend; }},
        {"one side", [&](Model::ImportedScene& scene) { material(scene).Sides = Model::FaceSides::Single; }},
        {"vertex alpha",
         [](Model::ImportedScene& scene) {
             Model::ImportedMesh& mesh = scene.Nodes[0].Meshes[0];
             mesh.Data.Colors.assign(3, {1.0f, 1.0f, 1.0f, 0.5f});
             mesh.HasVertexColors = true;
         }},
        {"sampler",
         [&](Model::ImportedScene& scene) {
             CoreEngine::TextureConfiguration sampler;
             sampler.WrapSMethod = sampler.WrapTMethod = CoreEngine::WrapMethod::MirroedRepeat;
             sampled(scene, sampler);
         }},
        {"sampler",
         [&](Model::ImportedScene& scene) {
             CoreEngine::TextureConfiguration sampler;
             sampler.MagFilter = CoreEngine::MagFilterMethod::Nearest;
             sampled(scene, sampler);
         }},
        {"lights", [](Model::ImportedScene& scene) { scene.Nodes[0].Lights.emplace_back(); }},
        {"cameras", [](Model::ImportedScene& scene) { scene.Nodes[0].Camera.emplace(); }},
        {"animations", [](Model::ImportedScene& scene) { scene.Animations.emplace_back(); }},
        {"skinned", [](Model::ImportedScene& scene) { scene.Nodes[0].Meshes[0].Skin = 0; }},
        {"shadow", [](Model::ImportedScene& scene) { scene.Nodes[0].Meshes[0].CastShadows = false; }},
        {"ambient", [&](Model::ImportedScene& scene) { phongOf(scene).Ambient = glm::vec3(0.5f); }},
        {"black",
         [&](Model::ImportedScene& scene) {
             phongOf(scene).EmissiveTexture = &texture;
             scene.Textures.push_back({&texture, "image", nullptr, {}});
         }},
        {"black",
         [&](Model::ImportedScene& scene) {
             phongOf(scene).Specular = glm::vec3(0.0f);
             phongOf(scene).SpecularTexture = &texture;
             scene.Textures.push_back({&texture, "image", nullptr, {}});
         }},
        {"shininess", [&](Model::ImportedScene& scene) { phongOf(scene).Shininess = 0.0f; }},
    };
    for (const auto& [text, change] : changes)
    {
        Model::ImportedScene scene = ObjTriangle();
        change(scene);
        const std::vector<std::string> warnings = exporter.FindDropped(scene);
        assert(warnings.size() == 1 && warnings[0].starts_with("OBJ "));
        assert(warnings[0].find(text) != std::string::npos);
    }
    std::cout << "  -> OBJ export dropped kinds PASS!\n";
}

static void TestObjExportDroppedOncePerKind()
{
    const Model::ObjSceneExporter exporter;
    // Mỗi loại một câu, dù nhiều mesh cùng gặp.
    Model::ImportedScene twice = ObjTriangle();
    twice.Nodes[0].Meshes[0].Material.Sides = Model::FaceSides::Single;
    twice.Nodes[0].Meshes.push_back(twice.Nodes[0].Meshes[0]);
    assert(exporter.FindDropped(twice).size() == 2); // mặt một phía, và hai mesh bị gộp
    std::cout << "  -> OBJ export dropped once per kind PASS!\n";
}

static void TestObjExportDroppedMergedMeshes()
{
    const Model::ObjSceneExporter exporter;
    // Vật liệu giống nhau ghi một lần, nên mesh của một node dùng chung nó mở lại thành một mesh. Báo một lần cho cả file.
    const auto isMerged = [](const std::string& warning) {
        return warning.starts_with("OBJ ") && warning.find("one mesh") != std::string::npos;
    };
    Model::ImportedScene merged = ObjTriangle("first");
    merged.Nodes[0].Meshes.push_back(merged.Nodes[0].Meshes[0]);
    merged.Nodes.push_back(merged.Nodes[0]);
    merged.Nodes[1].Name = "second";
    const std::vector<std::string> once = exporter.FindDropped(merged);
    assert(once.size() == 1 && isMerged(once[0]));
    ExportResources resources;
    assert(MeshOf(*RoundTrip(merged, resources), "second").Data.GetIndexCount() == 6);

    // Hai texture của cùng một ảnh cũng là một vật liệu; ảnh khác nhau thì không.
    std::array<TestTexture, 2> textures;
    Model::ImportedScene sameImage = ObjTriangle();
    sameImage.Nodes[0].Meshes.push_back(sameImage.Nodes[0].Meshes[0]);
    sameImage.Nodes[0].Meshes[0].Material.BaseColorTexture = &textures[0];
    sameImage.Nodes[0].Meshes[1].Material.BaseColorTexture = &textures[1];
    Embed(sameImage, textures[0], "one", ColorPng(1, 1, 1));
    Embed(sameImage, textures[1], "two", ColorPng(1, 1, 1));
    const std::vector<std::string> shared = exporter.FindDropped(sameImage);
    assert(shared.size() == 1 && isMerged(shared[0]));
    sameImage.Textures[1].EmbeddedBytes = std::make_shared<const std::vector<unsigned char>>(ColorPng(2, 2, 2));
    assert(exporter.FindDropped(sameImage).empty());

    // Vật liệu giống nhau ở hai node, hoặc hai vật liệu khác nhau trong một node: không báo.
    Model::ImportedScene apart = ObjTriangle("first");
    apart.Nodes.push_back(ObjTriangle("second").Nodes[0]);
    assert(exporter.FindDropped(apart).empty());
    Model::ImportedScene different = ObjTriangle();
    different.Nodes[0].Meshes.push_back(different.Nodes[0].Meshes[0]);
    different.Nodes[0].Meshes[1].Material.BaseColor = {1, 0, 0, 1};
    assert(exporter.FindDropped(different).empty());
    std::cout << "  -> OBJ export dropped PASS!\n";
}

static void TestObjExportOtherReaders()
{
    Model::ImportedScene scene = FullObjTriangle("first");
    Model::ImportedNode other = FullObjTriangle("second").Nodes[0];
    other.Position = {0, 0, 2};
    scene.Nodes.push_back(other);

    // Thư mục "xuất mô hình".
    const std::filesystem::path folder = EmptyFolder(u8"ip_obj_xu\u1EA5t m\u00F4 h\u00ECnh");
    const std::string file = ToUtf8(ExportObj(scene, folder));
    const auto read = Model::AssimpSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(read);
    size_t triangles = 0;
    std::vector<std::pair<glm::vec3, glm::vec2>> corners;
    for (const Model::ImportedNode& node : read->Nodes)
    {
        for (const Model::ImportedMesh& mesh : node.Meshes)
        {
            triangles += mesh.Data.GetIndexCount() / 3;
            assert(mesh.Data.TextureCoordinates.size() == mesh.Data.Positions.size());
            for (size_t i = 0; i < mesh.Data.Positions.size(); ++i)
            {
                corners.emplace_back(mesh.Data.Positions[i], mesh.Data.TextureCoordinates[i]);
            }
        }
    }
    assert(triangles == 2);
    const auto has = [&](const glm::vec3& position, const glm::vec2& coordinate) {
        return std::ranges::any_of(corners, [&](const auto& corner) {
            return Vec3Equal(corner.first, position) && corner.second == coordinate;
        });
    };
    assert(has({0, 0, 0}, {0.25f, 0.75f}) && has({1, 0, 2}, {1, 0}) && has({0, 1, 2}, {0, 1}));
    std::filesystem::remove_all(folder);
    std::cout << "  -> OBJ export read by other readers PASS!\n";
}

static void TestMetallicRoughnessSplit()
{
    const std::vector<unsigned char> packed = ColorPng(255, 100, 200);
    // Rỗng thì hai con trỏ là nullptr.
    const Model::MetallicRoughnessPacker::Maps none;
    const auto maps = Model::MetallicRoughnessPacker::Split(packed, 0.5f, 1.0f).value_or(none);
    assert(maps.Metallic && maps.Roughness);
    assert((FirstPixel(Text(*maps.Metallic)) == std::array<int, 3>{100, 100, 100}));
    assert((FirstPixel(Text(*maps.Roughness)) == std::array<int, 3>{100, 100, 100}));
    const auto scaled = Model::MetallicRoughnessPacker::Split(packed, 1.0f, 0.5f).value_or(none);
    const auto again = Model::MetallicRoughnessPacker::Pack(scaled.Metallic.get(), scaled.Roughness.get());
    assert(again && (FirstPixel(Text(*again)) == std::array<int, 3>{255, 50, 200}));
    assert(!Model::MetallicRoughnessPacker::Split({1, 2, 3}, 1.0f, 1.0f));
    assert(!Model::MetallicRoughnessPacker::Split({}, 1.0f, 1.0f));
    std::cout << "  -> Metallic roughness split PASS!\n";
}

// Normal map xám được ghi "norm" (map_Bump ảnh xám không được đọc là normal map); tangent bị bỏ được báo.
static void TestObjExportNormalMaps()
{
    TestTexture texture;
    const auto scene = [&](const std::vector<unsigned char>& image) {
        Model::ImportedScene result = FullObjTriangle();
        Model::ImportedMaterial& material = result.Nodes[0].Meshes[0].Material;
        material.NormalTexture = &texture;
        material.NormalScale = 2.0f;
        Embed(result, texture, "bumps", image);
        return result;
    };
    const auto mtlOf = [](const std::filesystem::path& file) {
        std::ifstream stream(file.parent_path() / "model.mtl", std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    };
    const std::filesystem::path folder = EmptyFolder("ip_obj_normals");
    const std::filesystem::path gray = ExportObj(scene(ColorPng(90, 90, 90)), folder);
    assert(CountText(mtlOf(gray), "\nnorm -bm 2 model_textures/bumps.png\n") == 1);
    assert(CountText(mtlOf(gray), "map_Bump") == 0);
    ExportResources resources;
    const auto read = ReadObj(gray, resources);
    assert(read && read->Warnings.empty());
    const Model::ImportedMaterial& reopened = MeshOf(*read, "triangle").Material;
    assert(reopened.NormalTexture && reopened.NormalScale == 2.0f);

    const std::filesystem::path colored = ExportObj(scene(ColorPng(128, 128, 255)), EmptyFolder("ip_obj_normals"));
    assert(CountText(mtlOf(colored), "\nmap_Bump -bm 2 model_textures/bumps.png\n") == 1);
    std::filesystem::remove_all(folder);

    // Tangent của mesh có normal map được tạo lại khi mở file.
    const Model::ObjSceneExporter exporter;
    Model::ImportedScene tangents = scene(ColorPng(128, 128, 255));
    assert(exporter.FindDropped(tangents).empty());
    tangents.Nodes[0].Meshes[0].Data.Tangents.assign(3, {1, 0, 0, 1});
    const std::vector<std::string> dropped = exporter.FindDropped(tangents);
    assert(dropped.size() == 1 && dropped[0].starts_with("OBJ ") && dropped[0].find("tangents") != std::string::npos);
    // Không có normal map, mesh không được ghi, node ẩn: không có gì để báo về tangent.
    Model::ImportedScene plain = tangents;
    plain.Nodes[0].Meshes[0].Material.NormalTexture = nullptr;
    assert(exporter.FindDropped(plain).empty());
    Model::ImportedScene empty = tangents;
    empty.Nodes[0].Meshes[0].Data.Indices = {0, 1}; // chưa đủ một tam giác
    assert(exporter.FindDropped(empty).empty());
    tangents.Nodes[0].IsVisible = false;
    assert(exporter.FindDropped(tangents).size() == 1); // chỉ còn câu về node ẩn
    std::cout << "  -> OBJ export normal maps PASS!\n";
}

// Tên các file và thư mục đi kèm mà exporter nói đúng là những gì nó ghi.
static void TestObjExportCompanionNames()
{
    using Names = std::vector<std::string>;
    const Model::ObjSceneExporter exporter;
    assert((exporter.GetCompanionNames("D:/x/car.obj") == Names{"car.mtl", "car_textures"}));
    assert((exporter.GetCompanionNames("#a.obj") == Names{"_a.mtl", "_a_textures"}));

    TestTexture texture;
    Model::ImportedScene scene = FullObjTriangle();
    scene.Nodes[0].Meshes[0].Material.BaseColorTexture = &texture;
    Embed(scene, texture, "image", ColorPng(1, 2, 3));
    const std::filesystem::path folder = EmptyFolder("ip_obj_companions");
    for (const char* name : {"-car #1.obj", "car.obj"})
    {
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        const std::string file = ToUtf8(folder / name);
        const bool isWritten = Model::ObjSceneExporter().ExportScene(scene, file.c_str());
        assert(isWritten);
        Names written;
        for (const auto& entry : std::filesystem::directory_iterator(folder))
        {
            if (entry.path().filename() != name) written.push_back(ToUtf8(entry.path().filename()));
        }
        std::ranges::sort(written);
        Names named = exporter.GetCompanionNames(file.c_str());
        std::ranges::sort(named);
        assert(written == named);
    }
    std::filesystem::remove_all(folder);
    std::cout << "  -> OBJ export companion names PASS!\n";
}

// Ảnh mang tên không có đuôi vẫn thêm được.
static void TestObjExportImageWithoutExtension()
{
    Model::ImageFolder folder({}, {});
    const auto image = [](unsigned char shade) {
        return Model::ImageFile{
            "name", "image/png", std::make_shared<const std::vector<unsigned char>>(ColorPng(shade, shade, shade))};
    };
    assert(folder.Add(image(1), "") == 0 && folder.Add(image(2), "") == 1); // NOLINT(clang-analyzer-cplusplus.NewDeleteLeaks): shared_ptr
    assert(folder.Images()[0].Name == "name" && folder.Images()[1].Name == "name_1");
    std::cout << "  -> Image without extension PASS!\n";
}

std::vector<TestCase> GetObjExportTests()
{
    return {
        {"ObjExportRoundTrip", TestObjExportRoundTrip},
        {"ObjExportNames", TestObjExportNames},
        {"ObjExportMaterials", TestObjExportMaterials},
        {"ObjExportMaterialsPbrMaps", TestObjExportMaterialsPbrMaps},
        {"ObjExportMaterialsPbrFactors", TestObjExportMaterialsPbrFactors},
        {"ObjExportMaterialsPbrTextures", TestObjExportMaterialsPbrTextures},
        {"ObjExportMaterialsShared", TestObjExportMaterialsShared},
        {"ObjExportMaterialsUnnamedMesh", TestObjExportMaterialsUnnamedMesh},
        {"ObjExportMaterialsImageNames", TestObjExportMaterialsImageNames},
        {"ObjExportRefused", TestObjExportRefused},
        {"ObjExportDropped", TestObjExportDropped},
        {"ObjExportDroppedOncePerKind", TestObjExportDroppedOncePerKind},
        {"ObjExportDroppedMergedMeshes", TestObjExportDroppedMergedMeshes},
        {"ObjExportOtherReaders", TestObjExportOtherReaders},
        {"MetallicRoughnessSplit", TestMetallicRoughnessSplit},
        {"ObjExportNormalMaps", TestObjExportNormalMaps},
        {"ObjExportCompanionNames", TestObjExportCompanionNames},
        {"ObjExportImageWithoutExtension", TestObjExportImageWithoutExtension},
    };
}
