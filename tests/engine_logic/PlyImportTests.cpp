#include "TestHelpers.hpp"
#include "PlyTestFiles.hpp"
#include "EngineLogicTests.hpp"
#include <iostream>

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

std::vector<TestCase> GetPlyImportTests()
{
    return {
        {"PlyImportEncodings", TestPlyImportEncodings},
        {"PlyImportHeader", TestPlyImportHeader},
        {"PlyImportRefused", TestPlyImportRefused},
    };
}
