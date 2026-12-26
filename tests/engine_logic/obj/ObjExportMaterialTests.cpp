#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include "../EngineLogicTests.hpp"
#include "ObjExportTestHelpers.hpp"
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

using namespace ObjExportTestHelpers;

namespace
{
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

std::vector<TestCase> GetObjExportMaterialTests()
{
    return {
        {"ObjExportMaterials", TestObjExportMaterials},
        {"ObjExportMaterialsPbrMaps", TestObjExportMaterialsPbrMaps},
        {"ObjExportMaterialsPbrFactors", TestObjExportMaterialsPbrFactors},
        {"ObjExportMaterialsPbrTextures", TestObjExportMaterialsPbrTextures},
        {"ObjExportMaterialsShared", TestObjExportMaterialsShared},
        {"ObjExportMaterialsUnnamedMesh", TestObjExportMaterialsUnnamedMesh},
        {"ObjExportMaterialsImageNames", TestObjExportMaterialsImageNames},
        {"MetallicRoughnessSplit", TestMetallicRoughnessSplit},
        {"ObjExportNormalMaps", TestObjExportNormalMaps},
        {"ObjExportImageWithoutExtension", TestObjExportImageWithoutExtension},
    };
}
