#include "TestHelpers.hpp"
#include "StlTestFiles.hpp"
#include "EngineLogicTests.hpp"
#include <iostream>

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

std::vector<TestCase> GetStlImportTests()
{
    return {
        {"StlImportDetection", TestStlImportDetection},
        {"StlImportAscii", TestStlImportAscii},
        {"StlImportAsciiRefused", TestStlImportAsciiRefused},
    };
}
