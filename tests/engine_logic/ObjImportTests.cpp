#include "TestHelpers.hpp"
#include "EngineLogicTests.hpp"
#include "TestResources.hpp"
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

    // PNG RGB 2 x 2, mọi điểm ảnh cùng màu.
    std::string SolidPng(unsigned char red, unsigned char green, unsigned char blue)
    {
        const std::array<unsigned char, 12> pixels{
            red, green, blue, red, green, blue, red, green, blue, red, green, blue};
        std::string png;
        const auto append = [](void* target, void* data, int size) {
            static_cast<std::string*>(target)->append(static_cast<const char*>(data), static_cast<size_t>(size));
        };
        const int isWritten = stbi_write_png_to_func(append, &png, 2, 2, 3, pixels.data(), 6);
        assert(isWritten);
        return png;
    }

    // Như resource manager thật: nullptr khi file không phải ảnh đọc được. Đếm số lần được xin texture từ file.
    class ImageResources : public ConfiguredResources
    {
    public:
        int FileRequests = 0;
        CoreEngine::ITexture* CreateTexture(
            const std::string& path,
            CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
            const CoreEngine::TextureConfiguration& sampler = {}
        ) override
        {
            ++FileRequests;
            std::ifstream stream(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
            const std::string bytes{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
            int width = 0, height = 0, channels = 0;
            const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
            if (!stbi_info_from_memory(data, static_cast<int>(bytes.size()), &width, &height, &channels))
            {
                return nullptr;
            }
            return FromFile(path, colorSpace, sampler);
        }
    };

    const ConfiguredTexture& Configured(const CoreEngine::ITexture* texture)
    {
        assert(texture);
        return *static_cast<const ConfiguredTexture*>(texture);
    }

    // Ghi model.obj (mỗi tên một tam giác có UV, dùng vật liệu đó), model.mtl và các file đi kèm (nhị phân) rồi đọc.
    std::unique_ptr<Model::ImportedScene> ImportMaterials(
        const std::vector<std::string>& names,
        const std::string& mtl,
        const std::vector<std::pair<std::string, std::string>>& files,
        CoreEngine::BaseResourceManager* resources,
        const std::string& libraryLine = "mtllib model.mtl\n"
    )
    {
        std::string obj = libraryLine + "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\n";
        for (const std::string& name : names) obj += "usemtl " + name + "\nf 1/1 2/2 3/3\n";
        const auto root = std::filesystem::temp_directory_path() / "InputProcessorObjMaterial";
        std::filesystem::remove_all(root);
        const auto write = [&](const std::string& name, const std::string& bytes) {
            std::filesystem::create_directories((root / name).parent_path());
            std::ofstream stream(root / name, std::ios::binary);
            stream << bytes;
            assert(stream);
        };
        write("model.obj", obj);
        if (!mtl.empty()) write("model.mtl", mtl);
        for (const auto& [name, bytes] : files) write(name, bytes);
        return Model::ObjSceneImporter(resources).ImportScene(ToUtf8(root / "model.obj").c_str(), 1000);
    }

    // Vật liệu của mesh mang tên này.
    const Model::ImportedMaterial& MaterialOf(const Model::ImportedScene& scene, const std::string& name)
    {
        const auto& meshes = scene.Nodes.at(0).Meshes;
        const auto found = std::ranges::find(meshes, name, &Model::ImportedMesh::Name);
        assert(found != meshes.end());
        return found->Material;
    }

    const Model::ImportedPhong& PhongOf(const Model::ImportedScene& scene, const std::string& name)
    {
        return std::get<Model::ImportedPhong>(MaterialOf(scene, name).Shading);
    }

    size_t CountWarnings(const Model::ImportedScene& scene, const std::string& text)
    {
        return static_cast<size_t>(std::ranges::count_if(scene.Warnings, [&](const std::string& warning) {
            return warning.find(text) != std::string::npos;
        }));
    }

    void CheckObjMaterialTable()
    {
        ImageResources resources;
        const auto scene = ImportMaterials(
            {"paint",
             "fromTr",
             "both",
             "noNs",
             "shiny",
             "onlyMap",
             "black",
             "glow",
             "emissiveMapOnly",
             "clamped",
             "again",
             "plain"},
            "newmtl paint\nKd 0.5 0.25 1\nd 0.4\n"
            "newmtl fromTr\nTr 0.25\n"
            "newmtl both\nTr 0.25\nd 0.4\n"
            "newmtl noNs\nKs 1 0 0\n"
            "newmtl shiny\nKs 1 0.5 0.25\nNs 500\n"
            "newmtl onlyMap\nKs 0 0 0\nNs 0\nmap_Ks a.png\n"
            "newmtl black\nKs 0 0 0\nNs 200\n"
            "newmtl glow\nKe 1 0.5 0\n"
            "newmtl emissiveMapOnly\nKe 0 0 0\nmap_Ke a.png\n"
            "newmtl clamped\nmap_Kd -clamp on a.png\n"
            "newmtl again\nmap_Kd a.png\nmap_Ke ./a.png\n"
            "newmtl plain\n",
            {{"a.png", SolidPng(10, 200, 30)}},
            &resources
        );
        // "noNs" chỉ có Ks.
        assert(scene && scene->Warnings.size() == 1 && HasWarning(*scene, "only one of 'Ks' and 'Ns'"));

        const Model::ImportedMaterial& paint = MaterialOf(*scene, "paint");
        assert(paint.BaseColor == glm::vec4(0.5f, 0.25f, 1.0f, 0.4f) && paint.Alpha == Model::AlphaMode::Blend);
        assert(std::holds_alternative<Model::ImportedPhong>(paint.Shading) && !paint.BaseColorTexture);
        assert(paint.Sides == Model::FaceSides::Unspecified);
        assert(FloatEqual(MaterialOf(*scene, "fromTr").BaseColor.a, 0.75f));
        assert(MaterialOf(*scene, "both").BaseColor.a == 0.4f);
        const Model::ImportedMaterial& plain = MaterialOf(*scene, "plain");
        assert(plain.BaseColor == glm::vec4(1.0f) && plain.Alpha == Model::AlphaMode::Opaque);

        const Model::ImportedPhong unset;
        assert(PhongOf(*scene, "noNs").Specular == unset.Specular);
        assert(PhongOf(*scene, "noNs").Shininess == unset.Shininess);
        assert(PhongOf(*scene, "shiny").Specular == glm::vec3(1.0f, 0.5f, 0.25f));
        assert(PhongOf(*scene, "shiny").Shininess == 500.0f);
        assert(PhongOf(*scene, "onlyMap").Specular == unset.Specular && PhongOf(*scene, "onlyMap").SpecularTexture);
        assert(PhongOf(*scene, "onlyMap").Shininess == unset.Shininess);
        assert(PhongOf(*scene, "black").Specular == glm::vec3(0.0f) && PhongOf(*scene, "black").Shininess == 200.0f);
        assert(PhongOf(*scene, "glow").Emissive == glm::vec3(1.0f, 0.5f, 0.0f));
        assert(PhongOf(*scene, "plain").Emissive == glm::vec3(0.0f));
        assert(PhongOf(*scene, "emissiveMapOnly").Emissive == glm::vec3(1.0f));
        assert(PhongOf(*scene, "emissiveMapOnly").EmissiveTexture);

        const CoreEngine::ITexture* clamped = MaterialOf(*scene, "clamped").BaseColorTexture;
        assert(Configured(clamped).Applied.WrapSMethod == CoreEngine::WrapMethod::ClampToEdge);
        assert(Configured(clamped).Applied.WrapTMethod == CoreEngine::WrapMethod::ClampToEdge);
        assert(Configured(clamped).ColorSpace == CoreEngine::TextureColorSpace::Linear);
        // Một ảnh, một không gian màu, một cách lấy mẫu: đọc một lần, một mục trong Textures.
        const CoreEngine::ITexture* repeated = MaterialOf(*scene, "again").BaseColorTexture;
        assert(repeated && PhongOf(*scene, "again").EmissiveTexture == repeated);
        assert(repeated == PhongOf(*scene, "onlyMap").SpecularTexture && repeated != clamped);
        assert(resources.FileRequests == 2 && scene->Textures.size() == 2);
        assert(SourceOf(*scene, repeated).ends_with("a.png"));
    }

    // Ks, Ns không vào vật liệu thì có cảnh báo, mỗi loại một lần cho cả file.
    void CheckObjDroppedHighlight()
    {
        const Model::ImportedPhong unset;
        const auto lone = ImportMaterials(
            {"ks", "ns", "ns2"}, "newmtl ks\nKs 1 0 0\nnewmtl ns\nNs 9\nnewmtl ns2\nNs 8\n", {}, nullptr
        );
        assert(lone->Warnings.size() == 1 && HasWarning(*lone, "only one of 'Ks' and 'Ns'"));
        assert(PhongOf(*lone, "ns").Specular == unset.Specular && PhongOf(*lone, "ns").Shininess == unset.Shininess);
        const auto metallic = ImportMaterials(
            {"both", "ks", "ns"},
            "newmtl both\nPm 1\nKs 1\nNs 5\nnewmtl ks\nPm 1\nKs 1\nnewmtl ns\nPm 1\nNs 5\n",
            {},
            nullptr
        );
        assert(metallic->Warnings.size() == 1);
        assert(HasWarning(*metallic, "'Ks' and 'Ns' of a metallic-roughness material"));
        const auto quiet =
            ImportMaterials({"phong", "pbr"}, "newmtl phong\nKs 1\nNs 5\nnewmtl pbr\nPm 1\n", {}, nullptr);
        assert(quiet->Warnings.empty());
    }

    void CheckObjMaterialLibraries()
    {
        const std::string red = "newmtl red\nKd 1 0 0\n";
        const std::string green = "newmtl green\nKd 0 1 0\n";
        const auto isRed = [](const Model::ImportedScene& scene, const std::string& name) {
            return MaterialOf(scene, name).BaseColor == glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
        };

        // Không tìm thấy mtl: thử model.mtl, có cảnh báo.
        const auto renamed = ImportMaterials({"red"}, red, {}, nullptr, "mtllib gone.mtl\n");
        assert(isRed(*renamed, "red") && HasWarning(*renamed, "'gone.mtl' is not found"));
        assert(renamed->Warnings.size() == 1);
        // Không có dòng mtllib thì không đoán tên; usemtl không có vật liệu: mặc định, cảnh báo.
        const auto unnamed = ImportMaterials({"red"}, red, {}, nullptr, "");
        assert(MaterialOf(*unnamed, "red").BaseColor == glm::vec4(1.0f));
        assert(HasWarning(*unnamed, "'red' is not in a material library"));
        const auto unknown = ImportMaterials({"red", "blue"}, red, {}, nullptr);
        assert(isRed(*unknown, "red") && MaterialOf(*unknown, "blue").BaseColor == glm::vec4(1.0f));
        assert(HasWarning(*unknown, "'blue' is not in a material library") && unknown->Warnings.size() == 1);

        // Tên vật liệu có dấu cách khớp; tên file mtl có dấu cách là một file.
        const auto spaced = ImportMaterials(
            {"dark red"}, "", {{"my lib.mtl", "newmtl dark red\nKd 1 0 0\n"}}, nullptr, "mtllib my lib.mtl\n"
        );
        assert(isRed(*spaced, "dark red") && spaced->Warnings.empty());

        // Hai file trên một dòng, có thư mục hoặc không; hai dòng; một file được nhắc nhiều lần đọc một lần.
        for (const char* line :
             {"mtllib a.mtl b.mtl\n",
              "mtllib ./a.mtl sub/../b.mtl\n",
              "mtllib a.mtl\nmtllib b.mtl\nmtllib a.mtl\nmtllib ./a.mtl\n"})
        {
            const auto two = ImportMaterials({"red", "green"}, "", {{"a.mtl", red}, {"b.mtl", green}}, nullptr, line);
            assert(isRed(*two, "red") && MaterialOf(*two, "green").BaseColor == glm::vec4(0, 1, 0, 1));
            assert(two->Warnings.empty());
        }
#ifdef _WIN32
        // Tên khác hoa thường là cùng một file: đọc một lần, không thành vật liệu trùng tên.
        const auto cased = ImportMaterials({"red"}, "", {{"a.mtl", red}}, nullptr, "mtllib a.mtl A.MTL\n");
        assert(isRed(*cased, "red") && cased->Warnings.empty());
#endif
        // Một tên trên dòng bị thiếu vẫn được báo, dù tên file cuối dòng tìm được.
        for (const char* line : {"mtllib gone.mtl ./b.mtl\n", "mtllib Z:/other/gone.mtl Z:/other/b.mtl\n"})
        {
            const auto partly = ImportMaterials({"green"}, "", {{"b.mtl", green}}, nullptr, line);
            assert(MaterialOf(*partly, "green").BaseColor == glm::vec4(0, 1, 0, 1));
            assert(HasWarning(*partly, "gone.mtl' is not found") && partly->Warnings.size() == 1);
        }
        // Vật liệu trùng tên giữa hai file: bản đầu, có cảnh báo.
        const auto twice = ImportMaterials(
            {"red"}, "", {{"a.mtl", red}, {"b.mtl", "newmtl red\nKd 0 0 1\n"}}, nullptr, "mtllib a.mtl b.mtl\n"
        );
        assert(isRed(*twice, "red") && HasWarning(*twice, "defined twice"));

        // Đường dẫn tuyệt đối của máy khác, cả mtl và ảnh: tìm được file cùng tên cạnh model. Ảnh tìm từ thư mục của mtl.
        ImageResources resources;
        const auto elsewhere = ImportMaterials(
            {"red"},
            "",
            {{"tex.mtl", "newmtl red\nKd 1 0 0\nmap_Kd Z:/other/tex.png\n"}, {"tex.png", SolidPng(1, 2, 3)}},
            &resources,
            "mtllib Z:/other/my dir/tex.mtl\n"
        );
        assert(isRed(*elsewhere, "red") && elsewhere->Warnings.empty());
        assert(SourceOf(*elsewhere, MaterialOf(*elsewhere, "red").BaseColorTexture).ends_with("tex.png"));
        const auto nested = ImportMaterials(
            {"red"},
            "",
            {{"lib/n.mtl", "newmtl red\nmap_Kd n.png\n"}, {"lib/n.png", SolidPng(1, 2, 3)}},
            &resources,
            "mtllib lib/n.mtl\n"
        );
        assert(MaterialOf(*nested, "red").BaseColorTexture && nested->Warnings.empty());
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
    const auto flat = ImportObj(two, {}, nullptr, 3);
    assert(flat->Flattened && flat->Nodes.size() == 1 && flat->Nodes[0].Meshes.size() == 2);
    assert(flat->Nodes[0].Name == "model" && flat->Nodes[0].Meshes[1].Data.Indices.size() == 6);
    assert(HasWarning(*flat, "merged into one node"));
    // Một node, hai mesh: ba entity, ít hơn thì từ chối.
    const std::string oneNode = corners + "usemtl a\nf 1 2 3\nusemtl b\nf 1 2 3\n";
    assert(!ImportObj(oneNode, {}, nullptr, 2));
    const auto fits = ImportObj(oneNode, {}, nullptr, 3);
    assert(fits && !fits->Flattened && fits->CountMeshes() == 2);
    // Ba node "o" dưới node gốc cần bốn entity; gộp lại là một node hai mesh, cần ba.
    const std::string three = corners + "o x\nusemtl a\nf 1 2 3\no y\nusemtl b\nf 1 2 3\no z\nusemtl a\nf 1 2 3\n";
    const auto merged = ImportObj(three, {}, nullptr, 3);
    assert(merged && merged->Flattened && merged->Nodes.size() == 1 && merged->CountMeshes() == 2);
    assert(!ImportObj(three, {}, nullptr, 2));
    // Một mesh chỉ cần một entity.
    assert(ImportObj(corners + "f 1 2 3\n", {}, nullptr, 1));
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
    std::cout << "  -> OBJ smoothing PASS!\n";
}

static void TestObjImportGeometryNormalsAndPolygons()
{
    const std::string bent = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 2\n";
    const glm::vec3 a(0.0f, 0.0f, 1.0f);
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
    std::cout << "  -> OBJ normals and polygons PASS!\n";
}

static void TestObjImportGeometryAttributes()
{
    const std::string bent = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 2\n";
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

    // Chỉ toàn mặt dưới ba đỉnh: mở được như file không có mặt.
    const auto lines = ImportObj("v 0 0 0\nv 1 0 0\nf 1 2\nf 1\n");
    assert(lines && lines->Nodes.size() == 1 && lines->CountMeshes() == 0);
    assert(HasWarning(*lines, "fewer than three") && HasWarning(*lines, "point cloud"));
    std::cout << "  -> OBJ attributes PASS!\n";
}

static void TestObjImportGeometryRefusedAndNames()
{
    const std::string bent = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 2\n";
    // Không còn mặt nào sau khi bỏ NaN, kể cả khi có thêm mặt ngắn, file rỗng, file không tồn tại: nullptr.
    assert(!ImportObj("v nan 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"));
    assert(!ImportObj("v nan 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\nf 2 3\n"));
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
    std::cout << "  -> OBJ refused files and names PASS!\n";
}

static void TestObjImportGeometryMissingIndices()
{
    const auto shared = ImportObj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    // Vật liệu mặc định.
    const Model::ImportedMaterial& material = OnlyObjMesh(shared).Material;
    assert(std::holds_alternative<Model::ImportedPhong>(material.Shading));
    assert(material.BaseColor == glm::vec4(1.0f) && material.Sides == Model::FaceSides::Unspecified);

    // vt, vn mà file không có: mesh như khi góc không ghi chúng.
    {
        const std::string triangle = "v 0 0 0\nv 1 0 0\nv 0 1 0\n";
        const glm::vec3 up(0.0f, 0.0f, 1.0f);
        const std::string warning = "names but the file does not have";

        // Không có dòng vt, vn nào.
        const auto none = ImportObj(triangle + "f 1/1/1 2/2/2 3/3/3\n");
        const CoreEngine::MeshData& plain = OnlyObjMesh(none).Data;
        assert(plain.Positions.size() == 3 && plain.Indices.size() == 3 && HasNormalAt(plain, 0, up));
        assert(plain.TextureCoordinates.empty() && plain.Tangents.empty());
        assert(none->Warnings.size() == 1 && HasWarning(*none, warning));

        // Danh sách ngắn, số âm quá đầu, số 0: góc đủ và góc thiếu trong cùng một mesh.
        const auto mixed = ImportObj(triangle + "vt 0.5 0.5\nvn 0 1 0\nf 1/1/1 2/2/2 3/-2/0\nf 1/1/1 3/9/-2 2/1/1\n");
        const CoreEngine::MeshData& data = OnlyObjMesh(mixed).Data;
        assert(data.Indices.size() == 6 && data.TextureCoordinates.size() == data.Positions.size());
        assert(data.TextureCoordinates[data.Indices[0]] == glm::vec2(0.5f));
        assert(data.TextureCoordinates[data.Indices[1]] == glm::vec2(0.0f));
        assert(data.TextureCoordinates[data.Indices[2]] == glm::vec2(0.0f));
        assert(data.Normals[data.Indices[0]] == glm::vec3(0.0f, 1.0f, 0.0f) && data.Normals[data.Indices[1]] == up);
        assert(data.Indices[0] == data.Indices[3]);
        assert(mixed->Warnings.size() == 1 && HasWarning(*mixed, warning));

        // Trong nhóm làm mượt, góc thiếu vn nhận normal tính được và dùng chung đỉnh.
        const auto smoothed = ImportObj(triangle + "s 1\nf 1//9 2//9 3//9\nf 1//9 2//9 3//9\n");
        assert(OnlyObjMesh(smoothed).Data.Positions.size() == 3 && HasNormalAt(OnlyObjMesh(smoothed).Data, 1, up));

        // Chỉ số đỉnh sai vẫn từ chối cả file.
        assert(!ImportObj(triangle + "f 1/1 2/1 4/1\n"));
    }
    std::cout << "  -> OBJ geometry PASS!\n";
}

static void TestObjImportMaterial()
{
    CheckObjMaterialTable();
    CheckObjDroppedHighlight();
    CheckObjMaterialLibraries();

    // Ảnh hỏng hoặc không có: cảnh báo, không texture; ảnh đó chỉ đọc một lần.
    ImageResources resources;
    const std::string mtl = "newmtl a\nmap_Kd broken.png\nmap_Ke missing.png\nnewmtl b\nmap_Kd broken.png\n";
    const auto broken = ImportMaterials({"a", "b"}, mtl, {{"broken.png", "not an image"}}, &resources);
    assert(broken && !MaterialOf(*broken, "a").BaseColorTexture && !MaterialOf(*broken, "b").BaseColorTexture);
    assert(!PhongOf(*broken, "a").EmissiveTexture && PhongOf(*broken, "a").Emissive == glm::vec3(0.0f));
    assert(CountWarnings(*broken, "can't be read") == 3 && broken->Textures.empty() && resources.FileRequests == 2);
    assert(HasWarning(*broken, "missing.png"));

    // Không có resource manager: không texture, không cảnh báo.
    const auto bare = ImportMaterials({"a", "b"}, mtl + "bump broken.png\nmap_Ks broken.png\n", {}, nullptr);
    assert(bare && !MaterialOf(*bare, "a").BaseColorTexture && !MaterialOf(*bare, "b").NormalTexture);
    assert(bare->Textures.empty() && bare->Warnings.empty());

    // Cảnh báo của vật liệu đứng cạnh cảnh báo của hình học, mỗi câu một lần, không bị giới hạn 64 của MtlReader.
    std::vector<std::string> names;
    std::string many;
    for (int i = 0; i < 100; ++i)
    {
        names.push_back("m" + std::to_string(i));
        many += "newmtl " + names.back() + "\nodd" + std::to_string(i) + " 1\nmap_Kd gone" + std::to_string(i) + "\n";
    }
    const auto loud = ImportMaterials(names, many, {}, &resources);
    assert(loud && CountWarnings(*loud, "can't be read") == 100 && CountWarnings(*loud, "of a material") == 64);

    // OBJ và MTL cùng vượt giới hạn: câu "còn nữa" chỉ có một.
    std::string odd;
    for (int i = 0; i < 100; ++i) odd += "key" + std::to_string(i) + " 1\n";
    const auto full = ImportMaterials({"a"}, "newmtl a\n" + odd, {}, nullptr, "mtllib model.mtl\n" + odd);
    assert(full && CountWarnings(*full, "there are more warnings") == 1);
    std::cout << "  -> OBJ material table PASS!\n";
}

static void TestObjImportPbr()
{
    ImageResources resources;
    const std::string metal = SolidPng(200, 200, 200);
    const std::string rough = SolidPng(100, 100, 100);
    const auto scene = ImportMaterials(
        {"pm", "prOnly", "pbr", "packed", "factors", "metalOnly", "broken", "painted"},
        "newmtl pm\nPm 0\n"
        "newmtl prOnly\nPr 0.5\n"
        "newmtl pbr\nmap_Pm m.png\nmap_Pr r.png\nmap_Kd c.png\nmap_Ke c.png\nmap_Ks c.png\nKe 0.5 0 0\n"
        "newmtl packed\nmap_Pm c.png\nmap_Pr c.png\nPm 0.25\nPr 0.25\n"
        "newmtl factors\nPm 0.25\nPr 0.75\nKd 0.5 0.5 0.5\n"
        "newmtl metalOnly\nmap_Pm m.png\nPm 0.25\nPr 0.75\n"
        "newmtl broken\nmap_Pm bad.png\nmap_Pr bad.png.2\nPm 0.25\n"
        "newmtl painted\nmap_Kd c.png\n",
        {{"m.png", metal}, {"r.png", rough}, {"c.png", SolidPng(10, 20, 30)}, {"bad.png", "x"}, {"bad.png.2", "y"}},
        &resources
    );
    assert(scene);
    const auto pbrOf = [&](const std::string& name) {
        return std::get<Model::ImportedPbr>(MaterialOf(*scene, name).Shading);
    };
    assert(std::holds_alternative<Model::ImportedPbr>(MaterialOf(*scene, "pm").Shading));
    assert(pbrOf("pm").Metallic == 0.0f && pbrOf("pm").Roughness == 1.0f);
    assert(std::holds_alternative<Model::ImportedPhong>(MaterialOf(*scene, "prOnly").Shading));
    assert(HasWarning(*scene, "'Pr'"));

    const Model::ImportedPbr pbr = pbrOf("pbr");
    assert(pbr.Metallic == 1.0f && pbr.Roughness == 1.0f && pbr.MetallicRoughnessTexture);
    assert(pbr.Emissive == glm::vec3(0.5f, 0.0f, 0.0f) && pbr.EmissiveStrength == 1.0f);
    assert(Configured(pbr.MetallicRoughnessTexture).ColorSpace == CoreEngine::TextureColorSpace::Linear);
    const CoreEngine::ITexture* base = MaterialOf(*scene, "pbr").BaseColorTexture;
    assert(Configured(base).ColorSpace == CoreEngine::TextureColorSpace::Srgb);
    assert(Configured(pbr.EmissiveTexture).ColorSpace == CoreEngine::TextureColorSpace::Srgb);
    assert(HasWarning(*scene, "'pbr' has a specular map"));
    // Ảnh ghép: G là roughness, B là metallic, và được ghi lại để export được.
    const std::string bytes = ImageBytesOf(*scene, pbr.MetallicRoughnessTexture);
    int width = 0, height = 0, channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(
            reinterpret_cast<const unsigned char*>(bytes.data()),
            static_cast<int>(bytes.size()),
            &width,
            &height,
            &channels,
            3
        ),
        &stbi_image_free
    );
    assert(pixels && pixels.get()[1] == 100 && pixels.get()[2] == 200);
    // Phong dùng cùng ảnh trong không gian Linear: texture khác.
    assert(MaterialOf(*scene, "painted").BaseColorTexture != base);

    // Cùng một ảnh: đã ghép sẵn, map thay cho hệ số.
    const Model::ImportedPbr packed = pbrOf("packed");
    assert(SourceOf(*scene, packed.MetallicRoughnessTexture).ends_with("c.png"));
    assert(packed.Metallic == 1.0f && packed.Roughness == 1.0f);
    const Model::ImportedPbr factors = pbrOf("factors");
    assert(factors.Metallic == 0.25f && factors.Roughness == 0.75f && !factors.MetallicRoughnessTexture);
    assert(MaterialOf(*scene, "factors").BaseColor == glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
    const Model::ImportedPbr metalOnly = pbrOf("metalOnly");
    assert(metalOnly.Metallic == 1.0f && metalOnly.Roughness == 0.75f && metalOnly.MetallicRoughnessTexture);
    const Model::ImportedPbr unreadable = pbrOf("broken");
    assert(unreadable.Metallic == 0.25f && !unreadable.MetallicRoughnessTexture);
    assert(CountWarnings(*scene, "'broken': the image") == 2);

    // Màu đỉnh của mesh PBR được giải mã gamma; của mesh Phong giữ nguyên.
    const auto colored = ImportObj(
        "mtllib m.mtl\nv 0 0 0 0.5 0.5 0.5\nv 1 0 0\nv 0 1 0\nusemtl metal\nf 1 2 3\nusemtl paint\nf 1 2 3\n",
        {{"m.mtl", "newmtl metal\nPm 1\nnewmtl paint\n"}}
    );
    const Model::ImportedMesh& decoded = colored->Nodes[0].Meshes[0];
    const Model::ImportedMesh& kept = colored->Nodes[0].Meshes[1];
    assert(FloatEqual(decoded.Data.Colors[0].Red, std::pow(0.5f, 2.2f)) && decoded.Data.Colors[1].Red == 1.0f);
    assert(FloatEqual(decoded.Data.Colors[0].Blue, std::pow(0.5f, 2.2f)) && kept.Data.Colors[0].Red == 0.5f);
    std::cout << "  -> OBJ PBR materials PASS!\n";
}

static void TestObjImportBumpMap()
{
    ImageResources resources;
    const auto scene = ImportMaterials(
        {"colored", "gray", "both", "same", "kn", "unreadable"},
        "newmtl colored\nbump -bm 2 n.png\n"
        "newmtl gray\nmap_Bump -bm 2 g.png\n"
        "newmtl both\nbump c.png\nnorm -bm 3 norm.png\n"
        "newmtl same\nmap_Bump n.png\nnorm n.png\n"
        "newmtl kn\nmap_Kn n.png\n"
        "newmtl unreadable\nbump nothing.png\n",
        {{"n.png", SolidPng(128, 128, 255)},
         {"g.png", SolidPng(90, 92, 94)},
         {"c.png", SolidPng(128, 128, 254)},
         {"norm.png", SolidPng(127, 128, 255)}},
        &resources
    );
    assert(scene);
    const Model::ImportedMaterial& colored = MaterialOf(*scene, "colored");
    assert(colored.NormalTexture && colored.NormalScale == 2.0f);
    assert(Configured(colored.NormalTexture).ColorSpace == CoreEngine::TextureColorSpace::Linear);
    assert(!MaterialOf(*scene, "gray").NormalTexture && MaterialOf(*scene, "gray").NormalScale == 1.0f);
    assert(HasWarning(*scene, "'gray' has a bump map"));
    const Model::ImportedMaterial& both = MaterialOf(*scene, "both");
    assert(SourceOf(*scene, both.NormalTexture).ends_with("norm.png") && both.NormalScale == 3.0f);
    assert(HasWarning(*scene, "'both' has a bump map"));
    assert(MaterialOf(*scene, "same").NormalTexture == colored.NormalTexture);
    assert(MaterialOf(*scene, "kn").NormalTexture == colored.NormalTexture);
    assert(!MaterialOf(*scene, "unreadable").NormalTexture && HasWarning(*scene, "'unreadable': the image"));
    assert(scene->Warnings.size() == 3);
    std::cout << "  -> OBJ bump map PASS!\n";
}

// Cùng model, cùng kết quả với AssimpSceneImporter: số mesh, số tam giác, màu và ảnh của từng node.
static void TestObjImportSpider()
{
    const std::string file = ToUtf8(std::filesystem::path(TEST_ASSET_DIR) / "models/obj/spider.obj");
    ImageResources ownResources;
    ImageResources assimpResources;
    const auto own = Model::ObjSceneImporter(&ownResources).ImportScene(file.c_str(), 1000);
    const auto assimp = Model::AssimpSceneImporter(&assimpResources).ImportScene(file.c_str(), 1000);
    assert(own && assimp && own->CountMeshes() == 19 && assimp->CountMeshes() == 19);

    using Summary = std::multimap<std::string, std::tuple<size_t, float, float, float, float, std::string>>;
    const auto summarize = [](const Model::ImportedScene& scene, size_t& triangles) {
        Summary summary;
        for (const Model::ImportedNode& node : scene.Nodes)
        {
            for (const Model::ImportedMesh& mesh : node.Meshes)
            {
                const size_t count = mesh.Data.Indices.size() / 3;
                triangles += count;
                const glm::vec4 color = mesh.Material.BaseColor;
                const std::string source = SourceOf(scene, mesh.Material.BaseColorTexture);
                const std::string image = source.substr(source.find_last_of("/\\") + 1);
                assert(!image.empty());
                summary.emplace(node.Name, std::tuple(count, color.r, color.g, color.b, color.a, image));
            }
        }
        return summary;
    };
    size_t ownTriangles = 0;
    size_t assimpTriangles = 0;
    assert(summarize(*own, ownTriangles) == summarize(*assimp, assimpTriangles));
    assert(ownTriangles == 1368 && assimpTriangles == 1368);
    // spider.mtl có 5 vật liệu, mặt chỉ dùng 4: ảnh của vật liệu không dùng không được đọc.
    assert(own->Textures.size() == 4 && assimp->Textures.size() == 4 && ownResources.FileRequests == 4);
    std::cout << "  -> OBJ spider PASS!\n";
}

static void TestObjImportDamagedLines()
{
    // Dòng "v" thiếu số hoặc có chữ: vẫn giữ chỗ trong danh sách, là một đỉnh không hữu hạn.
    const std::string good = "v 0 0 0\nv 1 0 0\nv 0 1 0\n";
    for (const char* bad : {"v 1 2\n", "v\n", "v 1 x 3\n", "v 1 2 3 red\n"})
    {
        const auto document = Read(good + bad + "v 2 2 2\n");
        assert(document.Positions.size() == 5 && std::isnan(document.Positions[3].x));
        assert(document.Positions[4] == glm::vec3(2.0f) && document.Colors.empty());
        assert(document.Warnings.size() == 1 && document.Warnings[0].find("'v' line") != std::string::npos);
    }
    const auto colored = Read("v 0 0 0 1 0 0\nv 1 2\n");
    assert(colored.Colors.size() == 2 && colored.IsColored.size() == 2 && !colored.IsColored[1]);
    // Không còn đỉnh nào đọc được thì từ chối. "vt", "vn" hỏng vẫn từ chối.
    assert(IsRefused("v 1 2\nv a b c\n"));
    assert(IsRefused(good + "vt x\n") && IsRefused(good + "vn 1 x 0\n"));

    const auto scene = ImportObj(good + "v 1 2\nf 1 2 4\nf 1 2 3\n");
    assert(OnlyObjMesh(scene).Data.Indices.size() == 3 && HasWarning(*scene, "not a finite number"));
    assert(!ImportObj(good + "v 1 2\nf 1 2 4\n"));

    // Chữ thừa sau "s".
    for (const char* line : {"s 1 2\n", "s off now\n"})
    {
        const auto document = Read(good + line);
        assert(document.Warnings.size() == 1 && document.Warnings[0].find("'s' line") != std::string::npos);
    }
    assert(Read(good + "s 1\ns off\n").Warnings.empty());

    // "+-1" không phải chỉ số.
    assert(IsRefused(good + "f +-1 2 3\n") && IsRefused(good + "f 1/+-1 2 3\n"));
    assert(IsRefused(good + "f 1//+-1 2 3\n") && !IsRefused(good + "f +1 2 3\n"));

    // Chữ lấy từ file trong cảnh báo: UTF-8 giữ nguyên, byte khác đọc theo Latin-1, chỉ ký tự điều khiển thành "?".
    const auto quoted = [&](const std::string& keyword) {
        const auto document = Read(good + keyword + " 1\n");
        assert(document.Warnings.size() == 1);
        return document.Warnings[0];
    };
    assert(quoted("c\xC3\xA1i") == "'c\xC3\xA1i' lines are not read");
    assert(quoted("\xE9t\xE9") == "'\xC3\xA9t\xC3\xA9' lines are not read");
    assert(quoted("a\x01\x7F\x85z") == "'a???z' lines are not read");
    // Cắt ở ranh giới ký tự: "a" và 15 chữ hai byte là 31 byte, chữ thứ 16 không vừa 32.
    std::string accents = "a";
    for (int i = 0; i < 20; ++i) accents += "\xC3\xA9";
    assert(quoted(accents) == "'" + accents.substr(0, 31) + "' lines are not read");

    // "vn" bằng 0 hoặc không hữu hạn được thay, một cảnh báo.
    const std::string up = "vn 0 0 0\nvn nan 0 1\n";
    for (const char* faces : {"f 1//1 2//2 3//1\nf 1//1 2//1 3//2\n", "s 1\nf 1//1 2//2 3//1\nf 1//1 2//1 3//2\n"})
    {
        const auto replaced = ImportObj(good + up + faces);
        const CoreEngine::MeshData& data = OnlyObjMesh(replaced).Data;
        assert(HasNormalAt(data, 0, {0, 0, 1}) && HasNormalAt(data, 1, {0, 0, 1}));
        assert(replaced->Warnings.size() == 1 && HasWarning(*replaced, "zero or not a finite number"));
    }
    // Trong nhóm làm mượt, góc có "vn" hỏng nhận normal tính được và dùng chung đỉnh.
    const auto smoothed = ImportObj(good + up + "s 1\nf 1//1 2//2 3//1\nf 1//1 2//1 3//2\n");
    assert(OnlyObjMesh(smoothed).Data.Positions.size() == 3);

    // Làm mượt đi qua hai node "o": normal ở cạnh chung là tổng của hai mặt.
    const auto apart = ImportObj(good + "v 0 0 1\ns 1\no first\nf 1 2 3\no second\nf 1 4 2\n");
    assert(apart->Nodes.size() == 3);
    const glm::vec3 shared = glm::normalize(glm::vec3(0.0f, 1.0f, 1.0f));
    for (size_t i = 1; i < 3; ++i)
    {
        const CoreEngine::MeshData& data = apart->Nodes[i].Meshes.at(0).Data;
        assert(Vec3Equal(data.Normals[data.Indices[0]], shared));
    }
    std::cout << "  -> OBJ damaged lines PASS!\n";
}

// Resource manager không tạo được texture nào từ bộ nhớ, nên ảnh metallic-roughness đã ghép không dùng được.
class NoPackedResources : public ImageResources
{
public:
    CoreEngine::ITexture* CreateTextureFromMemory(
        const unsigned char*, unsigned int, CoreEngine::TextureColorSpace, const CoreEngine::TextureConfiguration&
    ) override
    {
        return nullptr;
    }
};

static void TestObjImportFileNames()
{
    const std::string red = "newmtl red\nKd 1 0 0\n";
    const std::string green = "newmtl green\nKd 0 1 0\n";
    const auto isRed = [](const Model::ImportedScene& scene) {
        return MaterialOf(scene, "red").BaseColor == glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
    };
    // Tên trong dấu nháy: bỏ một cặp nháy khi không có file mang đúng tên đã ghi.
    for (const char* line : {"mtllib \"my lib.mtl\"\n", "mtllib \"Z:/other place/my lib.mtl\"\n"})
    {
        const auto quoted = ImportMaterials({"red"}, "", {{"my lib.mtl", red}}, nullptr, line);
        assert(isRed(*quoted) && quoted->Warnings.empty());
    }
    for (const char* line : {"mtllib \"a.mtl\" \"b c.mtl\"\n", "mtllib a.mtl \"b c.mtl\"\n"})
    {
        const auto two = ImportMaterials({"red", "green"}, "", {{"a.mtl", red}, {"b c.mtl", green}}, nullptr, line);
        assert(isRed(*two) && MaterialOf(*two, "green").BaseColor == glm::vec4(0, 1, 0, 1) && two->Warnings.empty());
    }

    const std::string png = SolidPng(10, 200, 30);
    ImageResources resources;
    const auto maps = ImportMaterials(
        {"a", "b", "c"},
        "newmtl a\nmap_Kd \"a.png\"\nnewmtl b\nmap_Kd -clamp ON \"my t.png\"\nnewmtl c\nmap_Kd \"gone.png\"\n",
        {{"a.png", png}, {"my t.png", png}},
        &resources
    );
    assert(maps && SourceOf(*maps, MaterialOf(*maps, "a").BaseColorTexture).ends_with("/a.png"));
    const CoreEngine::ITexture* clamped = MaterialOf(*maps, "b").BaseColorTexture;
    assert(SourceOf(*maps, clamped).ends_with("/my t.png"));
    assert(Configured(clamped).Applied.WrapSMethod == CoreEngine::WrapMethod::ClampToEdge);
    assert(maps->Warnings.size() == 1 && HasWarning(*maps, "'c': the image"));

    // Dòng mtllib có ".." qua thư mục không có thật là hai tên, không phải một đường dẫn: tên thiếu được báo.
    const auto partly = ImportMaterials({"green"}, "", {{"b.mtl", green}}, nullptr, "mtllib missing sub/../b.mtl\n");
    assert(MaterialOf(*partly, "green").BaseColor == glm::vec4(0, 1, 0, 1));
    assert(partly->Warnings.size() == 1 && HasWarning(*partly, "'missing' is not found"));
    std::cout << "  -> OBJ quoted names PASS!\n";
}

static void TestObjImportFileNamesDirectories()
{
    // Đường dẫn map là thư mục: như không có ảnh.
    ConfiguredResources anything;
    const auto folders = ImportMaterials(
        {"a", "b", "c"},
        "newmtl a\nmap_Kd d.png\nnewmtl b\nbump d.png\nnewmtl c\nmap_Pm d.png\n",
        {{"d.png/inner", "x"}},
        &anything
    );
    assert(folders && !MaterialOf(*folders, "a").BaseColorTexture && !MaterialOf(*folders, "b").NormalTexture);
    assert(!std::get<Model::ImportedPbr>(MaterialOf(*folders, "c").Shading).MetallicRoughnessTexture);
    assert(folders->Textures.empty() && CountWarnings(*folders, "can't be read") == 3);
    std::cout << "  -> OBJ map directories PASS!\n";
}

static void TestObjImportFileNamesPackedMaps()
{
    const std::string metal = SolidPng(200, 200, 200);
    const std::string rough = SolidPng(100, 100, 100);
    // Hai map lấy mẫu khác nhau: chỉ một cách dùng được, là của map metallic.
    ImageResources samplers;
    const auto mixed = ImportMaterials(
        {"packed", "same"},
        "newmtl packed\nmap_Pm -clamp on m.png\nmap_Pr r.png\nnewmtl same\nmap_Pm m.png\nmap_Pr -clamp on m.png\n",
        {{"m.png", metal}, {"r.png", rough}},
        &samplers
    );
    assert(mixed && CountWarnings(*mixed, "differ in '-clamp'") == 2 && mixed->Warnings.size() == 2);
    const auto textureOf = [](const Model::ImportedScene& scene, const std::string& name) {
        return std::get<Model::ImportedPbr>(MaterialOf(scene, name).Shading).MetallicRoughnessTexture;
    };
    const auto wrapOf = [&](const std::string& name) {
        return Configured(textureOf(*mixed, name)).Applied.WrapSMethod;
    };
    assert(wrapOf("packed") == CoreEngine::WrapMethod::ClampToEdge);
    assert(wrapOf("same") != CoreEngine::WrapMethod::ClampToEdge);

    // Ảnh ghép không tạo được: mỗi vật liệu cần nó được nêu tên.
    NoPackedResources noPack;
    const auto failed = ImportMaterials(
        {"a", "b"},
        "newmtl a\nmap_Pm m.png\nmap_Pr r.png\nnewmtl b\nmap_Pm m.png\nmap_Pr r.png\n",
        {{"m.png", metal}, {"r.png", rough}},
        &noPack
    );
    assert(failed && HasWarning(*failed, "'a': the image") && HasWarning(*failed, "'b': the image"));
    assert(!textureOf(*failed, "a") && !textureOf(*failed, "b"));

    // Một map hỏng: map còn lại được ghép, và mỗi vật liệu được báo.
    ImageResources halves;
    const auto half = ImportMaterials(
        {"a", "b"},
        "newmtl a\nmap_Pm bad.png\nmap_Pr r.png\nnewmtl b\nmap_Pm bad.png\nmap_Pr r.png\nKd 0 0 0\n",
        {{"bad.png", "x"}, {"r.png", rough}},
        &halves
    );
    assert(half && textureOf(*half, "a") && textureOf(*half, "a") == textureOf(*half, "b"));
    assert(HasWarning(*half, "'a': the image") && HasWarning(*half, "'b': the image") && half->Warnings.size() == 2);

#ifdef _WIN32
    // Hai cách viết của một file là một ảnh: đã ghép sẵn.
    ImageResources cases;
    const auto cased = ImportMaterials({"a"}, "newmtl a\nmap_Pm MR.png\nmap_Pr mr.png\n", {{"mr.png", metal}}, &cases);
    assert(cased && textureOf(*cased, "a") && cases.FileRequests == 1 && cased->Warnings.empty());
#endif
    std::cout << "  -> OBJ packed maps PASS!\n";
}

static void TestObjImportFileNamesLatin1()
{
    const std::string png = SolidPng(10, 200, 30);
    // Tên Latin-1 của thư viện và ảnh, trong thư mục có tên tiếng Việt.
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / u8"InputProcessorObj v\u1EADt li\u1EC7u";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    const auto write = [&](const std::filesystem::path& name, const std::string& bytes) {
        std::ofstream stream(folder / name, std::ios::binary);
        stream << bytes;
        assert(stream);
    };
    write("model.obj", "mtllib mat\xE9.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl red\nf 1 2 3\n");
    write(u8"mat\u00E9.mtl", "newmtl red\nKd 1 0 0\nmap_Kd caf\xE9.png\n");
    write(u8"caf\u00E9.png", png);
    ImageResources latin;
    const auto accented = Model::ObjSceneImporter(&latin).ImportScene(ToUtf8(folder / "model.obj").c_str(), 1000);
    assert(accented && accented->Warnings.empty());
    assert(MaterialOf(*accented, "red").BaseColor == glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
    assert(SourceOf(*accented, MaterialOf(*accented, "red").BaseColorTexture).ends_with("caf\xC3\xA9.png"));
    std::filesystem::remove_all(folder);
    std::cout << "  -> OBJ file names PASS!\n";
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

std::vector<TestCase> GetObjImportTests()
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
        {"ObjImportGrouping", TestObjImportGrouping},
        {"ObjImportGeometry", TestObjImportGeometry},
        {"ObjImportGeometryNormalsAndPolygons", TestObjImportGeometryNormalsAndPolygons},
        {"ObjImportGeometryAttributes", TestObjImportGeometryAttributes},
        {"ObjImportGeometryRefusedAndNames", TestObjImportGeometryRefusedAndNames},
        {"ObjImportGeometryMissingIndices", TestObjImportGeometryMissingIndices},
        {"ObjImportMaterial", TestObjImportMaterial},
        {"ObjImportPbr", TestObjImportPbr},
        {"ObjImportBumpMap", TestObjImportBumpMap},
        {"ObjImportSpider", TestObjImportSpider},
        {"ObjImportDamagedLines", TestObjImportDamagedLines},
        {"ObjImportFileNames", TestObjImportFileNames},
        {"ObjImportFileNamesDirectories", TestObjImportFileNamesDirectories},
        {"ObjImportFileNamesPackedMaps", TestObjImportFileNamesPackedMaps},
        {"ObjImportFileNamesLatin1", TestObjImportFileNamesLatin1},
    };
}
