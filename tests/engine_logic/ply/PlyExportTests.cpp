#include "../TestHelpers.hpp"
#include "PlyTestFiles.hpp"
#include "../TestResources.hpp"
#include "../EngineLogicTests.hpp"
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/MeshFlattener.hpp>
#include <Model/Formats/Ply/PlySceneExporter.hpp>
#include <Model/Formats/Ply/PlyWriter.hpp>
#include <iostream>
#include <limits>

namespace
{
    constexpr Model::MeshExportOptions MetersYUp{Model::LengthUnit::Meter, Model::UpAxis::Y};

    // Một node mang một mesh là tam giác (0,0,0) (1,0,0) (0,1,0).
    Model::ImportedScene Triangle()
    {
        Model::ImportedScene scene;
        Model::ImportedMesh& mesh = scene.Nodes.emplace_back().Meshes.emplace_back();
        mesh.Data.Positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
        mesh.Data.Indices = {0, 1, 2};
        return scene;
    }

    // Tam giác có đủ normal, UV và màu đỉnh.
    Model::ImportedScene FullTriangle()
    {
        Model::ImportedScene scene = Triangle();
        Model::ImportedMesh& mesh = scene.Nodes[0].Meshes[0];
        mesh.Data.Normals.assign(3, {0, 0, 1});
        mesh.Data.TextureCoordinates = {{0.25f, 0.75f}, {1, 0}, {0, 1}};
        mesh.Data.Colors = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.4f}};
        mesh.HasVertexColors = true;
        return scene;
    }

    std::filesystem::path EmptyFolder(const std::filesystem::path& name)
    {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / name;
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        return folder;
    }

    // Ghi scene rồi trả về các byte của file.
    std::string ExportPly(const Model::ImportedScene& scene, Model::MeshExportOptions options = MetersYUp)
    {
        const std::filesystem::path folder = EmptyFolder("ip_ply_export");
        const std::filesystem::path file = folder / "model.ply";
        const bool isWritten = Model::PlySceneExporter(options).ExportScene(scene, ToUtf8(file).c_str());
        assert(isWritten);
        std::string bytes = ReadFileBytes(file);
        std::filesystem::remove_all(folder);
        return bytes;
    }

    // Giá trị của một thuộc tính đỉnh trong file.
    std::vector<double> Column(const Model::PlyDocument& document, const char* name)
    {
        const Model::PlyProperty* property = document.Elements.at(0).Find(name);
        assert(property);
        return property->Values;
    }

    bool HasColumn(const Model::PlyDocument& document, const char* name)
    {
        return document.Elements.at(0).Find(name) != nullptr;
    }

    glm::vec3 VectorAt(const Model::PlyDocument& document, size_t vertex, const char* x, const char* y, const char* z)
    {
        return {static_cast<float>(Column(document, x).at(vertex)),
                static_cast<float>(Column(document, y).at(vertex)),
                static_cast<float>(Column(document, z).at(vertex))};
    }

    glm::vec3 PositionAt(const Model::PlyDocument& document, size_t vertex)
    {
        return VectorAt(document, vertex, "x", "y", "z");
    }

    glm::vec3 NormalAt(const Model::PlyDocument& document, size_t vertex)
    {
        return VectorAt(document, vertex, "nx", "ny", "nz");
    }

    // Normal theo chiều đỉnh của mặt thứ face.
    glm::vec3 WindingNormal(const Model::PlyDocument& document, size_t face)
    {
        const std::vector<double>& indices = document.Elements.at(1).Properties.at(0).Values;
        const auto corner = [&](size_t i) {
            return PositionAt(document, static_cast<size_t>(indices.at(3 * face + i)));
        };
        return glm::normalize(glm::cross(corner(1) - corner(0), corner(2) - corner(0)));
    }
}

static void TestPlyExportRoundTrip()
{
    Model::ImportedScene scene = FullTriangle();
    scene.Nodes[0].Position = {1, 2, 3};

    const std::string printed = ExportPly(scene, Model::MeshExportOptions{});
    assert(printed.starts_with("ply\nformat binary_little_endian 1.0\n"));
    assert(printed.find("comment InputProcessor binary PLY unit=mm up=Z\n") != std::string::npos);
    assert(Vec3Equal(PositionAt(ReadPly(printed), 0), {1000, -3000, 2000}));
    assert(Vec3Equal(NormalAt(ReadPly(printed), 0), {0, -1, 0}));
    const std::string meters = ExportPly(scene);
    assert(meters.find("comment InputProcessor binary PLY unit=m up=Y\n") != std::string::npos);
    assert(Vec3Equal(PositionAt(ReadPly(meters), 0), {1, 2, 3}));

    const CoreEngine::MeshData& source = scene.Nodes[0].Meshes[0].Data;
    for (const std::string& bytes : {printed, meters})
    {
        const auto read = ImportPly(bytes);
        assert(read && read->Warnings.empty());
        const CoreEngine::MeshData& data = read->Nodes.at(0).Meshes.at(0).Data;
        assert(data.Positions.size() == 3 && data.Indices == source.Indices);
        for (size_t i = 0; i < 3; ++i)
        {
            assert(Vec3Equal(data.Positions[i], source.Positions[i] + glm::vec3(1, 2, 3)));
            assert(Vec3Equal(data.Normals[i], source.Normals[i]));
            assert(data.TextureCoordinates[i] == source.TextureCoordinates[i]);
            assert(FloatEqual(data.Colors[i].Red, source.Colors[i].Red, 1.0f / 255));
            assert(FloatEqual(data.Colors[i].Green, source.Colors[i].Green, 1.0f / 255));
            assert(FloatEqual(data.Colors[i].Blue, source.Colors[i].Blue, 1.0f / 255));
            assert(FloatEqual(data.Colors[i].Alpha, source.Colors[i].Alpha, 1.0f / 255));
        }
    }
    std::cout << "  -> PLY export round trip PASS!\n";
}

static void TestPlyExportColumns()
{
    const Model::PlyDocument bare = ReadPly(ExportPly(Triangle()));
    assert(bare.Elements.at(0).Count == 3 && bare.Elements.at(1).Count == 1);
    assert(!HasColumn(bare, "nx") && !HasColumn(bare, "s") && !HasColumn(bare, "red"));
    assert(bare.Elements[1].Properties.at(0).Name == "vertex_indices");
    assert(bare.Elements[1].Properties[0].CountType == Model::PlyType::Uint8);
    assert(bare.Elements[1].Properties[0].Type == Model::PlyType::Uint32);

    // Mesh có và không có UV; một mesh thiếu normal. Chỉ số mặt của mesh sau dời theo số đỉnh của mesh trước.
    Model::ImportedScene mixed = FullTriangle();
    mixed.Nodes[0].Meshes.push_back(Triangle().Nodes[0].Meshes[0]);
    const Model::PlyDocument document = ReadPly(ExportPly(mixed));
    assert(document.Elements.at(0).Count == 6 && !HasColumn(document, "nx"));
    assert(Column(document, "s") == (std::vector<double>{0.25, 1, 0, 0, 0, 0}));
    assert(Column(document, "t") == (std::vector<double>{0.75, 0, 1, 0, 0, 0}));
    assert(Column(document, "red") == (std::vector<double>{255, 0, 0, 255, 255, 255}));
    assert(document.Elements[1].Properties[0].Values == (std::vector<double>{0, 1, 2, 3, 4, 5}));

    const auto colorOf = [](const Model::ImportedScene& scene) {
        const Model::PlyDocument written = ReadPly(ExportPly(scene));
        return std::array{
            Column(written, "red")[0],
            Column(written, "green")[0],
            Column(written, "blue")[0],
            Column(written, "alpha")[0]};
    };
    Model::ImportedScene phong = Triangle();
    phong.Nodes[0].Meshes[0].Material.BaseColor = {0.5f, 0.5f, 0.5f, 1.0f};
    assert((colorOf(phong) == std::array<double, 4>{128, 128, 128, 255}));
    Model::ImportedScene pbr = phong;
    pbr.Nodes[0].Meshes[0].Material.Shading = Model::ImportedPbr{};
    assert((colorOf(pbr) == std::array<double, 4>{186, 186, 186, 255}));
    Model::ImportedScene tinted = FullTriangle(); // đỉnh 0 đỏ
    tinted.Nodes[0].Meshes[0].Material.BaseColor = {0.2f, 1.0f, 1.0f, 0.6f};
    assert((colorOf(tinted) == std::array<double, 4>{51, 0, 0, 153}));
    // Vật liệu có màu đỉnh nhưng không dùng (HasVertexColors false) thì không ghi.
    Model::ImportedScene unused = FullTriangle();
    unused.Nodes[0].Meshes[0].HasVertexColors = false;
    assert(!HasColumn(ReadPly(ExportPly(unused)), "red"));
    std::cout << "  -> PLY export columns PASS!\n";
}

static void TestPlyExportTransforms()
{
    // Cha dời và quay 90° quanh Z.
    Model::ImportedScene nested = FullTriangle();
    nested.Nodes.insert(nested.Nodes.begin(), Model::ImportedNode{});
    nested.Nodes[0].Position = {10, 0, 0};
    nested.Nodes[0].Rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 0, 1));
    nested.Nodes[1].Parent = 0;
    assert(Vec3Equal(PositionAt(ReadPly(ExportPly(nested)), 1), {10, 1, 0}));

    // Scale âm: thứ tự đỉnh được đảo, mặt và normal vẫn quay ra cùng phía.
    Model::ImportedScene mirrored = FullTriangle();
    mirrored.Nodes[0].Scale = {-1, 1, 1};
    const Model::PlyDocument flipped = ReadPly(ExportPly(mirrored));
    assert(Vec3Equal(NormalAt(flipped, 0), {0, 0, 1}));
    assert(Vec3Equal(WindingNormal(flipped, 0), {0, 0, 1}));

    // Shear: normal theo ma trận nghịch đảo chuyển vị, vuông góc với mặt đã biến dạng.
    Model::ImportedScene sheared = FullTriangle();
    sheared.Nodes.insert(sheared.Nodes.begin(), Model::ImportedNode{});
    sheared.Nodes[0].Scale = {2, 1, 1};
    sheared.Nodes[1].Parent = 0;
    sheared.Nodes[1].Rotation = glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 1, 0));
    const Model::PlyDocument skew = ReadPly(ExportPly(sheared));
    assert(Vec3Equal(NormalAt(skew, 0), WindingNormal(skew, 0)));

    Model::ImportedScene flat = FullTriangle();
    flat.Nodes[0].Scale = glm::vec3(0.0f);
    assert(NormalAt(ReadPly(ExportPly(flat)), 0) == glm::vec3(0.0f));

    // Node bị ẩn không được ghi.
    Model::ImportedScene hidden = Triangle();
    hidden.Nodes.push_back(Triangle().Nodes[0]);
    hidden.Nodes[1].IsVisible = false;
    assert(ReadPly(ExportPly(hidden)).Elements.at(0).Count == 3);

    // Mesh skin: đỉnh và normal theo khớp, không theo node của mesh.
    Model::ImportedScene skinned = FullTriangle();
    skinned.Nodes[0].Position = {100, 0, 0};
    Model::ImportedNode& joint = skinned.Nodes.emplace_back();
    joint.Rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(1, 0, 0));
    skinned.Skins.push_back({"skin", {1}, {glm::mat4(1.0f)}});
    Model::ImportedMesh& mesh = skinned.Nodes[0].Meshes[0];
    mesh.Skin = 0;
    mesh.Data.JointIndices.assign(3, glm::vec4(0.0f));
    mesh.Data.JointWeights.assign(3, glm::vec4(1.0f, 0.0f, 0.0f, 0.0f));
    const Model::PlyDocument posed = ReadPly(ExportPly(skinned));
    assert(Vec3Equal(PositionAt(posed, 2), {0, 0, 1}));
    assert(Vec3Equal(NormalAt(posed, 2), {0, -1, 0}));
    std::cout << "  -> PLY export transforms PASS!\n";
}

static void TestPlyExportRefused()
{
    const std::filesystem::path folder = EmptyFolder("ip_ply_export_refused");
    const std::filesystem::path file = folder / "model.ply";
    std::ofstream(file, std::ios::binary) << "old";
    const auto isRefused = [&](const Model::ImportedScene& scene, const std::filesystem::path& target) {
        return !Model::PlySceneExporter().ExportScene(scene, ToUtf8(target).c_str());
    };

    assert(isRefused(Model::ImportedScene{}, file));
    Model::ImportedScene hidden = Triangle();
    hidden.Nodes[0].IsVisible = false;
    assert(isRefused(hidden, file));
    Model::ImportedScene infinite = Triangle();
    infinite.Nodes[0].Meshes[0].Data.Positions[1].x = std::numeric_limits<float>::infinity();
    assert(isRefused(infinite, file));
    // Đổi sang mm vượt khoảng của float.
    Model::ImportedScene huge = Triangle();
    huge.Nodes[0].Meshes[0].Data.Positions[1].x = 1e36f;
    assert(isRefused(huge, file));
    // Đỉnh không mặt nào dùng cũng được ghi, nên cũng phải hữu hạn.
    Model::ImportedScene stray = Triangle();
    stray.Nodes[0].Meshes[0].Data.Positions.emplace_back(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f);
    assert(isRefused(stray, file));
    Model::ImportedScene outOfRange = Triangle();
    outOfRange.Nodes[0].Meshes[0].Data.Indices = {0, 1, 3};
    assert(isRefused(outOfRange, file));
    assert(isRefused(Triangle(), folder));

    assert(ReadFileBytes(file) == "old");
    assert(std::distance(std::filesystem::directory_iterator(folder), std::filesystem::directory_iterator()) == 1);
    std::filesystem::remove_all(folder);
    std::cout << "  -> PLY export refused PASS!\n";
}

static void TestPlyExportDropped()
{
    const Model::PlySceneExporter exporter;
    assert(!exporter.HoldsScene());
    assert(exporter.FindDropped(Triangle()).empty());
    // Những gì PLY giữ được không bị báo.
    Model::ImportedScene kept = FullTriangle();
    kept.Nodes[0].Meshes[0].Material.BaseColor = {1, 0, 0, 1};
    assert(exporter.FindDropped(kept).empty());

    Model::ImportedScene scene = FullTriangle();
    Model::ImportedNode& node = scene.Nodes[0];
    node.Name = "lid";
    node.Meshes[0].Material.Sides = Model::FaceSides::Double;
    node.Meshes[0].Skin = 0;
    node.Meshes.push_back(Triangle().Nodes[0].Meshes[0]); // không có normal
    node.Lights.emplace_back();
    node.Camera.emplace();
    Model::ImportedNode hidden = Triangle().Nodes[0];
    hidden.IsVisible = false;
    scene.Nodes.push_back(hidden);
    scene.Animations.emplace_back();
    scene.Skins.push_back({"skin", {0}, {glm::mat4(1.0f)}});
    const std::vector<std::string> dropped = exporter.FindDropped(scene);
    assert(dropped.size() == 8);
    for (const std::string& warning : dropped)
    {
        assert(warning.starts_with("PLY "));
        assert(std::ranges::count(dropped, warning) == 1);
    }

    // Mỗi thay đổi vật liệu dưới đây cho đúng một câu.
    TestTexture texture;
    const std::vector<std::function<void(Model::ImportedMaterial&)>> changes = {
        [](Model::ImportedMaterial& material) { material.Alpha = Model::AlphaMode::Blend; },
        [](Model::ImportedMaterial& material) { material.Shading = Model::ImportedPbr{}; },
        [](Model::ImportedMaterial& material) {
            std::get<Model::ImportedPhong>(material.Shading).Specular = glm::vec3(1.0f);
        },
        [](Model::ImportedMaterial& material) {
            std::get<Model::ImportedPhong>(material.Shading).Emissive = glm::vec3(1.0f);
        },
        [&](Model::ImportedMaterial& material) { material.BaseColorTexture = &texture; },
    };
    for (const auto& change : changes)
    {
        Model::ImportedScene one = Triangle();
        change(one.Nodes[0].Meshes[0].Material);
        const std::vector<std::string> warnings = exporter.FindDropped(one);
        assert(warnings == std::vector<std::string>{"PLY holds no materials or textures beyond the base color"});
    }
    std::cout << "  -> PLY export dropped PASS!\n";
}

static void TestPlyExportOtherReaders()
{
    Model::ImportedScene scene = FullTriangle();
    Model::ImportedNode other = FullTriangle().Nodes[0];
    other.Position = {0, 0, 2};
    scene.Nodes.push_back(other);

    // Thư mục "xuất mô hình".
    const std::filesystem::path folder = EmptyFolder(u8"ip_ply_xu\u1EA5t m\u00F4 h\u00ECnh");
    const std::string file = ToUtf8(folder / "model.ply");
    const bool isWritten = Model::PlySceneExporter(MetersYUp).ExportScene(scene, file.c_str());
    assert(isWritten);
    const auto read = Model::AssimpSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(read);
    std::vector<glm::vec3> positions, normals;
    size_t triangles = 0;
    for (const Model::ImportedNode& node : read->Nodes)
    {
        for (const Model::ImportedMesh& mesh : node.Meshes)
        {
            triangles += mesh.Data.GetIndexCount() / 3;
            positions.insert(positions.end(), mesh.Data.Positions.begin(), mesh.Data.Positions.end());
            normals.insert(normals.end(), mesh.Data.Normals.begin(), mesh.Data.Normals.end());
        }
    }
    assert(triangles == 2 && positions.size() == 6 && normals.size() == 6);
    assert(Vec3Equal(positions[4], {1, 0, 2}));
    assert(Vec3Equal(normals[4], {0, 0, 1}));
    std::filesystem::remove_all(folder);
    std::cout << "  -> PLY export read by other readers PASS!\n";
}

// Xuất file lớn không giữ bộ nhớ thừa.
static void TestPlyExportMemory()
{
    std::string rows;
    for (int i = 0; i < 100; ++i)
    {
        rows += "1\n";
    }
    const Model::PlyDocument document = ReadPly(Ply(
        "ascii",
        "element vertex 100\nproperty float x\nelement face 1\n"
        "property list uchar int vertex_indices\n",
        rows + "3 0 1 2\n"
    ));
    const std::vector<std::byte> bytes = Model::PlyWriter::Write(document);
    assert(bytes.capacity() == bytes.size());

    // Mesh không có skin chỉ cần một ma trận, không phải một cho mỗi đỉnh.
    const Model::ImportedScene scene = FullTriangle();
    const std::vector<Model::FlatMesh> flat = Model::FlattenMeshes(scene);
    assert(flat.size() == 1 && flat[0].Positions.size() == 3 && flat[0].Linear.size() == 1);
    assert(flat[0].LinearOf(2) == glm::mat3(1.0f));
    std::cout << "  -> PLY export memory PASS!\n";
}

// PlyWriter: kiểu số nào đọc lại cũng đúng; list dài quá kiểu đếm và cột thiếu giá trị bị từ chối.
static void TestPlyExportWriterLimits()
{
    using enum Model::PlyType;
    const auto documentOf = [](size_t count, Model::PlyProperty property) {
        Model::PlyDocument document;
        document.Format = Model::PlyFormat::BinaryLittleEndian;
        document.Elements.push_back({"item", count, {std::move(property)}});
        return document;
    };
    const auto written = [](const Model::PlyDocument& document) {
        const std::vector<std::byte> bytes = Model::PlyWriter::Write(document);
        return Model::PlyReader::Read(bytes).Elements.at(0).Properties.at(0).Values;
    };
    const auto isRefused = [](const Model::PlyDocument& document) {
        try
        {
            Model::PlyWriter::Write(document);
            return false;
        }
        catch (const Model::PlyError&)
        {
            return true;
        }
    };

    const std::pair<Model::PlyType, std::vector<double>> columns[] = {
        {Int8, {-128, 127}},
        {Uint8, {0, 255}},
        {Int16, {-32768, 32767}},
        {Uint16, {0, 65535}},
        {Int32, {-2147483648.0, 2147483647.0}},
        {Uint32, {0, 4294967295.0}},
        {Float32, {-0.5, 1.25}},
        {Float64, {0.1, -1e300}},
    };
    for (const auto& [type, values] : columns)
    {
        assert(written(documentOf(2, {"v", type, std::nullopt, values, {}})) == values);
    }

    const auto list = [&](std::uint32_t length) {
        return documentOf(1, {"v", Uint8, Uint8, std::vector<double>(length, 7.0), {0, length}});
    };
    assert(written(list(0)).empty() && written(list(255)).size() == 255);
    assert(isRefused(list(256)));
    assert(isRefused(documentOf(2, {"v", Float32, std::nullopt, {1.0}, {}}))); // thiếu giá trị
    assert(isRefused(documentOf(1, {"v", Uint8, Uint8, {1.0}, {0}})));         // thiếu offset
    assert(isRefused(documentOf(1, {"v", Uint8, Uint8, {1.0}, {0, 2}})));      // offset quá số giá trị
    std::cout << "  -> PLY writer limits PASS!\n";
}

std::vector<TestCase> GetPlyExportTests()
{
    return {
        {"PlyExportWriterLimits", TestPlyExportWriterLimits},
        {"PlyExportRoundTrip", TestPlyExportRoundTrip},
        {"PlyExportColumns", TestPlyExportColumns},
        {"PlyExportTransforms", TestPlyExportTransforms},
        {"PlyExportRefused", TestPlyExportRefused},
        {"PlyExportDropped", TestPlyExportDropped},
        {"PlyExportOtherReaders", TestPlyExportOtherReaders},
        {"PlyExportMemory", TestPlyExportMemory},
    };
}
