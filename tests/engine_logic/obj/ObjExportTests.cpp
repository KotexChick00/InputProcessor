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
    // Vị trí ba góc của tam giác thứ triangle.
    std::array<glm::vec3, 3> Corners(const CoreEngine::MeshData& data, size_t triangle = 0)
    {
        return {data.Positions.at(data.Indices.at(3 * triangle)),
                data.Positions.at(data.Indices.at(3 * triangle + 1)),
                data.Positions.at(data.Indices.at(3 * triangle + 2))};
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

std::vector<TestCase> GetObjExportTests()
{
    return {
        {"ObjExportRoundTrip", TestObjExportRoundTrip},
        {"ObjExportNames", TestObjExportNames},
        {"ObjExportRefused", TestObjExportRefused},
        {"ObjExportDropped", TestObjExportDropped},
        {"ObjExportDroppedOncePerKind", TestObjExportDroppedOncePerKind},
        {"ObjExportDroppedMergedMeshes", TestObjExportDroppedMergedMeshes},
        {"ObjExportOtherReaders", TestObjExportOtherReaders},
        {"ObjExportCompanionNames", TestObjExportCompanionNames},
    };
}
