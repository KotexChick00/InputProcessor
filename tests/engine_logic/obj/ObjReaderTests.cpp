#include "../TestHelpers.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestResources.hpp"
#include "ObjImportTestHelpers.hpp"
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/Obj/MtlReader.hpp>
#include <Model/Formats/Obj/ObjError.hpp>
#include <Model/Formats/Obj/ObjReader.hpp>
#include <Model/Formats/Obj/ObjSceneImporter.hpp>
#include <stb_image.h>
#include <stb_image_write.h>
#include <array>
#include <iostream>
#include <map>
#include <span>

using namespace ObjImportTestHelpers;

namespace
{
    // Ảnh của một map; không có thì File rỗng.
    Model::ObjTexture Map(const std::optional<Model::ObjTexture>& map)
    {
        return map.value_or(Model::ObjTexture{});
    }

    void ReadMtl(
        const std::string& bytes, std::vector<Model::ObjMaterial>& materials, std::vector<std::string>& warnings
    )
    {
        Model::MtlReader::Read(std::as_bytes(std::span(bytes.data(), bytes.size())), materials, warnings);
    }
}

static void TestObjImportReader()
{
    const auto document = Read(
        "\xEF\xBB\xBF# c\r\nv 0 0 0\r\nv 1 0 0 1 0 0\r\nv 0 1 0\nv 1 1 0\rvt 0.5\nvn 0 0 1\n"
        "o a b\ng g1\nusemtl my paint\ns 2\nf 1/1/1 \\\n2//1\t3   \nf -4 -3 -1 4\ns off\n"
        "f 1 2 5\nv 2 2 2\n"
    );
    assert(document.Positions.size() == 5 && document.Coordinates[0] == glm::vec2(0.5f, 0.0f));
    assert(document.IsColored[1] && !document.IsColored[0] && document.Colors[0] == glm::vec3(1.0f));
    assert(document.Faces.size() == 3 && document.Faces[0].Count == 3 && document.Faces[1].Count == 4);
    assert(
        document.Corners[0].Coordinate == 0 && document.Corners[1].Coordinate == -1 && document.Corners[1].Normal == 0
    );
    assert(document.Corners[3].Position == 0 && document.Corners[5].Position == 3); // chỉ số âm
    assert(document.Corners.back().Position == 4);                                  // trỏ tới đỉnh khai báo sau
    assert(
        document.Objects[document.Faces[0].Object] == "a b" &&
        document.Materials[document.Faces[0].Material] == "my paint"
    );
    assert(document.Faces[0].Smoothing == 2 && document.Faces[2].Smoothing == 0);
    assert(document.Colors.size() == 5 && document.IsColored.size() == 5 && !document.IsColored[4]);
    assert(document.HasObjects && document.HasGroups && document.Groups[document.Faces[0].Group] == "g1");
    assert(document.Warnings.empty());

    // "\" nối dòng cả với CRLF, CR và khoảng trắng thừa; comment kết thúc bằng "\" không nuốt dòng sau.
    const auto joined = Read(
        "# C:\\models\\\r\nv 0 0 0\r\nv 1 0 0\rv 0 1 0\nmtllib a b.mtl # c\n"
        "g part#1 \\ \r\n two\r\nf 1 \\\r2 \\\t\r\n3 # \\\r\nf 3 2 1 \\"
    );
    assert(joined.Positions.size() == 3 && joined.Faces.size() == 2 && joined.Faces[0].Count == 3);
    assert(joined.Faces[1].Count == 3 && joined.Colors.empty() && joined.IsColored.empty());
    assert(joined.Libraries == std::vector<std::string>{"a b.mtl"});
    assert(joined.Groups.size() == 2 && joined.Groups[1].starts_with("part#1") && joined.Groups[1].ends_with("two"));
    assert(!joined.HasObjects && joined.Warnings.empty());

    // Tên lặp lại dùng chung chỉ số; dòng không tên trở về "chưa đặt" và không tính là có nhóm.
    const auto names = Read("v 0 0 0\ng\ns 1\no a\nf 1 1 1\no b\nf 1\no a\nf 1 1\no\nf\n");
    assert(!names.HasGroups && names.Objects.size() == 3 && names.Faces.size() == 4);
    assert(names.Faces[0].Object == 1 && names.Faces[1].Object == 2 && names.Faces[2].Object == 1);
    assert(names.Faces[3].Object == 0 && names.Faces[1].Count == 1 && names.Faces[3].Count == 0);

    // v có w, số thừa, màu ngoài 0..1; s không phải số.
    const auto values = Read(
        "v 0 0 0 1\nv 0 0 0 2\nv 0 0 0 9 9\nv 0 0 0 -1 0.5 2 7\nv 0 0 0 nan 0 0\nv +1,5 1e39 0\n"
        "vt 1 2 3\ns x\nf 1\n"
    );
    assert(values.Colors[3] == glm::vec3(0.0f, 0.5f, 1.0f) && values.Colors[4] == glm::vec3(1.0f, 0.0f, 0.0f));
    assert(values.Positions[5].x == 1.5f && std::isinf(values.Positions[5].y));
    assert(values.Coordinates[0] == glm::vec2(1.0f, 2.0f) && values.Faces[0].Smoothing == 0);
    assert(values.Warnings.size() == 4); // w, số thừa, màu NaN, s
    std::cout << "  -> OBJ reader PASS!\n";
}

static void TestObjImportReaderRefused()
{
    // Từ khóa không đọc, mỗi từ một cảnh báo; call và csh không chạy
    assert(Read("v 0 0 0\nl 1 1\nl 1 1\ncall x.obj\nzz 1\n").Warnings.size() == 3);
    // Từ chối: ném ObjError
    for (const char* bad :
         {"",
          "# only\n",
          "v 0 0\n",
          "v a 0 0\n",
          "v 0 0 0\nf 0 1 1\n",
          "v 0 0 0\nf 1 1 2\n",
          "v 0 0 0\nf -2 1 1\n",
          "v 0 0 0\nf 1.5 1 1\n",
          "v 0 0 0\nf 1/a 1 1\n",
          "v 0 0 0\nf 1//1.5 1 1\n",
          "v 0 0 0\nf 1/+ 1 1\n"})
    {
        assert(IsRefused(bad));
    }
    // Byte NUL ở cuối file được bỏ qua; ở chỗ khác thì đó không phải file chữ.
    assert(Read(std::string("v 0 0 0\n\0", 9)).Positions.size() == 1);
    assert(Read(std::string("v 0 0 0\nv 1 0 0\n\0\0\0", 19)).Positions.size() == 2);
    assert(IsRefused(std::string("v 0 0 0\n\0\n", 10)));
    assert(IsRefused(std::string("\0v 0 0 0\n", 9)));
    assert(IsRefused(std::string("\0\0", 2)));
    for (const char* bad :
         {"v 0 0 0 x\n",
          "v 0 0 0\nvt\n",
          "v 0 0 0\nvn 0 0\n",
          "v 0 0 0\nf /1 1 1\n",
          "v 0 0 0\nf 1/1/1/1 1 1\n",
          "v 0 0 0\nf 99999999999999999999 1 1\n",
          "v 0 0 0\nf -9223372036854775808 1 1\n",
          "v 0 0 0\nf 4294967297 1 1\n"})
    {
        assert(IsRefused(bad));
    }
    assert(!IsRefused("v 0 0 0\nf 1/ 1// +1\n"));

    // vt, vn mà file không có: góc được đọc như không ghi chúng, một cảnh báo cho cả file.
    for (const char* missing :
         {"v 0 0 0\nf 1/1 1 1\n",
          "v 0 0 0\nf 1//1 1 1\n",
          "v 0 0 0\nvt 0\nf 1/-2 1 1\n",
          "v 0 0 0\nvn 0 0 1\nf 1//-2 1 1\n",
          "v 0 0 0\nvt 0\nf 1/0 1 1\n",
          "v 0 0 0\nvn 0 0 1\nf 1//0 1 1\n",
          "v 0 0 0\nf 1/4294967297/99999999999999999999 1 1\n"})
    {
        const auto document = Read(missing);
        assert(document.Corners[0].Coordinate == -1 && document.Corners[0].Normal == -1);
        assert(document.Warnings.size() == 1);
    }
    // Góc đủ giữ chỉ số, kể cả trỏ tới phần tử khai báo sau; góc thiếu trong cùng file thì không.
    const auto mixed = Read("v 0 0 0\nf 1/1/1 1/2/2 1/3/3\nvt 0\nvn 0 0 1\n");
    assert(mixed.Corners[0].Coordinate == 0 && mixed.Corners[0].Normal == 0);
    assert(mixed.Corners[1].Coordinate == -1 && mixed.Corners[1].Normal == -1);
    assert(mixed.Corners[2].Coordinate == -1 && mixed.Corners[2].Normal == -1 && mixed.Warnings.size() == 1);

    // File chữ khác đổi đuôi thành .obj: mỗi dòng một "từ khóa" mới, số cảnh báo vẫn có hạn.
    std::string numbers = "v 0 0 0\n";
    for (int i = 0; i < 1000; ++i)
    {
        numbers += std::to_string(i) + " 0 0\n";
    }
    assert(Read(numbers).Warnings.size() == 65);
    std::cout << "  -> OBJ reader refuses broken files PASS!\n";
}

static void TestObjImportMtlReader()
{
    std::vector<Model::ObjMaterial> materials;
    std::vector<std::string> warnings;
    ReadMtl(
        "newmtl my paint\nKd 0.5\nKs 1 0 0\nNs 10\nd -halo 0.4\nPm 0\nmap_Kd -clamp on -o -0.5 0 0 my tex.png\n"
        "bump -bm 2 b.png\nnorm n.png\nKa spectral a.rfl\nmap_d a.png\nnewmtl my paint\nKd 1\n",
        materials,
        warnings
    );
    assert(materials.size() == 1 && materials[0].Diffuse == glm::vec3(0.5f) && materials[0].Dissolve == 0.4f);
    assert(Map(materials[0].DiffuseMap).File == "my tex.png" && Map(materials[0].DiffuseMap).Clamp);
    assert(
        Map(materials[0].BumpMap).BumpScale == 2.0f && Map(materials[0].NormalMap).File == "n.png" &&
        materials[0].Metallic == 0.0f
    );
    // cảnh báo: -o, d -halo, map_d, vật liệu trùng tên; Ka im lặng
    assert(warnings.size() == 4);
    assert(materials[0].Name == "my paint" && materials[0].Specular == glm::vec3(1.0f, 0.0f, 0.0f));
    assert(materials[0].Shininess == 10.0f && !materials[0].Emissive && !materials[0].Roughness);

    // Đọc thêm vào danh sách đã có: tên trùng giữa hai file giữ bản đầu.
    materials.resize(1);
    warnings.clear();
    ReadMtl("newmtl my paint\nKd 1\nnewmtl other\nKe 1 2 3\nTr 0.25\nPr 0.5\n", materials, warnings);
    assert(materials.size() == 2 && materials[0].Diffuse == glm::vec3(0.5f) && warnings.size() == 1);
    assert(materials[1].Emissive == glm::vec3(1.0f, 2.0f, 3.0f) && materials[1].Transparency == 0.25f);
    assert(materials[1].Roughness == 0.5f && !materials[1].Dissolve);

    // Màu và số không đọc được thì để trống.
    for (const char* bad :
         {"Kd spectral f.rfl",
          "Ks xyz 1 1 1",
          "Ke 1 1",
          "Kd 1 1 1 1",
          "Kd nan",
          "Ns x",
          "d",
          "Pm 1 2",
          "map_Kd",
          "map_Kd -clamp on"})
    {
        std::vector<Model::ObjMaterial> empty;
        std::vector<std::string> said;
        ReadMtl(std::string("newmtl a\n") + bad + "\n", empty, said);
        assert(empty.size() == 1 && !empty[0].Diffuse && !empty[0].Specular && !empty[0].Emissive);
        assert(!empty[0].Shininess && !empty[0].Dissolve && !empty[0].Metallic && !empty[0].DiffuseMap);
        assert(!said.empty());
    }
    std::cout << "  -> OBJ materials PASS!\n";
}

static void TestObjImportMtlTextures()
{
    std::vector<Model::ObjMaterial> materials;
    std::vector<std::string> warnings;
    // Tùy chọn ở giá trị mặc định và tùy chọn bị bỏ im lặng; các từ khóa im lặng.
    ReadMtl(
        "newmtl a\nmap_Kd -blendu on -blendv off -cc on -boost 1 -texres 512 -mm 0 1 -o 0 -s 1 1 1 -t 0 0 0 1.png\n"
        "map_Ks -clamp off 2\nmap_Ke -s 1 3\nmap_Kn -x.png\nmap_Pm m.png\nmap_Pr  my  r.png \t\n"
        "map_Bump h.png\nmap_bump h.png\nKa 1\nmap_Ka a.png\nmap_Ns a.png\ndisp a.png\nrefl a.png\nNi 1\nTf 1\n"
        "illum 2\nsharpness 60\n",
        materials,
        warnings
    );
    const Model::ObjMaterial& material = materials[0];
    assert(Map(material.DiffuseMap).File == "1.png" && !Map(material.DiffuseMap).Clamp);
    assert(Map(material.SpecularMap).File == "2" && Map(material.EmissiveMap).File == "3");
    assert(Map(material.NormalMap).File == "-x.png" && Map(material.MetallicMap).File == "m.png");
    assert(Map(material.RoughnessMap).File == "my  r.png" && Map(material.BumpMap).File == "h.png");
    assert(warnings.empty());

    // Mỗi tùy chọn không áp dụng một cảnh báo, mỗi từ khóa không đọc một cảnh báo.
    ReadMtl(
        "Kd 1\nKs 1\nnewmtl b\nmap_Kd -s 2 -t 0 1 -mm 0 2 -imfchan r -type sphere x.png\ndecal d.png\nPc 1\n"
        "Pcr 1\nPs 1\naniso 1\nanisor 1\nmap_Ps a\nmap_RMA a\nmap_ORM a\nmap_ORM a\n",
        materials,
        warnings
    );
    assert(materials.size() == 2 && Map(materials[1].DiffuseMap).File == "x.png" && !materials[1].Diffuse);
    assert(warnings.size() == 1 + 5 + 9);

    // Hai ảnh khác nhau cho cùng một map: giữ ảnh sau, có cảnh báo.
    warnings.clear();
    ReadMtl("newmtl c\nnorm a.png\nmap_Kn b.png\n", materials, warnings);
    assert(Map(materials[2].NormalMap).File == "b.png" && warnings.size() == 1);

    // File không phải chữ: không đọc gì.
    warnings.clear();
    ReadMtl(std::string("newmtl d\n\0", 10), materials, warnings);
    assert(materials.size() == 3 && warnings.size() == 1);
    std::cout << "  -> OBJ material textures PASS!\n";
}

static void TestObjImportNumbers()
{
    // Số ngoài khoảng của double và cách MSVC cũ in NaN, vô cực: đọc như PlyReader, không từ chối file.
    const auto document = Read(
        "v 1e999 -1e999 1e-400\nv 1.#QNAN -1.#IND 1.#INF\nv -1.#INF00 +1.#SNAN 0\n"
        "vt 1.#QNAN0 1e999\nvn 0 0 -1.#IND\n"
    );
    assert(std::isinf(document.Positions[0].x) && document.Positions[0].x > 0.0f);
    assert(std::isinf(document.Positions[0].y) && document.Positions[0].y < 0.0f && document.Positions[0].z == 0.0f);
    assert(std::isnan(document.Positions[1].x) && std::isnan(document.Positions[1].y));
    assert(
        std::isinf(document.Positions[1].z) && std::isinf(document.Positions[2].x) && document.Positions[2].x < 0.0f
    );
    assert(std::isnan(document.Positions[2].y) && std::isnan(document.Coordinates[0].x));
    assert(std::isinf(document.Coordinates[0].y) && std::isnan(document.Normals[0].z));
    for (const char* bad : {"v a 0 0\n", "v 1.#FOO 0 0\n", "v 1e999x 0 0\n", "v 1.# 0 0\n"})
    {
        assert(IsRefused(bad));
    }

    // MTL: quá nhỏ thành 0; vô cực và NaN không dùng được cho vật liệu, nhưng vẫn là số khi đứng sau "-o".
    std::vector<Model::ObjMaterial> materials;
    std::vector<std::string> warnings;
    ReadMtl("newmtl a\nNs 1e-400\nmap_Kd -o 1.#QNAN 1e999 0 x.png\n", materials, warnings);
    assert(materials[0].Shininess == 0.0f && Map(materials[0].DiffuseMap).File == "x.png" && warnings.size() == 1);
    ReadMtl("newmtl b\nKd 1e999 0 0\nPm 1.#QNAN\n", materials, warnings);
    assert(!materials[1].Diffuse && !materials[1].Metallic && warnings.size() == 3);
    std::cout << "  -> OBJ numbers PASS!\n";
}

static void TestObjImportMtlKeywordCase()
{
    // Từ khóa và tên tùy chọn của MTL không phân biệt hoa thường, như Assimp.
    std::vector<Model::ObjMaterial> materials;
    std::vector<std::string> warnings;
    ReadMtl(
        "NewMtl A\nKD 1\nks 0 0 0\nKE 1\nns 5\nD -HALO 0.5\nTR 0.5\npm 1\nPR 1\n"
        "MAP_KD -CLAMP on -BLENDU on my.png\nmap_ks s.png\nMap_Ke e.png\nMAP_KN n.png\nMap_Bump -BM 2 h.png\n"
        "MAP_PM m.png\nmap_pr r.png\nKA 1\nMAP_KA a.png\nMAP_NS a.png\nILLUM 2\nSHARPNESS 1\n",
        materials,
        warnings
    );
    assert(materials.size() == 1 && materials[0].Name == "A" && warnings.size() == 1); // -HALO
    const Model::ObjMaterial& material = materials[0];
    assert(material.Diffuse && material.Specular && material.Emissive && material.Shininess == 5.0f);
    assert(material.Dissolve == 0.5f && material.Transparency == 0.5f);
    assert(material.Metallic == 1.0f && material.Roughness == 1.0f);
    assert(Map(material.DiffuseMap).File == "my.png" && Map(material.DiffuseMap).Clamp);
    assert(Map(material.SpecularMap).File == "s.png" && Map(material.EmissiveMap).File == "e.png");
    assert(Map(material.NormalMap).File == "n.png" && Map(material.BumpMap).File == "h.png");
    assert(Map(material.BumpMap).BumpScale == 2.0f);
    assert(Map(material.MetallicMap).File == "m.png" && Map(material.RoughnessMap).File == "r.png");

    warnings.clear();
    ReadMtl("newmtl b\nmap_kd -O 1 -S 2 -T 1 -MM 1 1 -IMFCHAN r -TYPE sphere x.png\n", materials, warnings);
    assert(Map(materials[1].DiffuseMap).File == "x.png" && warnings.size() == 6);
    std::cout << "  -> OBJ material keyword case PASS!\n";
}

static void TestObjImportMtlManyMaterials()
{
    // Nhiều vật liệu, tên nào cũng lặp lại: tìm tên trùng không được chậm theo bình phương số vật liệu.
    constexpr int Count = 50000;
    std::string first;
    std::string again;
    for (int i = 0; i < Count; ++i)
    {
        const std::string name = "newmtl m" + std::to_string(i) + "\n";
        first += name + "Ns 1\n";
        again += name + "Ns 2\n";
    }
    std::vector<Model::ObjMaterial> materials;
    std::vector<std::string> warnings;
    ReadMtl(first + again, materials, warnings);
    assert(materials.size() == Count && warnings.size() == 65);
    assert(std::ranges::all_of(materials, [](const auto& material) { return material.Shininess == 1.0f; }));

    // Lần đọc sau: tên đã có trong danh sách vẫn giữ bản đầu.
    warnings.clear();
    ReadMtl("newmtl m0\nNs 3\nnewmtl m49999\nNs 3\nnewmtl new\nNs 3\nnewmtl new\nNs 4\n", materials, warnings);
    assert(materials.size() == Count + 1 && warnings.size() == 3);
    assert(materials.front().Shininess == 1.0f && materials[Count - 1].Shininess == 1.0f);
    assert(materials.back().Name == "new" && materials.back().Shininess == 3.0f);
    std::cout << "  -> OBJ many materials PASS!\n";
}

// Số có hai dấu không phải số: dòng "v" giữ chỗ, "vt" và "vn" từ chối file.
static void TestObjImportSignedNumbers()
{
    const std::string good = "v 0 0 0\nv 1 0 0\nv 0 1 0\n";
    const auto document = Read(good + "v +-1 0 0\nv +1 -1 0\n");
    assert(document.Positions.size() == 5 && std::isnan(document.Positions[3].x));
    assert(document.Positions[4] == glm::vec3(1.0f, -1.0f, 0.0f) && document.Warnings.size() == 1);
    assert(IsRefused(good + "vt +-1 0\n") && IsRefused(good + "vn 0 +-1 0\n"));
    std::cout << "  -> OBJ signed numbers PASS!\n";
}

std::vector<TestCase> GetObjReaderTests()
{
    return {
        {"ObjImportSignedNumbers", TestObjImportSignedNumbers},
        {"ObjImportReader", TestObjImportReader},
        {"ObjImportReaderRefused", TestObjImportReaderRefused},
        {"ObjImportMtlReader", TestObjImportMtlReader},
        {"ObjImportMtlTextures", TestObjImportMtlTextures},
        {"ObjImportNumbers", TestObjImportNumbers},
        {"ObjImportMtlKeywordCase", TestObjImportMtlKeywordCase},
        {"ObjImportMtlManyMaterials", TestObjImportMtlManyMaterials},
    };
}
