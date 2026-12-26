#include "../TestHelpers.hpp"
#include "../EngineLogicTests.hpp"
#include <Model/Formats/AsciiNumber.hpp>
#include <Model/Formats/MeshFlattener.hpp>
#include <Model/Formats/PendingFiles.hpp>
#include <Model/Formats/ReadFileBytes.hpp>
#include <Model/Utf8Path.hpp>
#include <iostream>
#include <limits>

namespace
{
    // Thư mục tạm riêng của một test, rỗng.
    std::filesystem::path EmptyHelperFolder(const char* name)
    {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / name;
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        return folder;
    }

    size_t CountFolderEntries(const std::filesystem::path& folder)
    {
        return static_cast<size_t>(
            std::distance(std::filesystem::directory_iterator(folder), std::filesystem::directory_iterator())
        );
    }

    std::span<const std::byte> AsBytes(std::string_view text)
    {
        return std::as_bytes(std::span(text.data(), text.size()));
    }

    void WriteText(const std::filesystem::path& file, const std::string& text)
    {
        std::ofstream(file, std::ios::binary) << text;
    }

    bool IsCommitRefused(Model::PendingFiles& files)
    {
        try
        {
            files.Commit();
            return false;
        }
        catch (const Model::FileError&)
        {
            return true;
        }
    }

    bool IsAddRefused(Model::PendingFiles& files, const std::filesystem::path& target)
    {
        try
        {
            files.Add(target, AsBytes("x"));
            return false;
        }
        catch (const Model::FileError&)
        {
            return true;
        }
    }

    // Một node mang một mesh là tam giác (0,0,0) (1,0,0) (0,1,0).
    Model::ImportedNode TriangleNode()
    {
        Model::ImportedNode node;
        Model::ImportedMesh& mesh = node.Meshes.emplace_back();
        mesh.Data.Positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
        mesh.Data.Indices = {0, 1, 2};
        return node;
    }

    bool IsFlattenRefused(const Model::ImportedScene& scene)
    {
        try
        {
            Model::FlattenMeshes(scene);
            return false;
        }
        catch (const Model::FlattenError&)
        {
            return true;
        }
    }
}

static void TestFormatHelperNumbers()
{
    using Model::ParseLenientNumber;
    using Model::ParseNumber;
    assert(ParseNumber("1") == 1.0 && ParseNumber("+1.5") == 1.5 && ParseNumber("1,5") == 1.5);
    assert(ParseNumber("-2e3") == -2000.0 && ParseNumber(".5") == 0.5);
    for (const char* junk : {"", "+", "-", "abc", "1.5x", " 1", "1 ", "1,000.5", "++1", "+-1", "0x10"})
    {
        assert(!ParseNumber(junk));
    }
    // Hai dấu thì không phải số, cả với cách viết của chương trình cũ và số ngoài khoảng.
    for (const char* junk : {"+-1", "+-1.#INF", "+-1e999", "++1"})
    {
        assert(!ParseLenientNumber(junk));
    }
    const double infinity = std::numeric_limits<double>::infinity();
    assert(ParseLenientNumber("1e999") == infinity && ParseLenientNumber("-1e999") == -infinity);
    assert(ParseLenientNumber("1e-999") == 0.0 && ParseLenientNumber("+1.#INF") == infinity);

    const float floatInfinity = std::numeric_limits<float>::infinity();
    const float largest = std::numeric_limits<float>::max();
    assert(Model::NarrowToFloat(1e39) == floatInfinity && Model::NarrowToFloat(-1e39) == -floatInfinity);
    assert(Model::NarrowToFloat(static_cast<double>(largest)) == largest && Model::NarrowToFloat(1e-50) == 0.0f);
    assert(std::isnan(Model::NarrowToFloat(std::numeric_limits<double>::quiet_NaN())));
    std::cout << "  -> Format numbers PASS!\n";
}

static void TestFormatHelperNames()
{
    using Model::NameToUtf8;
    // UTF-8 hợp lệ giữ nguyên, kể cả ở hai đầu khoảng.
    for (const char* valid : {"", "abc", "c\xE1\xBA\xA3nh", "\xED\x9F\xBF", "\xF4\x8F\xBF\xBF"})
    {
        assert(NameToUtf8(valid) == valid);
    }
    // Không phải UTF-8: mỗi byte là một ký tự Latin-1.
    assert(NameToUtf8("caf\xE9") == "caf\xC3\xA9");
    assert(NameToUtf8("\xC3") == "\xC3\x83");                                     // thiếu byte sau
    assert(NameToUtf8("\xC0\xAF") == "\xC3\x80\xC2\xAF");                         // dạng dài thừa
    assert(NameToUtf8("\xED\xA0\x80") == "\xC3\xAD\xC2\xA0\xC2\x80");             // surrogate
    assert(NameToUtf8("\xF4\x90\x80\x80") == "\xC3\xB4\xC2\x90\xC2\x80\xC2\x80"); // quá U+10FFFF

    const std::string name =
        "th\xC6\xB0 m\xE1\xBB\xA5"
        "c/m\xC3\xB4 h\xC3\xACnh.obj";
    assert(Model::PathToUtf8(Model::PathFromUtf8(name)) == name);
    std::cout << "  -> Format names PASS!\n";
}

static void TestFormatHelperPendingFiles()
{
    const std::filesystem::path folder = EmptyHelperFolder("ip_pending_files");
    const std::filesystem::path a = folder / "a.txt", b = folder / "b.txt", c = folder / "c.txt";
    WriteText(a, "old a");
    WriteText(folder / "a.txt.tmp", "not ours"); // file của người dùng mang đúng tên tạm

    { // không Commit: không đổi gì
        Model::PendingFiles files;
        files.Add(a, AsBytes("new a"));
        files.Add(b, AsBytes("new b"));
    }
    assert(ReadFileBytes(a) == "old a" && !std::filesystem::exists(b) && CountFolderEntries(folder) == 2);
    {
        Model::PendingFiles files;
        files.Add(a, AsBytes("new a"));
        files.Add(b, AsBytes(""));
        files.Commit();
    }
    assert(ReadFileBytes(a) == "new a" && ReadFileBytes(b).empty() && Model::ReadFileBytes(b).empty());
    assert(ReadFileBytes(folder / "a.txt.tmp") == "not ours" && CountFolderEntries(folder) == 3);

    // Hỏng giữa chừng (đích thành thư mục sau khi đã ghi tạm): file đã thay được trả lại, file mới bị xoá.
    for (const bool isLast : {false, true})
    {
        const std::filesystem::path added = folder / "added.txt", taken = folder / "taken";
        {
            Model::PendingFiles files;
            files.Add(added, AsBytes("added"));
            files.Add(a, AsBytes("newer a"));
            files.Add(taken, AsBytes("never"));
            if (!isLast)
            {
                files.Add(c, AsBytes("c"));
            }
            std::filesystem::create_directory(taken);
            assert(IsCommitRefused(files));
        }
        std::filesystem::remove(taken);
        assert(ReadFileBytes(a) == "new a" && !std::filesystem::exists(added) && !std::filesystem::exists(c));
        assert(CountFolderEntries(folder) == 3);
    }

    { // thư mục mới bị xoá khi không Commit, được giữ khi Commit; thư mục có sẵn luôn được giữ
        {
            Model::PendingFiles files;
            files.CreateFolder(folder / "images");
            files.Add(folder / "images" / "one.png", AsBytes("1"));
        }
        assert(!std::filesystem::exists(folder / "images"));
        std::filesystem::create_directory(folder / "kept");
        {
            Model::PendingFiles files;
            files.CreateFolder(folder / "kept");
        }
        assert(std::filesystem::exists(folder / "kept"));
        {
            Model::PendingFiles files;
            files.CreateFolder(folder / "images");
            files.Add(folder / "images" / "one.png", AsBytes("1"));
            files.Commit();
        }
        assert(ReadFileBytes(folder / "images" / "one.png") == "1");
    }

    {
        Model::PendingFiles files;
        assert(IsAddRefused(files, folder / "kept"));                 // đích là thư mục
        assert(IsAddRefused(files, folder / "no such" / "file.txt")); // thư mục cha không có
        files.Commit();                                               // không có gì để ghi
    }
    std::filesystem::remove_all(folder);
    std::cout << "  -> Pending files PASS!\n";
}

static void TestFormatHelperNormals()
{
    const auto turned = [](const glm::vec3& scale, const glm::vec3& normal) {
        return Model::TransformNormal(glm::mat3(glm::scale(glm::mat4(1.0f), scale)), normal);
    };
    const glm::vec3 slanted = glm::normalize(glm::vec3(0.0f, 1.0f, 1.0f));
    assert(Vec3Equal(turned(glm::vec3(1.0f), {0, 0, 2}), {0, 0, 1}));
    assert(Vec3Equal(turned({1, 1, 4}, slanted), glm::normalize(glm::vec3(0.0f, 1.0f, 0.25f))));
    assert(Vec3Equal(turned({-1, 1, 1}, {1, 0, 1}), glm::normalize(glm::vec3(-1.0f, 0.0f, 1.0f))));
    // Ép dẹt một chiều: còn một mặt phẳng, lật hình hay không.
    assert(Vec3Equal(turned({1, 1, 0}, slanted), {0, 0, 1}));
    assert(Vec3Equal(turned({-1, 1, 0}, {0, 0, 1}), {0, 0, -1}));
    // Ép thành đường thẳng hay điểm, hoặc normal bằng 0: không có normal.
    assert(turned({1, 0, 0}, {1, 1, 1}) == glm::vec3(0.0f));
    assert(turned(glm::vec3(0.0f), {0, 0, 1}) == glm::vec3(0.0f));
    assert(turned(glm::vec3(1.0f), glm::vec3(0.0f)) == glm::vec3(0.0f));
    // Rất lớn hay rất nhỏ không tràn.
    assert(Vec3Equal(turned(glm::vec3(1e30f), {0, 1, 0}), {0, 1, 0}));
    assert(Vec3Equal(turned(glm::vec3(1e-30f), {0, 1, 0}), {0, 1, 0}));
    std::cout << "  -> Normal transform PASS!\n";
}

static void TestFormatHelperFlatten()
{
    using Triangle = std::array<unsigned int, 3>;
    assert(IsFlattenRefused(Model::ImportedScene{}));

    // Node ẩn kéo theo con của nó, dù con không tự ẩn.
    Model::ImportedScene hidden;
    hidden.Nodes = {TriangleNode(), TriangleNode(), TriangleNode()};
    hidden.Nodes[1].IsVisible = false;
    hidden.Nodes[2].Parent = 1;
    assert(Model::FlattenMeshes(hidden).size() == 1 && Model::CountShownMeshes(hidden) == 1);

    // Hai lần lật hình thì chiều trở lại.
    Model::ImportedScene mirrored;
    mirrored.Nodes = {TriangleNode(), TriangleNode()};
    mirrored.Nodes[0].Scale = {-1, 1, 1};
    mirrored.Nodes[1].Scale = {1, -1, 1};
    mirrored.Nodes[1].Parent = 0;
    const std::vector<Model::FlatMesh> flat = Model::FlattenMeshes(mirrored);
    assert(flat.size() == 2 && flat[0].Triangles.at(0) == (Triangle{0, 2, 1}));
    assert(flat[1].Triangles.at(0) == (Triangle{0, 1, 2}));

    // Chỉ số thừa không đủ một tam giác bị bỏ; không có chỉ số thì ba đỉnh một tam giác.
    Model::ImportedScene loose;
    loose.Nodes = {TriangleNode()};
    loose.Nodes[0].Meshes[0].Data.Indices = {0, 1, 2, 0, 1};
    assert(Model::FlattenMeshes(loose)[0].Triangles.size() == 1);
    loose.Nodes[0].Meshes[0].Data.Indices.clear();
    loose.Nodes[0].Meshes[0].Data.Positions.emplace_back(1.0f, 1.0f, 0.0f);
    assert(Model::FlattenMeshes(loose)[0].Triangles.size() == 1);
    loose.Nodes[0].Meshes[0].Data.Indices = {0, 1};
    assert(IsFlattenRefused(loose)); // không có tam giác nào

    // Đỉnh không hữu hạn chỉ làm hỏng khi có tam giác dùng nó.
    Model::ImportedScene broken;
    broken.Nodes = {TriangleNode()};
    broken.Nodes[0].Meshes[0].Data.Positions.emplace_back(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f);
    assert(!IsFlattenRefused(broken));
    broken.Nodes[0].Meshes[0].Data.Indices = {0, 1, 3};
    assert(IsFlattenRefused(broken));
    broken.Nodes[0].Meshes[0].Data.Indices = {0, 1, 4};
    assert(IsFlattenRefused(broken));

    // Ma trận cảnh làm đỉnh vượt khoảng của float.
    Model::ImportedScene far;
    far.Nodes = {TriangleNode()};
    far.Nodes[0].Scale = glm::vec3(1e38f);
    far.Nodes[0].Meshes[0].Data.Positions[1] = {10, 0, 0};
    assert(IsFlattenRefused(far));
    std::cout << "  -> Mesh flattening PASS!\n";
}

std::vector<TestCase> GetFormatHelperTests()
{
    return {
        {"FormatHelperNumbers", TestFormatHelperNumbers},
        {"FormatHelperNames", TestFormatHelperNames},
        {"FormatHelperPendingFiles", TestFormatHelperPendingFiles},
        {"FormatHelperNormals", TestFormatHelperNormals},
        {"FormatHelperFlatten", TestFormatHelperFlatten},
    };
}
