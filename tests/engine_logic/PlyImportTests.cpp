#include "TestHelpers.hpp"
#include "PlyTestFiles.hpp"
#include "TestResources.hpp"
#include "EngineLogicTests.hpp"
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/PolygonTriangulator.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <iostream>
#include <limits>

namespace
{
    const std::string OneTriangle =
        "element vertex 3\nproperty float x\nproperty float y\nproperty float z\n"
        "element face 1\nproperty list uchar int vertex_indices\n";
    const std::string OneTriangleAscii = "0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n";

    std::string BinaryTriangle(bool isBigEndian)
    {
        std::string data;
        for (const float value : {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f})
        {
            Append(data, value, isBigEndian);
        }
        Append(data, std::uint8_t{3}, isBigEndian);
        for (const std::int32_t index : {0, 1, 2})
        {
            Append(data, index, isBigEndian);
        }
        return data;
    }

    // Đổi "\n" của mọi dòng trong text thành ending.
    std::string WithEnding(std::string text, const std::string& ending)
    {
        for (size_t at = text.find('\n'); at != std::string::npos; at = text.find('\n', at + ending.size()))
        {
            text.replace(at, 1, ending);
        }
        return text;
    }
}

static void TestPlyImportEncodings()
{
    const Model::PlyDocument ascii = ReadPly(Ply("ascii", OneTriangle, OneTriangleAscii));
    assert(ascii.Format == Model::PlyFormat::Ascii && ascii.Warnings.empty());
    assert(ascii.Elements.size() == 2 && ascii.Elements[0].Name == "vertex" && ascii.Elements[0].Count == 3);
    assert(ascii.Elements[0].Find("x")->Values == (std::vector<double>{0, 1, 0}));
    assert(ascii.Elements[0].Find("w") == nullptr);
    const Model::PlyProperty& indices = *ascii.Elements[1].Find("vertex_indices");
    assert(indices.Offsets == (std::vector<std::uint32_t>{0, 3}));
    assert(indices.Values == (std::vector<double>{0, 1, 2}));
    for (const bool isBig : {false, true})
    {
        const Model::PlyDocument binary =
            ReadPly(Ply(isBig ? "binary_big_endian" : "binary_little_endian", OneTriangle, BinaryTriangle(isBig)));
        assert(binary.Warnings.empty() && SameElements(binary, ascii));
    }
    // Số thực 4 byte trong file chữ được làm tròn như file nhị phân.
    const Model::PlyDocument rounded =
        ReadPly(Ply("ascii", "element vertex 1\nproperty float x\nproperty double y\n", "0.1 0.1\n"));
    assert(rounded.Elements[0].Find("x")->Values[0] == static_cast<double>(0.1f));
    assert(rounded.Elements[0].Find("y")->Values[0] == 0.1);
    std::cout << "  -> PLY encodings PASS!\n";
}

static void TestPlyImportHeader()
{
    using enum Model::PlyType;
    const std::pair<const char*, Model::PlyType> types[] = {
        {"char", Int8},
        {"int8", Int8},
        {"uchar", Uint8},
        {"uint8", Uint8},
        {"short", Int16},
        {"int16", Int16},
        {"ushort", Uint16},
        {"uint16", Uint16},
        {"int", Int32},
        {"int32", Int32},
        {"uint", Uint32},
        {"uint32", Uint32},
        {"float", Float32},
        {"float32", Float32},
        {"double", Float64},
        {"float64", Float64}};
    std::string elements = "element vertex 0\n";
    for (const auto& [name, type] : types)
    {
        elements += std::string("property ") + name + " p_" + name + "\n";
    }
    const Model::PlyDocument named = ReadPly(Ply("ascii", elements, ""));
    for (size_t i = 0; i < std::size(types); ++i)
    {
        assert(named.Elements[0].Properties[i].Type == types[i].second);
    }

    const Model::PlyDocument ascii = ReadPly(Ply("ascii", OneTriangle, OneTriangleAscii));
    const std::string binaryHeader = Ply("binary_little_endian", OneTriangle, "");
    for (const std::string ending : {"\r\n", "\r"})
    {
        assert(SameElements(ReadPly(WithEnding(Ply("ascii", OneTriangle, OneTriangleAscii), ending)), ascii));
        assert(SameElements(ReadPly(WithEnding(binaryHeader, ending) + BinaryTriangle(false)), ascii));
    }
    // Byte đầu của dữ liệu là 0x0A: với dòng kết thúc bằng CR, nó không phải một phần của "end_header".
    const std::string newline =
        WithEnding(Ply("binary_little_endian", "element vertex 1\nproperty uchar x\n", ""), "\r") + "\n";
    assert(ReadPly(newline).Elements[0].Find("x")->Values[0] == 10);

    assert(SameElements(ReadPly("\xEF\xBB\xBF" + Ply("ascii", OneTriangle, OneTriangleAscii)), ascii));
    const Model::PlyDocument padded = ReadPly(Ply("binary_little_endian", OneTriangle, BinaryTriangle(false)) + "\n\n");
    assert(SameElements(padded, ascii) && !padded.Warnings.empty());

    const Model::PlyDocument loose = ReadPly(Ply("ascii", OneTriangle, "\n0 0 0\n\n+1 0 0\n0 1,0 0\n3 0 1 2\n\n"));
    assert(SameElements(loose, ascii) && loose.Warnings.empty());
    const Model::PlyDocument extra = ReadPly(Ply(
        "ascii", "something else\ncomment  hello there \nobj_info x\n" + OneTriangle, "0 0 0 9\n1 0 0\n0 1 0\n3 0 1 2\n"
    ));
    assert(SameElements(extra, ascii) && extra.Warnings.size() == 2);
    assert(extra.Comments == (std::vector<std::string>{"hello there"}));
    std::cout << "  -> PLY header PASS!\n";
}

static void TestPlyImportRefused()
{
    for (const std::string& good :
         {Ply("binary_little_endian", OneTriangle, BinaryTriangle(false)),
          Ply("ascii", OneTriangle, "0 0 0\n1 0 0\n0 1 0\n3 0 1 2")})
    {
        assert(!IsPlyRefused(good));
        for (size_t length = 0; length < good.size(); ++length)
        {
            assert(IsPlyRefused(good.substr(0, length)));
        }
    }
    assert(IsPlyRefused(Ply("ascii", "element vertex 4000000000\nproperty float x\n", "0\n")));
    assert(IsPlyRefused(Ply("binary_little_endian", "element vertex 4000000000\nproperty float x\n", "0000")));
    assert(IsPlyRefused(Ply("ascii", "element vertex 99999999999999999999\nproperty float x\n", "0\n")));
    assert(IsPlyRefused(Ply("ascii", "element vertex 2\n", "")));
    assert(IsPlyRefused(Ply("ascii", "element vertex 1\nproperty half x\n", "0\n")));
    assert(IsPlyRefused(Ply("ascii", "property float x\n", "")));
    assert(IsPlyRefused(Ply("ascii", "element face 1\nproperty list char int vertex_indices\n", "-1\n")));
    assert(IsPlyRefused(Ply("ascii", "element face 1\nproperty list uint int vertex_indices\n", "4000000000 1\n")));
    std::string hugeList;
    Append(hugeList, std::uint32_t{4000000000u}, false);
    assert(
        IsPlyRefused(Ply("binary_little_endian", "element face 1\nproperty list uint int vertex_indices\n", hugeList))
    );
    assert(IsPlyRefused(Ply("ascii", "element vertex 1\nproperty float x\nproperty float y\n", "0\n")));
    assert(IsPlyRefused(Ply("ascii", "element vertex 1\nproperty float x\n", "abc\n")));
    assert(IsPlyRefused("plyx\n"));
    assert(IsPlyRefused("ply\nformat ascii 2.0\nend_header\n"));
    assert(IsPlyRefused("ply\nend_header\n"));
    std::cout << "  -> PLY refused PASS!\n";
}

// Tổng diện tích có dấu (so với normal) của các tam giác, và mọi tam giác phải cùng chiều với đa giác.
static float CheckTriangles(const std::vector<glm::vec3>& corners, const glm::vec3& normal)
{
    const auto triangles = Model::TriangulatePolygon(corners);
    assert(triangles.size() == corners.size() - 2);
    float area = 0.0f;
    for (const auto& triangle : triangles)
    {
        const glm::vec3 cross =
            glm::cross(corners[triangle[1]] - corners[triangle[0]], corners[triangle[2]] - corners[triangle[0]]);
        const float signedArea = glm::dot(cross, normal) / 2.0f;
        assert(signedArea >= 0.0f);
        area += signedArea;
    }
    return area;
}

static void TestPlyImportPolygons()
{
    // Mũi tên lõm: chia quạt từ đỉnh 0 sẽ ra một tam giác lật.
    const std::vector<glm::vec3> arrow{{0, 0, 0}, {2, 1, 0}, {0, 2, 0}, {1, 1, 0}};
    assert(std::abs(CheckTriangles(arrow, {0, 0, 1}) - 1.0f) < 1e-5f);
    const std::vector<glm::vec3> reversed(arrow.rbegin(), arrow.rend());
    assert(std::abs(CheckTriangles(reversed, {0, 0, -1}) - 1.0f) < 1e-5f);
    // Chữ U trong mặt phẳng XZ: diện tích 3 x 3 trừ khe 1 x 2.
    const std::vector<glm::vec3> letter{
        {0, 0, 0}, {0, 0, 3}, {1, 0, 3}, {1, 0, 1}, {2, 0, 1}, {2, 0, 3}, {3, 0, 3}, {3, 0, 0}};
    assert(std::abs(CheckTriangles(letter, {0, 1, 0}) - 7.0f) < 1e-5f);
    // Cạnh có đỉnh giữa (thẳng hàng).
    const std::vector<glm::vec3> square{{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {2, 2, 0}, {0, 2, 0}};
    assert(std::abs(CheckTriangles(square, {0, 0, 1}) - 4.0f) < 1e-5f);

    // Suy biến hoặc tự cắt: vẫn đủ số tam giác, không lặp vô hạn.
    const std::vector<glm::vec3> line{{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {3, 0, 0}};
    assert(Model::TriangulatePolygon(line).size() == 2);
    const std::vector<glm::vec3> bowtie{{0, 0, 0}, {1, 1, 0}, {1, 0, 0}, {0, 1, 0}};
    assert(Model::TriangulatePolygon(bowtie).size() == 2);
    assert(Model::TriangulatePolygon(std::vector<glm::vec3>{{0, 0, 0}, {1, 0, 0}}).empty());
    std::cout << "  -> PLY polygons PASS!\n";
}

namespace
{
    // Hình vuông trong mặt phẳng XY: bốn đỉnh, normal +Z khi withNormals.
    std::string SquareElements(
        const std::string& vertexProperties,
        const std::string& faceProperties = "",
        bool withNormals = true,
        int faces = 2
    )
    {
        return std::string("element vertex 4\nproperty float x\nproperty float y\nproperty float z\n") +
            (withNormals ? "property float nx\nproperty float ny\nproperty float nz\n" : "") + vertexProperties +
            "element face " + std::to_string(faces) + "\nproperty list uchar int vertex_indices\n" + faceProperties;
    }

    // Bốn dòng đỉnh của hình vuông, extra[i] nối vào dòng i.
    std::string SquareVertices(const std::array<std::string, 4>& extra = {}, bool withNormals = true)
    {
        const char* const corners[] = {"0 0 0", "1 0 0", "1 1 0", "0 1 0"};
        std::string rows;
        for (size_t i = 0; i < 4; ++i)
        {
            rows += std::string(corners[i]) + (withNormals ? " 0 0 1 " : " ") + extra[i] + "\n";
        }
        return rows;
    }

    const std::string SquareFaces = "3 0 1 2\n3 0 2 3\n";

    const Model::ImportedMesh& OnlyMesh(const std::unique_ptr<Model::ImportedScene>& scene)
    {
        assert(scene && scene->Nodes.size() == 1 && scene->Nodes[0].Meshes.size() == 1);
        return scene->Nodes[0].Meshes[0];
    }

    glm::vec3 WindingNormalOf(const CoreEngine::MeshData& data, size_t triangle)
    {
        const glm::vec3& a = data.Positions[data.Indices[3 * triangle]];
        return glm::normalize(
            glm::cross(
                data.Positions[data.Indices[3 * triangle + 1]] - a, data.Positions[data.Indices[3 * triangle + 2]] - a
            )
        );
    }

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

static void TestPlyImportBadData()
{
    const auto isRefused = [](const std::string& elements, const std::string& data) {
        return ImportPly(Ply("ascii", elements, data)) == nullptr;
    };
    const std::string points = "element vertex 3\nproperty float x\nproperty float y\nproperty float z\n";
    const std::string rows = "0 0 0\n1 0 0\n0 1 0\n";
    for (const char* face : {"3 0 1 3\n", "3 0 1 -1\n", "3 0 1 1.5\n"})
    {
        assert(isRefused(OneTriangle, rows + face));
    }
    assert(isRefused(points + "element face 1\nproperty list uchar int corners\n", rows + "3 0 1 2\n"));
    assert(isRefused("element vertex 1\nproperty float x\nproperty float y\n", "0 0\n"));
    assert(isRefused("element vertex 0\nproperty float x\nproperty float y\nproperty float z\n", ""));
    assert(isRefused("element point 1\nproperty float x\n", "0\n"));
    assert(ImportPly("not a ply file") == nullptr);
    assert(Model::PlySceneImporter().ImportScene("no/such/file.ply", 10) == nullptr);

    // Đỉnh NaN: bỏ các mặt dùng nó; không còn mặt nào thì từ chối.
    const std::string broken = "0 0 0 0 0 1\n1 0 0 0 0 1\n1 1 0 0 0 1\nnan 1 0 0 0 1\n";
    const auto rest = ImportPly(Ply("ascii", SquareElements(""), broken + SquareFaces));
    assert(OnlyMesh(rest).Data.Positions.size() == 3 && HasWarning(*rest, "not a finite number"));
    assert(isRefused(SquareElements("", "", true, 1), broken + "3 0 2 3\n"));

    const auto thin = ImportPly(Ply("ascii", SquareElements(""), SquareVertices() + "3 0 1 2\n2 0 3\n"));
    assert(OnlyMesh(thin).Data.Indices.size() == 3 && HasWarning(*thin, "fewer than three"));
    assert(HasWarning(*thin, "no face uses"));

    const auto cloud = ImportPly(Ply("ascii", points, rows));
    assert(cloud && cloud->Nodes.size() == 1 && cloud->Nodes[0].Meshes.empty());
    assert(HasWarning(*cloud, "point cloud"));

    const auto extra = ImportPly(Ply(
        "ascii",
        "element vertex 3\nproperty float x\nproperty float y\nproperty float z\nproperty float quality\n"
        "element face 1\nproperty list uchar int vertex_indices\nproperty int flags\n"
        "element edge 1\nproperty int vertex1\nelement material 1\nproperty uchar red\nelement empty 0\n",
        "0 0 0 1\n1 0 0 1\n0 1 0 1\n3 0 1 2 0\n0\n255\n"
    ));
    assert(extra && HasWarning(*extra, "quality") && HasWarning(*extra, "flags"));
    assert(HasWarning(*extra, "'edge'") && HasWarning(*extra, "'material'") && !HasWarning(*extra, "'empty'"));
    std::cout << "  -> PLY bad data PASS!\n";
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

static void TestPlyImportShapes()
{
    const std::string vertices = "element vertex 7\nproperty float x\nproperty float y\nproperty float z\n";
    const std::string strips = "element tristrips 1\nproperty list int int vertex_indices\n";
    const std::string rows = "0 0 0\n1 0 0\n0 1 0\n1 1 0\n2 0 0\n3 0 0\n2 1 0\n";
    const auto strip = ImportPly(Ply("ascii", vertices + strips, rows + "8 0 1 2 3 -1 4 5 6\n"));
    const CoreEngine::MeshData& data = OnlyMesh(strip).Data;
    assert(data.Indices.size() == 9 && strip->Warnings.empty());
    for (size_t i = 0; i < 3; ++i)
    {
        assert(Vec3Equal(WindingNormalOf(data, i), {0, 0, 1}));
    }
    const auto joined = ImportPly(Ply("ascii", vertices + strips, rows + "4 0 1 2 2\n"));
    assert(OnlyMesh(joined).Data.Indices.size() == 3);
    assert(ImportPly(Ply("ascii", vertices + strips, rows + "3 0 1 -2\n")) == nullptr);
    assert(ImportPly(Ply("ascii", vertices + strips, rows + "3 0 1 7\n")) == nullptr);

    // Mặt lõm: cả hai tam giác cùng quay về +Z.
    const auto arrow = ImportPly(
        Ply("ascii", SquareElements("", "", true, 1), "0 0 0 0 0 1\n2 1 0 0 0 1\n0 2 0 0 0 1\n1 1 0 0 0 1\n4 0 1 2 3\n")
    );
    assert(OnlyMesh(arrow).Data.Indices.size() == 6);
    for (size_t i = 0; i < 2; ++i)
    {
        assert(Vec3Equal(WindingNormalOf(OnlyMesh(arrow).Data, i), {0, 0, 1}));
    }
    std::cout << "  -> PLY shapes PASS!\n";
}

// Số mà chương trình khác ghi (MSVC cũ in NaN là "1.#QNAN") không làm cả file bị từ chối.
static void TestPlyImportUnusualNumbers()
{
    const std::string elements =
        "element vertex 4\nproperty float x\nproperty float y\nproperty float z\n"
        "element face 2\nproperty list uchar int vertex_indices\n";
    for (const char* value : {"1.#QNAN", "-1.#IND", "1.#QNAN0", "-1.#IND00", "1.#INF", "-1.#INF00", "1e400", "-1e400"})
    {
        // Đỉnh thứ tư không hữu hạn: chỉ mặt dùng nó bị bỏ.
        const std::string rows = "0 0 0\n1 0 0\n0 1 0\n" + std::string(value) + " 1 0\n3 0 1 2\n3 0 2 3\n";
        const auto scene = ImportPly(Ply("ascii", elements, rows));
        assert(OnlyMesh(scene).Data.Indices.size() == 3 && HasWarning(*scene, "not a finite number"));
    }
    const Model::PlyDocument tiny =
        ReadPly(Ply("ascii", "element vertex 1\nproperty double x\nproperty double y\n", "1e-400 -0.5e-400\n"));
    assert(tiny.Elements[0].Find("x")->Values[0] == 0.0 && tiny.Elements[0].Find("y")->Values[0] == 0.0);
    for (const char* junk : {"1.#QNAX", "#QNAN", "1e400x", "1.#"})
    {
        assert(IsPlyRefused(Ply("ascii", "element vertex 1\nproperty float x\n", std::string(junk) + "\n")));
    }
    std::cout << "  -> PLY unusual numbers PASS!\n";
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

// Giá trị của thuộc tính không dùng đến không được lưu (Gaussian splat có hàng chục thuộc tính mỗi điểm).
static void TestPlyImportSkippedValues()
{
    const Model::PlyPropertyFilter onlyPositions = [](std::string_view element, std::string_view property) {
        return element == "vertex" && (property == "x" || property == "y" || property == "z");
    };
    const std::string elements =
        "element vertex 2\nproperty float x\nproperty float f_dc_0\nproperty list uchar uchar extra\n"
        "property float y\nproperty float z\nelement edge 1\nproperty int vertex1\n";
    std::string binary;
    for (const float first : {1.0f, 4.0f})
    {
        Append(binary, first, false);
        Append(binary, 9.0f, false);
        Append(binary, std::uint8_t{2}, false);
        Append(binary, std::uint16_t{0x0707}, false);
        Append(binary, first + 1.0f, false);
        Append(binary, first + 2.0f, false);
    }
    Append(binary, std::int32_t{5}, false);
    for (const std::string& bytes :
         {Ply("binary_little_endian", elements, binary),
          Ply("ascii", elements, "1 junk 2 a b 2 3\n4 9 2 7 7 5 6\n5\n")})
    {
        const Model::PlyDocument document =
            Model::PlyReader::Read(std::as_bytes(std::span(bytes.data(), bytes.size())), onlyPositions);
        const Model::PlyElement& vertex = document.Elements[0];
        assert(document.Warnings.empty() && vertex.Properties.size() == 5);
        assert(vertex.Find("x")->Values == (std::vector<double>{1, 4}));
        assert(vertex.Find("y")->Values == (std::vector<double>{2, 5}));
        assert(vertex.Find("z")->Values == (std::vector<double>{3, 6}));
        assert(vertex.Find("f_dc_0")->Values.empty() && vertex.Find("extra")->Values.empty());
        assert(document.Elements[1].Find("vertex1")->Values.empty());
    }
    // Importer không lưu cột lạ, nên chữ trong đó không làm hỏng file.
    const auto splat = ImportPly(Ply(
        "ascii",
        "element vertex 1\nproperty float x\nproperty float y\nproperty float z\nproperty float f_dc_0\n",
        "0 0 0 junk\n"
    ));
    assert(splat && HasWarning(*splat, "f_dc_0") && HasWarning(*splat, "point cloud"));
    std::cout << "  -> PLY skipped values PASS!\n";
}

// Đa giác lõm quá nhiều đỉnh chia quạt và có cảnh báo, không chia tai (thời gian tăng theo bình phương).
static void TestPlyImportHugePolygon()
{
    constexpr int Corners = 10001;
    std::vector<glm::vec3> ring;
    std::string rows, face = std::to_string(Corners);
    for (int i = 0; i < Corners; ++i)
    {
        const float angle = 6.2831853f * static_cast<float>(i) / Corners;
        const float radius = i == 0 ? 10.0f : 1000.0f; // một đỉnh lõm vào
        ring.emplace_back(radius * std::cos(angle), radius * std::sin(angle), 0.0f);
        rows += std::to_string(ring.back().x) + " " + std::to_string(ring.back().y) + " 0\n";
        face += " " + std::to_string(i);
    }
    bool isTooLarge = false;
    assert(Model::TriangulatePolygon(ring, &isTooLarge).size() == Corners - 2 && isTooLarge);
    const std::vector<glm::vec3> arrow{{0, 0, 0}, {2, 1, 0}, {0, 2, 0}, {1, 1, 0}};
    isTooLarge = false;
    assert(Model::TriangulatePolygon(arrow, &isTooLarge).size() == 2 && !isTooLarge);

    const auto scene = ImportPly(Ply(
        "ascii",
        "element vertex " + std::to_string(Corners) +
            "\nproperty float x\nproperty float y\nproperty float z\nelement face 1\n"
            "property list uint int vertex_indices\n",
        rows + face + "\n"
    ));
    assert(OnlyMesh(scene).Data.Indices.size() == 3 * (Corners - 2) && HasWarning(*scene, "as a fan"));
    std::cout << "  -> PLY huge polygon PASS!\n";
}

// File có cả face lẫn tristrips, hai bộ tên UV, hai element vertex.
static void TestPlyImportMixedElements()
{
    const auto both = ImportPly(Ply(
        "ascii",
        SquareElements("", "", true, 1) + "element tristrips 1\nproperty list int int vertex_indices\n",
        SquareVertices() + "3 0 1 2\n3 0 2 3\n"
    ));
    assert(OnlyMesh(both).Data.Indices.size() == 6 && both->Warnings.empty());

    const auto twoSets = ImportPly(Ply(
        "ascii",
        SquareElements("property float s\nproperty float t\nproperty float u\nproperty float v\n"),
        SquareVertices({"0 0 1 1", "1 0 1 1", "1 1 1 1", "0 1 1 1"}) + SquareFaces
    ));
    assert(OnlyMesh(twoSets).Data.TextureCoordinates.at(1) == glm::vec2(1.0f, 0.0f));
    assert(HasWarning(*twoSets, "not read: u, v"));

    const auto twice = ImportPly(Ply(
        "ascii", SquareElements("") + "element vertex 1\nproperty float x\n", SquareVertices() + SquareFaces + "5\n"
    ));
    assert(OnlyMesh(twice).Data.Positions.size() == 4 && HasWarning(*twice, "element 'vertex' is not read"));
    std::cout << "  -> PLY mixed elements PASS!\n";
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

// Số nguyên có dấu và không dấu ở hai đầu khoảng, hai thứ tự byte; list ở chỗ cần một số thì không dùng được.
static void TestPlyImportBinaryTypes()
{
    const std::string elements =
        "element item 1\nproperty char a\nproperty uchar b\nproperty short c\nproperty ushort d\n"
        "property int e\nproperty uint f\nproperty float g\nproperty double h\n";
    for (const bool isBig : {false, true})
    {
        std::string data;
        Append(data, std::int8_t{-128}, isBig);
        Append(data, std::uint8_t{255}, isBig);
        Append(data, std::int16_t{-32768}, isBig);
        Append(data, std::uint16_t{65535}, isBig);
        Append(data, std::int32_t{-2}, isBig);
        Append(data, std::uint32_t{4000000000u}, isBig);
        Append(data, -0.5f, isBig);
        Append(data, 1e300, isBig);
        const Model::PlyDocument document =
            ReadPly(Ply(isBig ? "binary_big_endian" : "binary_little_endian", elements, data));
        const double expected[] = {-128, 255, -32768, 65535, -2, 4000000000.0, -0.5, 1e300};
        for (size_t i = 0; i < std::size(expected); ++i)
        {
            assert(document.Elements.at(0).Properties.at(i).Values.at(0) == expected[i]);
        }
    }

    const auto listed = ImportPly(
        Ply("ascii", "element vertex 1\nproperty list uchar float x\nproperty float y\nproperty float z\n", "1 0 0 0\n")
    );
    assert(listed == nullptr);
    std::cout << "  -> PLY binary types PASS!\n";
}

std::vector<TestCase> GetPlyImportTests()
{
    return {
        {"PlyImportBinaryTypes", TestPlyImportBinaryTypes},
        {"PlyImportEncodings", TestPlyImportEncodings},
        {"PlyImportHeader", TestPlyImportHeader},
        {"PlyImportRefused", TestPlyImportRefused},
        {"PlyImportPolygons", TestPlyImportPolygons},
        {"PlyImportScene", TestPlyImportScene},
        {"PlyImportBadData", TestPlyImportBadData},
        {"PlyImportColors", TestPlyImportColors},
        {"PlyImportCoordinates", TestPlyImportCoordinates},
        {"PlyImportShapes", TestPlyImportShapes},
        {"PlyImportTextureFile", TestPlyImportTextureFile},
        {"PlyImportOwnHeader", TestPlyImportOwnHeader},
        {"PlyImportFactory", TestPlyImportFactory},
        {"PlyImportSampleFiles", TestPlyImportSampleFiles},
        {"PlyImportUnusualNumbers", TestPlyImportUnusualNumbers},
        {"PlyImportDroppedData", TestPlyImportDroppedData},
        {"PlyImportSkippedValues", TestPlyImportSkippedValues},
        {"PlyImportHugePolygon", TestPlyImportHugePolygon},
        {"PlyImportMixedElements", TestPlyImportMixedElements},
    };
}
