#include "../TestHelpers.hpp"
#include "PlyTestFiles.hpp"
#include "../TestResources.hpp"
#include "../EngineLogicTests.hpp"
#include "PlyImportTestHelpers.hpp"
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/PolygonTriangulator.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <iostream>
#include <limits>

using namespace PlyImportTestHelpers;

namespace
{
    // Ảnh nào cũng không đọc được.
    class UnreadableImages : public TestResources
    {
    public:
        CoreEngine::ITexture* CreateTexture(
            const std::string&, CoreEngine::TextureColorSpace, const CoreEngine::TextureConfiguration&
        ) override
        {
            return nullptr;
        }
    };
}

static void TestPlyImportScene()
{
    const auto scene = ImportPly(Ply("ascii", OneTriangle, OneTriangleAscii));
    const Model::ImportedMesh& mesh = OnlyMesh(scene);
    assert(scene->Warnings.empty() && !mesh.HasVertexColors);
    assert(mesh.Data.Positions.size() == 3 && mesh.Data.Indices.size() == 3);
    assert(mesh.Data.TextureCoordinates.empty() && mesh.Data.Colors.empty() && mesh.Data.Tangents.empty());
    assert(Vec3Equal(mesh.Data.Normals.at(0), {0, 0, 1}));
    assert(std::holds_alternative<Model::ImportedPhong>(mesh.Material.Shading));
    assert(mesh.Material.BaseColor == glm::vec4(1.0f) && mesh.Material.Alpha == Model::AlphaMode::Opaque);

    // Có normal thì đỉnh dùng chung được giữ; không có thì mỗi tam giác đỉnh riêng.
    const auto shared = ImportPly(Ply("ascii", SquareElements(""), SquareVertices() + SquareFaces));
    assert(OnlyMesh(shared).Data.Positions.size() == 4);
    assert(OnlyMesh(shared).Data.Indices == (std::vector<unsigned int>{0, 1, 2, 0, 2, 3}));
    const auto flat = ImportPly(Ply("ascii", SquareElements("", "", false), SquareVertices({}, false) + SquareFaces));
    assert(OnlyMesh(flat).Data.Positions.size() == 6);
    assert(Vec3Equal(OnlyMesh(flat).Data.Normals.at(5), {0, 0, 1}));

    // Normal được chuẩn hóa lại; normal 0 được tính từ các mặt của đỉnh.
    const auto repaired = ImportPly(Ply(
        "ascii",
        "element vertex 3\nproperty float x\nproperty float y\nproperty float z\nproperty float nx\n"
        "property float ny\nproperty float nz\nelement face 1\nproperty list uchar int vertex_indices\n",
        "0 0 0 0 0 5\n1 0 0 0 0 0\n0 1 0 1 0 0\n3 0 1 2\n"
    ));
    assert(Vec3Equal(OnlyMesh(repaired).Data.Normals[0], {0, 0, 1}));
    assert(Vec3Equal(OnlyMesh(repaired).Data.Normals[1], {0, 0, 1}));
    assert(Vec3Equal(OnlyMesh(repaired).Data.Normals[2], {1, 0, 0}));

    // face khai báo trước vertex.
    const auto faceFirst = ImportPly(Ply(
        "ascii",
        "element face 1\nproperty list uchar int vertex_indices\nelement vertex 3\nproperty float x\n"
        "property float y\nproperty float z\n",
        "3 0 1 2\n0 0 0\n1 0 0\n0 1 0\n"
    ));
    assert(OnlyMesh(faceFirst).Data.Positions.size() == 3);
    std::cout << "  -> PLY scene PASS!\n";
}

static void TestPlyImportColors()
{
    const auto first = [](const std::string& type, const std::string& prefix, const std::string& values) {
        const std::string names = "property " + type + " " + prefix + "red\nproperty " + type + " " + prefix +
            "green\nproperty " + type + " " + prefix + "blue\n";
        const auto scene = ImportPly(
            Ply("ascii", SquareElements(names), SquareVertices({values, values, values, values}) + SquareFaces)
        );
        assert(OnlyMesh(scene).HasVertexColors && scene->Warnings.empty());
        return OnlyMesh(scene).Data.Colors.at(0);
    };
    const CoreEngine::ColorRGBA expected(1.0f, 0.0f, 0.2f);
    assert(first("uchar", "", "255 0 51") == expected);
    assert(first("ushort", "", "65535 0 13107") == expected);
    assert(first("float", "", "2 -1 0.2") == expected);
    assert(first("uchar", "diffuse_", "255 0 51") == expected);
    assert((first("char", "", "127 -5 0") == CoreEngine::ColorRGBA(1.0f, 0.0f, 0.0f)));

    const std::string shortNames = "property uchar r\nproperty uchar g\nproperty uchar b\n";
    const auto rgb = ImportPly(Ply(
        "ascii",
        SquareElements(shortNames),
        SquareVertices({"255 0 51", "255 0 51", "255 0 51", "255 0 51"}) + SquareFaces
    ));
    assert(OnlyMesh(rgb).Data.Colors.at(3) == expected);

    const std::string rgba = "property uchar red\nproperty uchar green\nproperty uchar blue\nproperty uchar alpha\n";
    const auto clear = ImportPly(Ply(
        "ascii",
        SquareElements(rgba),
        SquareVertices({"255 0 51 102", "255 0 51 102", "255 0 51 102", "255 0 51 102"}) + SquareFaces
    ));
    assert(FloatEqual(OnlyMesh(clear).Data.Colors.at(0).Alpha, 0.4f));
    assert(OnlyMesh(clear).Material.Alpha == Model::AlphaMode::Opaque);

    const auto partial = ImportPly(Ply(
        "ascii",
        SquareElements("property uchar red\nproperty uchar green\n"),
        SquareVertices({"1 2", "1 2", "1 2", "1 2"}) + SquareFaces
    ));
    assert(!OnlyMesh(partial).HasVertexColors && HasWarning(*partial, "red, green and blue"));

    // Màu theo mặt: đỉnh chung của hai mặt khác màu được tách.
    const std::string faceColor = "property uchar red\nproperty uchar green\nproperty uchar blue\n";
    const auto painted =
        ImportPly(Ply("ascii", SquareElements("", faceColor), SquareVertices() + "3 0 1 2 255 0 0\n3 0 2 3 0 255 0\n"));
    const CoreEngine::MeshData& data = OnlyMesh(painted).Data;
    assert(OnlyMesh(painted).HasVertexColors && data.Positions.size() == 6 && painted->Warnings.empty());
    for (size_t i = 0; i < 6; ++i)
    {
        const CoreEngine::ColorRGBA color =
            i < 3 ? CoreEngine::ColorRGBA(1.0f, 0.0f, 0.0f) : CoreEngine::ColorRGBA(0.0f, 1.0f, 0.0f);
        assert(data.Colors[data.Indices[i]] == color);
    }
    // Một mặt bốn đỉnh: hai tam giác cùng màu, đỉnh không bị tách.
    const auto square =
        ImportPly(Ply("ascii", SquareElements("", faceColor, true, 1), SquareVertices() + "4 0 1 2 3 0 0 255\n"));
    assert(OnlyMesh(square).Data.Positions.size() == 4 && OnlyMesh(square).Data.Indices.size() == 6);
    assert((OnlyMesh(square).Data.Colors.at(3) == CoreEngine::ColorRGBA(0.0f, 0.0f, 1.0f)));

    const auto both = ImportPly(Ply(
        "ascii",
        SquareElements(faceColor, faceColor),
        SquareVertices({"255 0 0", "255 0 0", "255 0 0", "255 0 0"}) + "3 0 1 2 0 255 0\n3 0 2 3 0 255 0\n"
    ));
    assert((OnlyMesh(both).Data.Colors.at(0) == CoreEngine::ColorRGBA(1.0f, 0.0f, 0.0f)));
    assert(OnlyMesh(both).Data.Positions.size() == 4 && HasWarning(*both, "face colors are not read"));
    std::cout << "  -> PLY colors PASS!\n";
}

static void TestPlyImportCoordinates()
{
    const std::array<std::string, 4> uv{"0.25 0.75", "1 0.75", "1 1", "0.25 1"};
    for (const auto& [u, v] :
         {std::pair<std::string, std::string>{"s", "t"}, {"u", "v"}, {"tx", "ty"}, {"texture_u", "texture_v"}})
    {
        const auto scene = ImportPly(Ply(
            "ascii",
            SquareElements("property float " + u + "\nproperty float " + v + "\n"),
            SquareVertices(uv) + SquareFaces
        ));
        const CoreEngine::MeshData& data = OnlyMesh(scene).Data;
        assert(data.TextureCoordinates.at(0) == glm::vec2(0.25f, 0.75f)); // không lật V
        assert(data.Tangents.size() == data.Positions.size() && scene->Warnings.empty());
    }

    // texcoord theo mặt thắng UV theo đỉnh; đỉnh 0 và 2 mang UV khác nhau ở hai mặt.
    const std::string faceUv = "property list uchar float texcoord\n";
    const auto perFace = ImportPly(Ply(
        "ascii",
        SquareElements("property float s\nproperty float t\n", faceUv),
        SquareVertices(uv) + "3 0 1 2 6 0 0 0.5 0 0.5 0.5\n3 0 2 3 6 0.5 0.5 1 1 0.5 1\n"
    ));
    const CoreEngine::MeshData& data = OnlyMesh(perFace).Data;
    assert(data.Positions.size() == 6);
    assert(data.TextureCoordinates[data.Indices[0]] == glm::vec2(0.0f, 0.0f));
    assert(data.TextureCoordinates[data.Indices[3]] == glm::vec2(0.5f, 0.5f));
    assert(data.TextureCoordinates[data.Indices[5]] == glm::vec2(0.5f, 1.0f));

    const auto wrong = ImportPly(Ply(
        "ascii",
        SquareElements("property float s\nproperty float t\n", faceUv),
        SquareVertices(uv) + "3 0 1 2 4 0 0 1 0\n3 0 2 3 0\n"
    ));
    assert(HasWarning(*wrong, "number of texture coordinates"));
    assert(OnlyMesh(wrong).Data.TextureCoordinates.at(0) == glm::vec2(0.25f, 0.75f));
    std::cout << "  -> PLY coordinates PASS!\n";
}

// Bộ normal hay UV thiếu một thành phần, và UV theo đỉnh bị UV theo mặt thay, đều được nêu.
static void TestPlyImportDroppedData()
{
    const auto halfNormal = ImportPly(Ply(
        "ascii",
        SquareElements("property float nx\nproperty float ny\n", "", false),
        SquareVertices({"0 1", "0 1", "0 1", "0 1"}, false) + SquareFaces
    ));
    assert(HasWarning(*halfNormal, "nx, ny"));
    const auto halfUv = ImportPly(
        Ply("ascii", SquareElements("property float s\n"), SquareVertices({"0", "1", "1", "0"}) + SquareFaces)
    );
    assert(HasWarning(*halfUv, "not read: s") && OnlyMesh(halfUv).Data.TextureCoordinates.empty());

    const std::string elements =
        SquareElements("property float s\nproperty float t\n", "property list uchar float texcoord\n", false, 1);
    const std::array<std::string, 4> uv{"0 0", "1 0", "1 1", "0 1"};
    const auto same = ImportPly(Ply("ascii", elements, SquareVertices(uv, false) + "3 0 1 2 6 0 0 1 0 1 1\n"));
    assert(!HasWarning(*same, "texture coordinates of the vertices"));
    const auto other = ImportPly(Ply("ascii", elements, SquareVertices(uv, false) + "3 0 1 2 6 0 0 0.5 0 0.5 0.5\n"));
    assert(HasWarning(*other, "texture coordinates of the vertices"));
    std::cout << "  -> PLY dropped data PASS!\n";
}

static void TestPlyImportTextureFile()
{
    const std::string uvProperties = "property float s\nproperty float t\n";
    const std::string rows = SquareVertices({"0 0", "1 0", "1 1", "0 1"}) + SquareFaces;
    const std::string textured = "comment TextureFile texture.png\n" + SquareElements(uvProperties);

    ConfiguredResources resources;
    const auto scene = ImportPly(Ply("ascii", textured, rows), &resources, "ip_ply_texture", {"texture.png"});
    const Model::ImportedMaterial& material = OnlyMesh(scene).Material;
    assert(material.BaseColorTexture && scene->Textures.size() == 1 && scene->Warnings.empty());
    assert(SourceOf(*scene, material.BaseColorTexture).ends_with("texture.png"));
    assert(resources.Created.at(0)->ColorSpace == CoreEngine::TextureColorSpace::Linear);

    UnreadableImages unreadable;
    const auto missing = ImportPly(Ply("ascii", textured, rows), &unreadable);
    assert(!OnlyMesh(missing).Material.BaseColorTexture && HasWarning(*missing, "can't be read"));
    // Tên không phải UTF-8 (file của chương trình cũ) không làm hỏng việc đọc.
    const auto latin =
        ImportPly(Ply("ascii", "comment TextureFile t\xE9.png\n" + SquareElements(uvProperties), rows), &unreadable);
    assert(HasWarning(*latin, "t\xC3\xA9.png"));

    ConfiguredResources other;
    const auto two = ImportPly(
        Ply(
            "ascii", "comment TextureFile texture.png\ncomment TextureFile b.png\n" + SquareElements(uvProperties), rows
        ),
        &other,
        "ip_ply_texture",
        {"texture.png"}
    );
    assert(two->Textures.size() == 1 && HasWarning(*two, "only the first"));

    const auto bare = ImportPly(
        Ply("ascii", "comment TextureFile texture.png\n" + SquareElements(""), SquareVertices() + SquareFaces),
        &other,
        "ip_ply_texture",
        {"texture.png"}
    );
    assert(!OnlyMesh(bare).Material.BaseColorTexture && HasWarning(*bare, "no texture coordinates"));
    assert(!OnlyMesh(ImportPly(Ply("ascii", textured, rows))).Material.BaseColorTexture);
    std::cout << "  -> PLY texture file PASS!\n";
}

static void TestPlyImportOwnHeader()
{
    const std::string elements =
        "element vertex 3\nproperty float x\nproperty float y\nproperty float z\nproperty float nx\n"
        "property float ny\nproperty float nz\nelement face 1\nproperty list uchar int vertex_indices\n";
    const std::string data = "1000 -3000 2000 0 -1 0\n2000 -3000 2000 0 -1 0\n1000 -3000 3000 0 -1 0\n3 0 1 2\n";
    const auto ours = ImportPly(Ply("ascii", "comment InputProcessor binary PLY unit=mm up=Z\n" + elements, data));
    assert(Vec3Equal(OnlyMesh(ours).Data.Positions[0], {1, 2, 3}));
    assert(Vec3Equal(OnlyMesh(ours).Data.Positions[2], {1, 3, 3}));
    assert(Vec3Equal(OnlyMesh(ours).Data.Normals[0], {0, 0, 1}));
    const auto theirs = ImportPly(Ply("ascii", "comment VCGLIB generated unit=mm up=Z\n" + elements, data));
    assert(Vec3Equal(OnlyMesh(theirs).Data.Positions[0], {1000, -3000, 2000}));
    std::cout << "  -> PLY own header PASS!\n";
}

static void TestPlyImportFactory()
{
    using Model::SceneImporterFactory;
    using Model::SceneImporterSpec;
    assert(SceneImporterFactory::GetSpec("a.ply") == SceneImporterSpec::Ply);
    assert(SceneImporterFactory::GetSpec("a.PLY") == SceneImporterSpec::Ply);
    assert(dynamic_cast<Model::PlySceneImporter*>(SceneImporterFactory::Create(SceneImporterSpec::Ply, nullptr).get()));
    // Thư mục "mô hình".
    const auto vietnamese =
        ImportPly(Ply("ascii", OneTriangle, OneTriangleAscii), nullptr, "ip_ply_m\xC3\xB4 h\xC3\xACnh");
    assert(vietnamese != nullptr);

    const std::string file = ToUtf8(std::filesystem::path(TEST_ASSET_DIR) / "models" / "ply" / "cube_uv.ply");
    const auto ours = Model::PlySceneImporter().ImportScene(file.c_str(), 1000);
    const auto assimp = Model::AssimpSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(ours && assimp);
    const CoreEngine::MeshData& data = OnlyMesh(ours).Data;
    std::vector<const Model::ImportedMesh*> meshes;
    for (const Model::ImportedNode& node : assimp->Nodes)
    {
        for (const Model::ImportedMesh& mesh : node.Meshes)
        {
            meshes.push_back(&mesh);
        }
    }
    assert(meshes.size() == 1 && data.Indices.size() == 36 && meshes[0]->Data.Indices.size() == 36);
    const CoreEngine::MeshData& other = meshes[0]->Data;
    for (size_t i = 0; i < data.Indices.size(); ++i)
    {
        const unsigned int a = data.Indices[i], b = other.Indices[i];
        assert(Vec3Equal(data.Positions[a], other.Positions[b]));
        assert(Vec3Equal(data.Normals[a], other.Normals[b]));
        assert(Vec3Equal(glm::vec3(data.TextureCoordinates[a], 0), glm::vec3(other.TextureCoordinates[b], 0)));
    }
    std::cout << "  -> PLY factory PASS!\n";
}

// Khối bao của mọi đỉnh trong các mesh.
static std::pair<glm::vec3, glm::vec3> BoundsOf(const Model::ImportedScene& scene)
{
    glm::vec3 minimum(std::numeric_limits<float>::max()), maximum(std::numeric_limits<float>::lowest());
    for (const Model::ImportedNode& node : scene.Nodes)
    {
        for (const Model::ImportedMesh& mesh : node.Meshes)
        {
            for (const glm::vec3& position : mesh.Data.Positions)
            {
                minimum = glm::min(minimum, position);
                maximum = glm::max(maximum, position);
            }
        }
    }
    return {minimum, maximum};
}

// File của chương trình khác (nguồn và giấy phép ở README.md cạnh chúng). Số tam giác lấy từ header của file.
static void TestPlyImportSampleFiles()
{
    struct Sample
    {
        const char* File;
        size_t Triangles; // 0: đám mây điểm
        bool HasCoordinates;
        bool HasColors;
    };
    const Sample samples[] = {
        {"features/ply/cube.ply", 12, false, false}, // 6 tứ giác
        {"features/ply/cube_binary.ply", 12, false, false},
        {"features/ply/cube_binary_header_with_RN_newline.ply", 12, false, false},
        {"features/ply/cube_binary_starts_with_nl.ply", 12, false, false},
        {"features/ply/cube_blender_uv.ply", 12, true, false},
        {"features/ply/cube_blender_uv_meshlab.ply", 12, true, false},
        {"features/ply/float-color.ply", 1, false, true},
        {"features/ply/multi.ply", 2, true, true},
        {"features/ply/points.ply", 0, false, false},
        {"features/ply/tet.ply", 4, false, false},
        {"models/ply/Wuson.ply", 3732, true, false},
    };
    for (const Sample& sample : samples)
    {
        std::cout << "  " << sample.File << "\n";
        const std::string file = ToUtf8(std::filesystem::path(TEST_ASSET_DIR) / sample.File);
        const auto scene = Model::PlySceneImporter().ImportScene(file.c_str(), 1000);
        assert(scene);
        if (sample.Triangles == 0)
        {
            assert(scene->CountMeshes() == 0 && HasWarning(*scene, "point cloud"));
            continue;
        }
        const Model::ImportedMesh& mesh = OnlyMesh(scene);
        assert(mesh.Data.GetIndexCount() == 3 * sample.Triangles);
        assert(mesh.Data.TextureCoordinates.empty() != sample.HasCoordinates);
        assert(mesh.HasVertexColors == sample.HasColors);
        // Đọc lệch một byte trong file nhị phân thì khối bao khác hẳn.
        const auto assimp = Model::AssimpSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        assert(assimp);
        const auto ours = BoundsOf(*scene), theirs = BoundsOf(*assimp);
        assert(Vec3Equal(ours.first, theirs.first) && Vec3Equal(ours.second, theirs.second));
    }
    // Header khai một list cho mỗi đỉnh mà các dòng dữ liệu không có.
    const std::string broken = ToUtf8(std::filesystem::path(TEST_ASSET_DIR) / "features/ply/issue623.ply");
    assert(Model::PlySceneImporter().ImportScene(broken.c_str(), 1000) == nullptr);
    std::cout << "  -> PLY sample files PASS!\n";
}

std::vector<TestCase> GetPlyImportSceneTests()
{
    return {
        {"PlyImportScene", TestPlyImportScene},
        {"PlyImportColors", TestPlyImportColors},
        {"PlyImportCoordinates", TestPlyImportCoordinates},
        {"PlyImportTextureFile", TestPlyImportTextureFile},
        {"PlyImportOwnHeader", TestPlyImportOwnHeader},
        {"PlyImportFactory", TestPlyImportFactory},
        {"PlyImportSampleFiles", TestPlyImportSampleFiles},
        {"PlyImportDroppedData", TestPlyImportDroppedData},
    };
}
