#include "../TestHelpers.hpp"
#include "StlTestFiles.hpp"
#include "../EngineLogicTests.hpp"
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <iostream>
#include <limits>

namespace
{
    const Model::StlTriangle OneTriangle{
        {0.0f, 0.0f, 1.0f}, {glm::vec3{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}}, 0};
}

static void TestStlImportDetection()
{
    const auto read = [](const std::string& bytes) {
        return Model::StlReader::Read(StlBytes(bytes));
    };
    assert(read(BinaryStl({OneTriangle})).IsBinary);
    assert(read(BinaryStl({OneTriangle}, "solid made by CAD")).IsBinary);
    const Model::StlDocument padded = read(BinaryStl({OneTriangle}) + std::string(7, '\0'));
    assert(padded.IsBinary && padded.Solids[0].Triangles.size() == 1 && !padded.Warnings.empty());
    assert(padded.Solids[0].Triangles[0].Vertices[1].x == 1.0f);
    assert(IsRefused(""));
    assert(IsRefused(std::string(83, '\0')));
    assert(IsRefused(BinaryStl({})));                           // n = 0
    assert(IsRefused(BinaryStl({OneTriangle}).substr(0, 120))); // thiếu byte
    std::string huge = BinaryStl({OneTriangle});
    huge.replace(80, 4, "\xFF\xFF\xFF\xFF", 4);
    assert(IsRefused(huge)); // không cấp phát theo n
    std::cout << "  -> STL detection PASS!\n";
}

static void TestStlImportAscii()
{
    const std::string text =
        "\xEF\xBB\xBFSOLID my part\r\n\tFACET NORMAL 0 0 1\r\n OUTER LOOP\r\n"
        "  VERTEX +1.0 0 0\r\n  VERTEX 1.5e-3 1 0\r\n  VERTEX -1 0 0\r\n ENDLOOP\r\n ENDFACET\r\n"
        "ENDSOLID my part\r\n"
        "solid\nfacet\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\n";
    const Model::StlDocument document = Model::StlReader::Read(StlBytes(text));
    assert(!document.IsBinary && document.Solids.size() == 2);
    assert(document.Solids[0].Name == "my part" && document.Solids[1].Name.empty());
    assert(FloatEqual(document.Solids[0].Triangles[0].Vertices[0].x, 1.0f, 1e-7f));
    assert(FloatEqual(document.Solids[0].Triangles[0].Vertices[1].x, 0.0015f, 1e-7f));
    assert(document.Solids[1].Triangles[0].Normal == glm::vec3(0.0f));
    assert(!document.Warnings.empty()); // thiếu endsolid
    std::cout << "  -> STL ASCII PASS!\n";
}

static void TestStlImportAsciiRefused()
{
    const auto solid = [](const std::string& loop) {
        return "solid x\nfacet normal 0 0 1\nouter loop\n" + loop + "endloop\nendfacet\nendsolid x\n";
    };
    const std::string two = "vertex 0 0 0\nvertex 1 0 0\n";
    assert(!IsRefused(solid(two + "vertex 0 1 0\n")));
    assert(IsRefused(solid(two)));
    assert(IsRefused(solid(two + "vertex 0 1 0\nvertex 1 1 0\n")));
    assert(IsRefused(solid(two + "vertex a b c\n")));
    assert(IsRefused("solid x\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\n"));
    assert(IsRefused("solid x\nendsolid x\n"));
    assert(IsRefused(
        "<!DOCTYPE html>\n<html><body>not a model, but long enough to have a triangle count"
        " where a binary STL file keeps it</body></html>\n"
    ));
    std::cout << "  -> Broken ASCII STL PASS!\n";
}

// File mà chương trình khác ghi hơi lệch chuẩn vẫn đọc được, như trước đây qua Assimp.
static void TestStlImportAsciiLenient()
{
    const auto read = [](const std::string& text) {
        return Model::StlReader::Read(StlBytes(text));
    };
    const std::string facet =
        "facet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\n"
        "endloop\nendfacet\n";
    const auto solid = [&](const std::string& body) {
        return "solid x\n" + body + "endsolid x\n";
    };

    // Số ngoài khoảng của float: quá nhỏ thành 0, quá lớn thành vô cực (importer bỏ tam giác đó).
    const auto extreme = read(solid(
        "facet normal 1.2e-50 0 1\nouter loop\nvertex 1e-46 0 0\nvertex 1e40 -1e40 0\nvertex 0,5 1 0\n"
        "endloop\nendfacet\n"
    ));
    const Model::StlTriangle& triangle = extreme.Solids.at(0).Triangles.at(0);
    assert(triangle.Normal == glm::vec3(0, 0, 1) && triangle.Vertices[0] == glm::vec3(0));
    assert(std::isinf(triangle.Vertices[1].x) && triangle.Vertices[1].y < 0);
    assert(triangle.Vertices[2] == glm::vec3(0.5f, 1, 0)); // dấu phẩy thập phân

    std::string carriageReturns = solid(facet);
    std::ranges::replace(carriageReturns, '\n', '\r');
    const auto old = read(carriageReturns);
    assert(old.Solids.at(0).Name == "x" && old.Solids[0].Triangles.size() == 1);

    const auto commented = read(solid("color 0.5 0.5 0.5\n; made by hand\n" + facet + "info\n" + facet));
    assert(commented.Solids.at(0).Triangles.size() == 2 && commented.Warnings.size() == 1);

    const auto unclosed = read("solid a\n" + facet + "solid b\n" + facet + "endsolid b\n");
    assert(unclosed.Solids.size() == 2 && unclosed.Solids[1].Name == "b" && unclosed.Warnings.size() == 1);

    // Mảnh của một facet nằm ngoài facet: file hỏng.
    assert(IsRefused(solid(facet + "vertex 1 1 1\n")));
    std::cout << "  -> Lenient ASCII STL PASS!\n";
}

static void TestStlImportScene()
{
    const glm::vec3 zero(0.0f);
    const auto scene = ImportStl(BinaryStl({{zero, OneTriangle.Vertices, 0}}));
    assert(scene && scene->Nodes.size() == 1 && scene->Nodes[0].Meshes.size() == 1);
    const Model::ImportedMesh& mesh = scene->Nodes[0].Meshes[0];
    assert(mesh.Data.Positions.size() == 3 && (mesh.Data.Indices == std::vector<unsigned int>{0, 1, 2}));
    assert(Vec3Equal(mesh.Data.Normals[0], {0.0f, 0.0f, 1.0f}));
    assert(mesh.Data.TextureCoordinates.empty() && mesh.Data.Tangents.empty() && mesh.Data.Colors.empty());
    assert(!mesh.HasVertexColors && mesh.Material.BaseColor == glm::vec4(1.0f));
    assert(std::holds_alternative<Model::ImportedPhong>(mesh.Material.Shading));

    // Tam giác suy biến không có normal
    const auto flat = ImportStl(BinaryStl({{zero, {glm::vec3(0), glm::vec3(1, 0, 0), glm::vec3(2, 0, 0)}, 0}}));
    assert(flat && flat->Nodes[0].Meshes[0].Data.Normals[0] == glm::vec3(0.0f, 0.0f, 1.0f));

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const Model::StlTriangle broken{zero, {glm::vec3(nan), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0)}, 0};
    const auto partly = ImportStl(BinaryStl({broken, OneTriangle}));
    assert(partly && partly->Nodes[0].Meshes[0].Data.Positions.size() == 3 && !partly->Warnings.empty());
    assert(!ImportStl(BinaryStl({broken})));

    const auto solid = [](const std::string& name, bool withTriangle) {
        const std::string facet =
            "facet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\n";
        return "solid " + name + "\n" + (withTriangle ? facet : "") + "endsolid\n";
    };
    const std::string two = solid("a", true) + solid("", true) + solid("b", false);
    const auto tree = ImportStl(two);
    assert(tree && !tree->Flattened && tree->Nodes.size() == 3 && !tree->Warnings.empty());
    assert(tree->Nodes[0].Meshes.empty() && tree->Nodes[1].Parent == 0 && tree->Nodes[2].Parent == 0);
    assert(tree->Nodes[1].Name == "a" && tree->Nodes[2].Name == "solid 2");

    const auto merged = ImportStl(two, "ip_stl_import", 2);
    assert(merged && merged->Flattened && merged->Nodes.size() == 1 && merged->Nodes[0].Meshes.size() == 1);
    assert(merged->Nodes[0].Meshes[0].Data.Positions.size() == 6);

    const auto latin = ImportStl(solid("caf\xE9", true) + solid("x", true), "ip_stl_ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t");
    assert(latin && latin->Nodes[1].Name == "caf\xC3\xA9");
    std::cout << "  -> STL scene PASS!\n";
}

static void TestStlImportColors()
{
    const auto triangle = [](std::uint16_t attribute) {
        return Model::StlTriangle{OneTriangle.Normal, OneTriangle.Vertices, attribute};
    };
    const CoreEngine::ColorRGBA red(1.0f, 0.0f, 0.0f), blue(0.0f, 0.0f, 1.0f), white(1.0f, 1.0f, 1.0f);
    const glm::vec4 opaqueRed(1, 0, 0, 1), opaqueWhite(1);

    // VisCAM/SolidView: bit 15 = 1 là có màu; lam ở bit 0-4, đỏ ở bit 10-14
    const auto viscam = ImportStl(BinaryStl({triangle(0x801F), triangle(0xFC00), triangle(0)}));
    assert(viscam);
    const Model::ImportedMesh& first = viscam->Nodes[0].Meshes[0];
    assert(first.HasVertexColors && first.Data.Colors.size() == 9 && first.Material.BaseColor == opaqueWhite);
    assert(first.Data.Colors[0] == blue && first.Data.Colors[3] == red && first.Data.Colors[6] == white);

    // Materialise: bit 15 = 0 là màu riêng, đỏ ở bit 0-4
    const std::string header("COLOR=\xFF\x00\x00\xFF", 10);
    const auto magics = ImportStl(BinaryStl({triangle(0x001F), triangle(0x8000)}, header));
    assert(magics);
    const Model::ImportedMesh& second = magics->Nodes[0].Meshes[0];
    assert(second.HasVertexColors && second.Data.Colors[0] == red && second.Data.Colors[3] == red);
    assert(second.Material.BaseColor == opaqueWhite);

    const auto whole = ImportStl(BinaryStl({triangle(0x8000)}, header));
    assert(whole && !whole->Nodes[0].Meshes[0].HasVertexColors);
    assert(whole->Nodes[0].Meshes[0].Material.BaseColor == opaqueRed);

    const auto material = ImportStl(BinaryStl({triangle(0x8000)}, header + ",MATERIAL=123456789012"));
    assert(material && !material->Warnings.empty());
    std::cout << "  -> STL colors PASS!\n";
}

static void TestStlImportOwnHeader()
{
    const Model::StlTriangle triangle{
        {0, -1, 0}, {glm::vec3(1000, -3000, 2000), glm::vec3(2000, -3000, 2000), glm::vec3(1000, -3000, 3000)}, 0};
    const auto own = ImportStl(BinaryStl({triangle}, "InputProcessor binary STL unit=mm up=Z"));
    assert(own && Vec3Equal(own->Nodes[0].Meshes[0].Data.Positions[0], {1.0f, 2.0f, 3.0f}));
    assert(Vec3Equal(own->Nodes[0].Meshes[0].Data.Normals[0], {0.0f, 0.0f, 1.0f}));
    const auto other = ImportStl(BinaryStl({triangle}, "some other program unit=mm up=Z"));
    assert(other && other->Nodes[0].Meshes[0].Data.Positions[0] == glm::vec3(1000, -3000, 2000));
    std::cout << "  -> STL own header PASS!\n";
}

static void TestStlImportFactory()
{
    using Model::SceneImporterFactory;
    using Model::SceneImporterSpec;
    assert(SceneImporterFactory::GetSpec("a.stl") == SceneImporterSpec::Stl);
    assert(SceneImporterFactory::GetSpec("a.STL") == SceneImporterSpec::Stl);
    assert(dynamic_cast<Model::StlSceneImporter*>(SceneImporterFactory::Create(SceneImporterSpec::Stl, nullptr).get()));
    std::cout << "  -> STL factory PASS!\n";
}

static void TestStlImportMatchesAssimp()
{
    const std::string file = ToUtf8(std::filesystem::path(TEST_ASSET_DIR) / "models" / "stl" / "Spider_binary.stl");
    const auto ours = Model::StlSceneImporter().ImportScene(file.c_str(), 1000);
    const auto assimp = Model::AssimpSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(ours && assimp);
    std::vector<glm::vec3> positions, normals;
    for (const Model::ImportedNode& node : assimp->Nodes)
    {
        for (const Model::ImportedMesh& mesh : node.Meshes)
        {
            positions.insert(positions.end(), mesh.Data.Positions.begin(), mesh.Data.Positions.end());
            normals.insert(normals.end(), mesh.Data.Normals.begin(), mesh.Data.Normals.end());
        }
    }
    const CoreEngine::MeshData& data = ours->Nodes[0].Meshes[0].Data;
    assert(data.Positions.size() == positions.size() && !positions.empty());
    for (size_t i = 0; i < positions.size(); ++i)
    {
        assert(Vec3Equal(data.Positions[i], positions[i]));
        // Tam giác suy biến không có normal: Assimp để (0, 0, 0), ta cho (0, 0, 1).
        const bool isMissing = normals[i] == glm::vec3(0.0f);
        assert(Vec3Equal(data.Normals[i], isMissing ? glm::vec3(0.0f, 0.0f, 1.0f) : normals[i]));
    }
    std::cout << "  -> STL matches Assimp PASS!\n";
}

// File của chương trình khác (nguồn và giấy phép ở README.md cạnh chúng).
static void TestStlImportSampleFiles()
{
    const std::filesystem::path assets(TEST_ASSET_DIR);
    const auto read = [&assets](const char* file) {
        auto scene = Model::StlSceneImporter().ImportScene(ToUtf8(assets / file).c_str(), 1000);
        assert(scene);
        return scene;
    };

    const auto two = read("features/stl/triangle_with_two_solids.stl");
    assert(two->Nodes.size() == 3);
    assert(two->Nodes[1].Name == "testTriangle_1" && two->Nodes[2].Name == "testTriangle_2");
    const auto empty = read("features/stl/triangle_with_empty_solid.stl");
    assert(empty->Nodes.size() == 1 && !empty->Warnings.empty());

    const auto ascii = read("models/stl/Spider_ascii.stl");
    const auto binary = read("models/stl/Spider_binary.stl");
    const auto& text = ascii->Nodes[0].Meshes[0].Data.Positions;
    const auto& packed = binary->Nodes[0].Meshes[0].Data.Positions;
    assert(text.size() == packed.size() && text.size() == 4104);
    for (size_t i = 0; i < text.size(); ++i)
    {
        assert(Vec3Equal(text[i], packed[i]));
    }

    // 2117 tam giác mang màu riêng, 39 tam giác nhận màu của header.
    const auto colored = read("models/stl/colored.stl");
    const Model::ImportedMesh& mesh = colored->Nodes[0].Meshes[0];
    assert(mesh.HasVertexColors && mesh.Material.BaseColor == glm::vec4(1.0f));
    const CoreEngine::ColorRGBA own(1.0f, 15.0f / 31.0f, 0.0f), shared(128.0f / 255.0f, 0.0f, 1.0f);
    assert(std::ranges::count(mesh.Data.Colors, own) == 2117 * 3);
    assert(std::ranges::count(mesh.Data.Colors, shared) == 39 * 3);
    std::cout << "  -> STL sample files PASS!\n";
}

std::vector<TestCase> GetStlImportTests()
{
    return {
        {"StlImportDetection", TestStlImportDetection},
        {"StlImportAscii", TestStlImportAscii},
        {"StlImportAsciiRefused", TestStlImportAsciiRefused},
        {"StlImportAsciiLenient", TestStlImportAsciiLenient},
        {"StlImportScene", TestStlImportScene},
        {"StlImportColors", TestStlImportColors},
        {"StlImportOwnHeader", TestStlImportOwnHeader},
        {"StlImportMatchesAssimp", TestStlImportMatchesAssimp},
        {"StlImportFactory", TestStlImportFactory},
        {"StlImportSampleFiles", TestStlImportSampleFiles},
    };
}
