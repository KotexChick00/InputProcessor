#include "TestHelpers.hpp"
#include "EngineLogicTests.hpp"
#include <Model/Formats/Obj/MtlReader.hpp>
#include <Model/Formats/Obj/ObjError.hpp>
#include <Model/Formats/Obj/ObjReader.hpp>
#include <Model/Formats/Obj/ObjSceneImporter.hpp>
#include <iostream>
#include <span>

namespace
{
    Model::ObjDocument Read(const std::string& bytes)
    {
        return Model::ObjReader::Read(std::as_bytes(std::span(bytes.data(), bytes.size())));
    }

    bool IsRefused(const std::string& bytes)
    {
        try
        {
            Read(bytes);
            return false;
        }
        catch (const Model::ObjError&)
        {
            return true;
        }
    }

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

    // Ghi model.obj (và các file đi kèm) vào thư mục tạm rồi đọc.
    std::unique_ptr<Model::ImportedScene> ImportObj(
        const std::string& obj,
        std::vector<std::pair<std::string, std::string>> extraFiles = {},
        CoreEngine::BaseResourceManager* resources = nullptr,
        size_t maxEntities = 1000
    )
    {
        extraFiles.emplace_back("model.obj", obj);
        const auto root = WriteModelFiles("InputProcessorObjImport", extraFiles);
        return Model::ObjSceneImporter(resources).ImportScene(ToUtf8(root / "model.obj").c_str(), maxEntities);
    }

    // Mesh duy nhất của một cảnh chỉ có node gốc.
    const Model::ImportedMesh& OnlyObjMesh(const std::unique_ptr<Model::ImportedScene>& scene)
    {
        assert(scene && scene->Nodes.size() == 1 && scene->Nodes[0].Meshes.size() == 1);
        return scene->Nodes[0].Meshes[0];
    }

    float AreaOf(const CoreEngine::MeshData& data)
    {
        float area = 0.0f;
        for (size_t i = 0; i + 2 < data.Indices.size(); i += 3)
        {
            const glm::vec3& origin = data.Positions[data.Indices[i]];
            area +=
                0.5f *
                glm::length(
                    glm::cross(
                        data.Positions[data.Indices[i + 1]] - origin, data.Positions[data.Indices[i + 2]] - origin
                    )
                );
        }
        return area;
    }

    // Normal của mọi góc của tam giác thứ triangle đều là normal.
    bool HasNormalAt(const CoreEngine::MeshData& data, size_t triangle, const glm::vec3& normal)
    {
        return Vec3Equal(data.Normals[data.Indices[3 * triangle]], normal) &&
            Vec3Equal(data.Normals[data.Indices[3 * triangle + 1]], normal) &&
            Vec3Equal(data.Normals[data.Indices[3 * triangle + 2]], normal);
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
          "v 0 0 0\nf 1/1 1 1\n"})
    {
        assert(IsRefused(bad));
    }
    assert(IsRefused(std::string("v 0 0 0\n\0", 9)));
    for (const char* bad :
         {"v 0 0 0 x\n",
          "v 0 0 0\nvt\n",
          "v 0 0 0\nvn 0 0\n",
          "v 0 0 0\nf 1//1 1 1\n",
          "v 0 0 0\nf /1 1 1\n",
          "v 0 0 0\nf 1/1/1/1 1 1\n",
          "v 0 0 0\nvt 0\nf 1/-2 1 1\n",
          "v 0 0 0\nf 99999999999999999999 1 1\n",
          "v 0 0 0\nf -9223372036854775808 1 1\n",
          "v 0 0 0\nf 4294967297 1 1\n"})
    {
        assert(IsRefused(bad));
    }
    assert(!IsRefused("v 0 0 0\nf 1/ 1// +1\n"));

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

static void TestObjImportGrouping()
{
    const std::string corners = "v 0 0 0\nv 1 0 0\nv 0 1 0\n";

    // Không có o, g: một node gốc mang tên file giữ mesh.
    const auto plain = ImportObj(corners + "f 1 2 3\n");
    assert(plain->Nodes.size() == 1 && plain->Nodes[0].Name == "model" && plain->CountMeshes() == 1);
    assert(plain->Nodes[0].Parent == -1 && !plain->Flattened && plain->Warnings.empty());

    // "o A" (usemtl m1, m2), "o B", "o A" lần nữa, một mặt trước "o": gốc + A + B.
    const auto objects =
        ImportObj(corners + "f 1 2 3\no A\nusemtl m1\nf 1 2 3\nusemtl m2\nf 1 2 3\no B\nf 1 2 3\no A\nf 1 2 3\n");
    assert(objects->Nodes.size() == 3 && objects->Nodes[0].Meshes.size() == 1 && objects->Nodes[1].Parent == 0);
    assert(objects->Nodes[0].Name == "model" && objects->Nodes[0].Meshes[0].Name.empty());
    const Model::ImportedNode& first = objects->Nodes[IndexOf(*objects, "A")];
    assert(first.Meshes.size() == 2 && first.Parent == 0);
    assert(first.Meshes[0].Name == "m1" && first.Meshes[1].Name == "m2");
    assert(first.Meshes[0].Data.Indices.size() == 3 && first.Meshes[1].Data.Indices.size() == 6);
    // "usemtl" còn hiệu lực qua "o".
    assert(objects->Nodes[IndexOf(*objects, "B")].Meshes[0].Name == "m2");

    // Chỉ có g thì g là node; có cả o và g thì o, kèm cảnh báo.
    const auto groups = ImportObj(corners + "g G\nf 1 2 3\ng H\nf 1 2 3\ng G\nf 1 2 3\n");
    assert(groups->Nodes.size() == 3 && IndexOf(*groups, "G") > 0 && groups->Warnings.empty());
    assert(groups->Nodes[IndexOf(*groups, "G")].Meshes[0].Data.Indices.size() == 6);
    assert(groups->Nodes[0].Meshes.empty());
    const auto both = ImportObj(corners + "o A\ng G\nf 1 2 3\n");
    assert(both->Nodes.size() == 2 && both->Nodes[1].Name == "A" && HasWarning(*both, "groups inside objects"));

    // Cảnh cần node + mesh của node nhiều mesh: 3 node và 2 mesh của A.
    const std::string two = corners + "o A\nusemtl m1\nf 1 2 3\nusemtl m2\nf 1 2 3\no B\nf 1 2 3\n";
    assert(!ImportObj(two, {}, nullptr, 5)->Flattened);
    assert(ImportObj(two, {}, nullptr, 4)->Flattened);
    // Vượt maxEntities: một node, Flattened, một mesh mỗi vật liệu.
    const auto flat = ImportObj(two, {}, nullptr, 2);
    assert(flat->Flattened && flat->Nodes.size() == 1 && flat->Nodes[0].Meshes.size() == 2);
    assert(flat->Nodes[0].Name == "model" && flat->Nodes[0].Meshes[1].Data.Indices.size() == 6);
    assert(HasWarning(*flat, "merged into one node"));
    // Chỉ có node gốc thì không có gì để gộp.
    assert(!ImportObj(corners + "usemtl a\nf 1 2 3\nusemtl b\nf 1 2 3\n", {}, nullptr, 1)->Flattened);
    std::cout << "  -> OBJ grouping PASS!\n";
}

static void TestObjImportGeometry()
{
    // Hai tam giác chung cạnh, có vn: đỉnh dùng chung được giữ, normal được chuẩn hóa.
    const auto shared = ImportObj("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvn 0 0 2\nf 1//1 2//1 3//1\nf 1//1 3//1 4//1\n");
    const CoreEngine::MeshData& data = OnlyObjMesh(shared).Data;
    assert(data.Positions.size() == 4 && data.Indices.size() == 6);
    assert(data.Normals[0] == glm::vec3(0.0f, 0.0f, 1.0f) && data.TextureCoordinates.empty() && data.Tangents.empty());
    assert(!OnlyObjMesh(shared).HasVertexColors && data.Colors.empty());

    // Hai mặt gập chung cạnh 1-2, mặt thứ hai rộng gấp đôi.
    const std::string bent = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 2\n";
    const glm::vec3 a(0.0f, 0.0f, 1.0f);
    const glm::vec3 b(0.0f, 2.0f, 0.0f);
    // Không vn, không s: normal phẳng, không chung đỉnh. "s off" và "s 0" cũng vậy.
    for (const char* smoothing : {"", "s off\n", "s 0\n"})
    {
        const auto scene = ImportObj(bent + smoothing + "f 1 2 3\nf 1 4 2\n");
        const CoreEngine::MeshData& flat = OnlyObjMesh(scene).Data;
        assert(flat.Positions.size() == 6 && HasNormalAt(flat, 0, a) && HasNormalAt(flat, 1, glm::normalize(b)));
    }
    // s 1: chung đỉnh, normal cạnh chung là trung bình hai mặt theo diện tích.
    const auto smoothScene = ImportObj(bent + "s 1\nf 1 2 3\nf 1 4 2\n");
    const CoreEngine::MeshData& smooth = OnlyObjMesh(smoothScene).Data;
    assert(smooth.Positions.size() == 4 && smooth.Indices[0] == smooth.Indices[3]);
    assert(Vec3Equal(smooth.Normals[smooth.Indices[0]], glm::normalize(a + b)));
    assert(Vec3Equal(smooth.Normals[smooth.Indices[2]], a));
    // Khác nhóm làm mượt: không chung đỉnh. Nhóm làm mượt nối qua vật liệu, normal tính chung.
    const auto apart = ImportObj(bent + "s 1\nf 1 2 3\ns 2\nf 1 4 2\n");
    assert(OnlyObjMesh(apart).Data.Positions.size() == 6 && HasNormalAt(OnlyObjMesh(apart).Data, 0, a));
    const auto across = ImportObj(bent + "s 1\nusemtl x\nf 1 2 3\nusemtl y\nf 1 4 2\n");
    const CoreEngine::MeshData& seam = across->Nodes[0].Meshes[0].Data;
    assert(Vec3Equal(seam.Normals[seam.Indices[0]], glm::normalize(a + b)));

    // vn bằng 0 hoặc không hữu hạn được tính lại.
    for (const char* bad : {"vn 0 0 0\n", "vn nan 0 0\n", "vn 1e39 0 0\n"})
    {
        const auto scene = ImportObj(bent + bad + "f 1//1 2//1 3//1\n");
        assert(HasNormalAt(OnlyObjMesh(scene).Data, 0, a));
    }

    // Đa giác lõm giữ diện tích (chia quạt từ góc đầu của nó sẽ ra ngoài hình).
    const auto concave = ImportObj("v 0 0 0\nv 2 0 0\nv 2 1 0\nv 1 1 0\nv 1 2 0\nv 0 2 0\nf 2 3 4 5 6 1\n");
    const CoreEngine::MeshData& shape = OnlyObjMesh(concave).Data;
    assert(shape.Indices.size() == 12 && shape.Positions.size() == 6 && FloatEqual(AreaOf(shape), 3.0f));

    // Mặt 2 đỉnh bị bỏ, có cảnh báo; đỉnh không mặt nào dùng cũng vậy. Cảnh báo của ObjReader được giữ.
    const auto thin = ImportObj(bent + "f 1 2\nf 1 2 3\nl 1 2\n");
    assert(OnlyObjMesh(thin).Data.Indices.size() == 3 && HasWarning(*thin, "fewer than three"));
    assert(HasWarning(*thin, "no face uses") && HasWarning(*thin, "'l' lines"));

    // Có vt: đỉnh chung giữ một bản khi cùng vt, góc khác vt thì khác đỉnh, góc thiếu vt nhận (0, 0), có Tangents.
    const auto textured = ImportObj(
        "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 2 0 0\nv 3 0 0\nv 2 1 0\n"
        "vt 0.25 0.25\nvt 0.75 0.25\nvt 0.75 0.75\nvt 0.25 0.75\nvn 0 0 1\n"
        "f 1/1/1 2/2/1 3/3/1\nf 1/1/1 3/3/1 4/4/1\nf 5//1 6/2/1 7/4/1\nf 5/1/1 6/2/1 7/4/1\n"
    );
    const CoreEngine::MeshData& uv = OnlyObjMesh(textured).Data;
    assert(uv.TextureCoordinates.size() == uv.Positions.size() && uv.Tangents.size() == uv.Positions.size());
    assert(uv.Indices[0] == uv.Indices[3] && uv.Indices[2] == uv.Indices[4]);
    assert(uv.TextureCoordinates[uv.Indices[0]] == glm::vec2(0.25f, 0.25f));
    assert(uv.TextureCoordinates[uv.Indices[6]] == glm::vec2(0.0f) && uv.Indices[6] != uv.Indices[9]);
    assert(uv.TextureCoordinates[uv.Indices[9]] == glm::vec2(0.25f, 0.25f));

    // UV không hữu hạn đọc thành 0, có cảnh báo.
    const auto badUv = ImportObj(bent + "vt nan 0.5\nf 1/1 2 3\n");
    assert(OnlyObjMesh(badUv).Data.TextureCoordinates[0] == glm::vec2(0.0f, 0.5f));
    assert(HasWarning(*badUv, "texture coordinates that are not"));

    // Đỉnh có màu: HasVertexColors, đỉnh không màu trắng. Mesh không dùng đỉnh có màu thì không có màu.
    const auto colored = ImportObj("v 0 0 0 1 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\nf 1 2 3\nusemtl plain\nf 2 4 3\n");
    const Model::ImportedMesh& red = colored->Nodes[0].Meshes[0];
    assert(red.HasVertexColors && red.Data.Colors.size() == red.Data.Positions.size());
    assert(red.Data.Colors[red.Data.Indices[0]].Green == 0.0f && red.Data.Colors[red.Data.Indices[1]].Green == 1.0f);
    assert(!colored->Nodes[0].Meshes[1].HasVertexColors && colored->Nodes[0].Meshes[1].Data.Colors.empty());

    // NaN hoặc 1e39: mặt dùng nó bị bỏ, có cảnh báo.
    for (const char* bad : {"v nan 0 0\n", "v 0 1e39 0\n"})
    {
        const auto scene = ImportObj(bent + bad + "f 1 2 3\nf 1 2 5\n");
        assert(OnlyObjMesh(scene).Data.Indices.size() == 3 && HasWarning(*scene, "not a finite number"));
    }

    // Đám mây điểm: một node không có mesh.
    const auto cloud = ImportObj("o cloud\nv 0 0 0\nv 1 0 0\n");
    assert(cloud->Nodes.size() == 1 && cloud->CountMeshes() == 0 && HasWarning(*cloud, "point cloud"));

    // Không còn mặt nào sau khi bỏ NaN, file rỗng, file không tồn tại: nullptr.
    assert(!ImportObj("v nan 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"));
    assert(!ImportObj("v 0 0 0\nv 1 0 0\nf 1 2\n"));
    assert(!ImportObj(""));
    assert(!Model::ObjSceneImporter().ImportScene("does/not/exist.obj", 1000));

    // Tên đối tượng Latin-1 thành UTF-8.
    const auto latin = ImportObj(bent + "o ch\xE9o\nf 1 2 3\n");
    assert(latin->Nodes[1].Name == "ch\xC3\xA9o");

    // Đường dẫn file tiếng Việt mở được, node gốc mang tên file.
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / u8"InputProcessorObj m\u00F4 h\u00ECnh";
    std::filesystem::create_directories(folder);
    const std::filesystem::path file = folder / u8"kh\u1ED1i.obj";
    std::ofstream(file) << bent + "f 1 2 3\n";
    const auto named = Model::ObjSceneImporter().ImportScene(ToUtf8(file).c_str(), 1000);
    assert(named && named->Nodes[0].Name == "kh\xE1\xBB\x91i");
    std::filesystem::remove_all(folder);

    // Vật liệu mặc định.
    const Model::ImportedMaterial& material = OnlyObjMesh(shared).Material;
    assert(std::holds_alternative<Model::ImportedPhong>(material.Shading));
    assert(material.BaseColor == glm::vec4(1.0f) && material.Sides == Model::FaceSides::Unspecified);
    std::cout << "  -> OBJ geometry PASS!\n";
}

std::vector<TestCase> GetObjImportTests()
{
    return {
        {"ObjImportReader", TestObjImportReader},
        {"ObjImportReaderRefused", TestObjImportReaderRefused},
        {"ObjImportMtlReader", TestObjImportMtlReader},
        {"ObjImportMtlTextures", TestObjImportMtlTextures},
        {"ObjImportNumbers", TestObjImportNumbers},
        {"ObjImportMtlKeywordCase", TestObjImportMtlKeywordCase},
        {"ObjImportMtlManyMaterials", TestObjImportMtlManyMaterials},
        {"ObjImportGrouping", TestObjImportGrouping},
        {"ObjImportGeometry", TestObjImportGeometry},
    };
}
