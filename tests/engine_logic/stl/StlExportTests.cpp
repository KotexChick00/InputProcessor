#include "../TestHelpers.hpp"
#include "StlTestFiles.hpp"
#include "../EngineLogicTests.hpp"
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/Stl/StlSceneExporter.hpp>
#include <iostream>
#include <limits>

namespace
{
    constexpr Model::StlExportOptions MetersYUp{Model::StlLengthUnit::Meter, Model::StlUpAxis::Y};

    // Một node mang một mesh là tam giác (0,0,0) (1,0,0) (0,1,0).
    Model::ImportedScene Triangle()
    {
        Model::ImportedScene scene;
        Model::ImportedMesh& mesh = scene.Nodes.emplace_back().Meshes.emplace_back();
        mesh.Data.Positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
        mesh.Data.Indices = {0, 1, 2};
        return scene;
    }

    // Thư mục tạm riêng của một test, rỗng.
    std::filesystem::path EmptyFolder(const char* name)
    {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / name;
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        return folder;
    }

    size_t CountEntries(const std::filesystem::path& folder)
    {
        return static_cast<size_t>(
            std::distance(std::filesystem::directory_iterator(folder), std::filesystem::directory_iterator())
        );
    }

    // Ghi scene rồi trả về các byte của file.
    std::string Export(const Model::ImportedScene& scene, Model::StlExportOptions options = {})
    {
        const std::filesystem::path folder = EmptyFolder("ip_stl_export");
        const std::filesystem::path file = folder / "model.stl";
        const bool isWritten = Model::StlSceneExporter(options).ExportScene(scene, ToUtf8(file).c_str());
        assert(isWritten);
        std::string bytes = ReadFileBytes(file);
        std::filesystem::remove_all(folder);
        return bytes;
    }

    std::vector<Model::StlTriangle> Triangles(const std::string& bytes)
    {
        return Model::StlReader::Read(StlBytes(bytes)).Solids.at(0).Triangles;
    }

    glm::vec3 WindingNormal(const Model::StlTriangle& triangle)
    {
        const auto& v = triangle.Vertices;
        return glm::normalize(glm::cross(v[1] - v[0], v[2] - v[0]));
    }
}

static void TestStlExportUnitsAndAxis()
{
    Model::ImportedScene scene = Triangle();
    scene.Nodes[0].Position = {1, 2, 3};

    const std::string printed = Export(scene);
    assert(printed.size() == 84 + 50);
    assert(printed.starts_with("InputProcessor binary STL unit=mm up=Z"));
    const Model::StlTriangle first = Triangles(printed)[0];
    assert(Vec3Equal(first.Vertices[0], {1000, -3000, 2000}));
    assert(Vec3Equal(first.Normal, {0, -1, 0}));
    assert(first.Attribute == 0);

    const std::string meters = Export(scene, MetersYUp);
    assert(Vec3Equal(Triangles(meters)[0].Vertices[0], {1, 2, 3}));
    assert(Vec3Equal(Triangles(meters)[0].Normal, {0, 0, 1}));

    for (const std::string& bytes : {printed, meters})
    {
        const auto read = ImportStl(bytes);
        assert(read && Vec3Equal(read->Nodes[0].Meshes[0].Data.Positions[0], {1, 2, 3}));
        assert(Vec3Equal(read->Nodes[0].Meshes[0].Data.Normals[0], {0, 0, 1}));
    }
    std::cout << "  -> STL export units and axis PASS!\n";
}

static void TestStlExportTransforms()
{
    const auto second = [](const Model::ImportedScene& scene) {
        return Triangles(Export(scene, MetersYUp))[0];
    };

    // Cha dời, con scale.
    Model::ImportedScene nested = Triangle();
    nested.Nodes.insert(nested.Nodes.begin(), Model::ImportedNode{});
    nested.Nodes[0].Position = {10, 0, 0};
    nested.Nodes[1].Parent = 0;
    nested.Nodes[1].Scale = glm::vec3(2.0f);
    assert(Vec3Equal(second(nested).Vertices[1], {12, 0, 0}));

    // Định thức âm: thứ tự đỉnh được đảo, mặt vẫn quay ra cùng phía.
    Model::ImportedScene mirrored = Triangle();
    mirrored.Nodes[0].Scale = {-1, 1, 1};
    const Model::StlTriangle flipped = second(mirrored);
    assert(Vec3Equal(flipped.Normal, {0, 0, 1}));
    assert(Vec3Equal(WindingNormal(flipped), flipped.Normal));

    // Xoay dưới scale không đều: đỉnh theo tích ma trận, không theo TRS ghép.
    nested.Nodes[0].Position = {0, 0, 0};
    nested.Nodes[0].Rotation = glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 0, 1));
    nested.Nodes[0].Scale = {2, 1, 1};
    nested.Nodes[1].Scale = glm::vec3(1.0f);
    nested.Nodes[1].Rotation = glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 0, 1));
    const float side = std::sqrt(0.5f);
    // (1,0,0) xoay 45° thành (s,s,0), nhân scale cha (2s,s,0), xoay 45°.
    assert(Vec3Equal(second(nested).Vertices[1], {side * (2 * side - side), side * (2 * side + side), 0}));

    Model::ImportedScene flat = Triangle();
    flat.Nodes[0].Scale = glm::vec3(0.0f);
    assert(second(flat).Normal == glm::vec3(0.0f));

    // Node bị ẩn: cả cây con không được ghi.
    Model::ImportedScene hidden = Triangle();
    for (const int parent : {-1, 1})
    {
        Model::ImportedNode node = Triangle().Nodes[0];
        node.Parent = parent;
        node.IsVisible = parent != -1;
        node.Position = {5, 5, 5};
        hidden.Nodes.push_back(node);
    }
    assert(Triangles(Export(hidden, MetersYUp)).size() == 1);

    // Mesh skin: đỉnh theo khớp, không theo node của mesh.
    Model::ImportedScene skinned = Triangle();
    skinned.Nodes[0].Position = {100, 0, 0};
    Model::ImportedNode& joint = skinned.Nodes.emplace_back();
    joint.Rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 0, 1));
    skinned.Skins.push_back({"skin", {1}, {glm::mat4(1.0f)}});
    Model::ImportedMesh& mesh = skinned.Nodes[0].Meshes[0];
    mesh.Skin = 0;
    mesh.Data.JointIndices.assign(3, glm::vec4(0.0f));
    mesh.Data.JointWeights.assign(3, glm::vec4(1.0f, 0.0f, 0.0f, 0.0f));
    assert(Vec3Equal(second(skinned).Vertices[1], {0, 1, 0}));
    std::cout << "  -> STL export transforms PASS!\n";
}

static void TestStlExportRefused()
{
    const std::filesystem::path folder = EmptyFolder("ip_stl_export_refused");
    const std::filesystem::path file = folder / "model.stl";
    std::ofstream(file, std::ios::binary) << "old";
    const auto isRefused = [&](const Model::ImportedScene& scene, const std::filesystem::path& target) {
        return !Model::StlSceneExporter().ExportScene(scene, ToUtf8(target).c_str());
    };

    assert(isRefused(Model::ImportedScene{}, file));
    Model::ImportedScene hidden = Triangle();
    hidden.Nodes[0].IsVisible = false;
    assert(isRefused(hidden, file));
    Model::ImportedScene infinite = Triangle();
    infinite.Nodes[0].Meshes[0].Data.Positions[1].x = std::numeric_limits<float>::infinity();
    assert(isRefused(infinite, file));
    Model::ImportedScene outOfRange = Triangle();
    outOfRange.Nodes[0].Meshes[0].Data.Indices = {0, 1, 3};
    assert(isRefused(outOfRange, file));
    assert(isRefused(Triangle(), folder));

    assert(ReadFileBytes(file) == "old");
    assert(CountEntries(folder) == 1);
    std::filesystem::remove_all(folder);
    std::cout << "  -> STL export refused PASS!\n";
}

static void TestStlExportOverwrite()
{
    const std::filesystem::path folder = EmptyFolder("ip_stl_export_overwrite");
    const std::string file = ToUtf8(folder / "model.stl");
    const bool isFirstWritten = Model::StlSceneExporter().ExportScene(Triangle(), file.c_str());
    const bool isSecondWritten = Model::StlSceneExporter().ExportScene(Triangle(), file.c_str());
    assert(isFirstWritten && isSecondWritten);
    assert(CountEntries(folder) == 1);
    std::filesystem::remove_all(folder);
    std::cout << "  -> STL export overwrite PASS!\n";
}

static void TestStlExportDropped()
{
    const Model::StlSceneExporter exporter;
    assert(exporter.FindDropped(Triangle()).empty());

    Model::ImportedScene scene = Triangle();
    Model::ImportedNode& node = scene.Nodes[0];
    node.Meshes[0].Material.BaseColor = {1, 0, 0, 1};
    node.Meshes[0].HasVertexColors = true;
    node.Meshes[0].Skin = 0;
    node.Meshes.push_back(Triangle().Nodes[0].Meshes[0]);
    node.Lights.emplace_back();
    node.Camera.emplace();
    Model::ImportedNode hidden = Triangle().Nodes[0];
    hidden.IsVisible = false;
    scene.Nodes.push_back(hidden);
    scene.Animations.emplace_back();
    scene.Skins.push_back({"skin", {0}, {glm::mat4(1.0f)}});
    const std::vector<std::string> dropped = exporter.FindDropped(scene);
    assert(dropped.size() == 8);
    assert(std::ranges::count(dropped, "STL holds no lights") == 1);
    std::cout << "  -> STL export dropped PASS!\n";
}

// Tên, cây node, normal mượt, toạ độ texture và vẽ hai mặt cũng không vào được STL.
static void TestStlExportDroppedShape()
{
    const Model::StlSceneExporter exporter;
    const auto dropped = [&](const Model::ImportedScene& scene) {
        return exporter.FindDropped(scene);
    };
    const auto only = [&](const Model::ImportedScene& scene, const char* message) {
        return dropped(scene) == std::vector<std::string>{message};
    };
    const char* tree = "STL has no scene tree: the meshes are written as one solid without names";

    Model::ImportedScene named = Triangle();
    named.Nodes[0].Name = "lid";
    assert(only(named, tree));

    Model::ImportedScene nested = Triangle();
    nested.Nodes.insert(nested.Nodes.begin(), Model::ImportedNode{});
    nested.Nodes[1].Parent = 0;
    assert(only(nested, tree));

    Model::ImportedScene flat = Triangle();
    flat.Nodes[0].Meshes[0].Data.Normals.assign(3, {0, 0, 1});
    assert(dropped(flat).empty());
    flat.Nodes[0].Meshes[0].Data.Normals[1] = {1, 0, 0};
    assert(only(flat, "STL holds one normal per triangle: smooth shading is not written"));

    Model::ImportedScene mapped = Triangle();
    mapped.Nodes[0].Meshes[0].Data.TextureCoordinates.assign(3, {0, 0});
    assert(only(mapped, "STL holds no texture coordinates"));

    Model::ImportedScene sided = Triangle();
    sided.Nodes[0].Meshes[0].Material.Sides = Model::FaceSides::Double;
    assert(only(sided, "STL holds no materials or textures"));
    std::cout << "  -> STL export dropped shape PASS!\n";
}

static void TestStlExportReadByAssimp()
{
    Model::ImportedScene scene = Triangle();
    Model::ImportedNode other = Triangle().Nodes[0];
    other.Position = {0, 0, 2};
    scene.Nodes.push_back(other);

    const std::filesystem::path folder = EmptyFolder("ip_stl_export_assimp");
    const std::string file = ToUtf8(folder / "model.stl");
    const bool isWritten = Model::StlSceneExporter(MetersYUp).ExportScene(scene, file.c_str());
    assert(isWritten);
    const auto read = Model::AssimpSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(read);
    std::vector<glm::vec3> positions, normals;
    for (const Model::ImportedNode& node : read->Nodes)
    {
        for (const Model::ImportedMesh& mesh : node.Meshes)
        {
            positions.insert(positions.end(), mesh.Data.Positions.begin(), mesh.Data.Positions.end());
            normals.insert(normals.end(), mesh.Data.Normals.begin(), mesh.Data.Normals.end());
        }
    }
    const std::vector<glm::vec3> expected = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 2}, {1, 0, 2}, {0, 1, 2}};
    assert(positions.size() == expected.size() && normals.size() == expected.size());
    for (size_t i = 0; i < expected.size(); ++i)
    {
        assert(Vec3Equal(positions[i], expected[i]));
        assert(Vec3Equal(normals[i], {0, 0, 1}));
    }
    std::filesystem::remove_all(folder);
    std::cout << "  -> STL export read by Assimp PASS!\n";
}

// Đơn vị và trục nào cũng đọc lại đúng chỗ; đổi sang mm vượt khoảng của float thì từ chối.
static void TestStlExportLimits()
{
    Model::ImportedScene placed = Triangle();
    placed.Nodes[0].Position = {1, 2, 3};
    for (const Model::StlLengthUnit unit : {Model::StlLengthUnit::Meter, Model::StlLengthUnit::Millimeter})
    {
        for (const Model::StlUpAxis up : {Model::StlUpAxis::Y, Model::StlUpAxis::Z})
        {
            const auto read = ImportStl(Export(placed, {unit, up}));
            assert(read && Vec3Equal(read->Nodes[0].Meshes[0].Data.Positions[1], {2, 2, 3}));
            assert(Vec3Equal(read->Nodes[0].Meshes[0].Data.Normals[0], {0, 0, 1}));
        }
    }

    Model::ImportedScene huge = Triangle();
    huge.Nodes[0].Meshes[0].Data.Positions[1].x = 1e36f;
    assert(Triangles(Export(huge, MetersYUp))[0].Vertices[1].x == 1e36f);
    const std::filesystem::path folder = EmptyFolder("ip_stl_export_limits");
    const bool isWritten = Model::StlSceneExporter().ExportScene(huge, ToUtf8(folder / "model.stl").c_str());
    assert(!isWritten && CountEntries(folder) == 0);
    std::filesystem::remove_all(folder);

    // Tam giác rất nhỏ vẫn có normal đơn vị.
    Model::ImportedScene tiny = Triangle();
    for (glm::vec3& position : tiny.Nodes[0].Meshes[0].Data.Positions)
    {
        position *= 1e-25f;
    }
    assert(Vec3Equal(Triangles(Export(tiny, MetersYUp))[0].Normal, {0, 0, 1}));
    std::cout << "  -> STL export limits PASS!\n";
}

std::vector<TestCase> GetStlExportTests()
{
    return {
        {"StlExportLimits", TestStlExportLimits},
        {"StlExportUnitsAndAxis", TestStlExportUnitsAndAxis},
        {"StlExportTransforms", TestStlExportTransforms},
        {"StlExportRefused", TestStlExportRefused},
        {"StlExportOverwrite", TestStlExportOverwrite},
        {"StlExportDropped", TestStlExportDropped},
        {"StlExportDroppedShape", TestStlExportDroppedShape},
        {"StlExportReadByAssimp", TestStlExportReadByAssimp},
    };
}
