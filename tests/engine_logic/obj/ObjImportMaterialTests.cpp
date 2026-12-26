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

std::vector<TestCase> GetObjImportMaterialTests()
{
    return {
        {"ObjImportMaterial", TestObjImportMaterial},
        {"ObjImportPbr", TestObjImportPbr},
        {"ObjImportBumpMap", TestObjImportBumpMap},
        {"ObjImportFileNames", TestObjImportFileNames},
        {"ObjImportFileNamesDirectories", TestObjImportFileNamesDirectories},
        {"ObjImportFileNamesPackedMaps", TestObjImportFileNamesPackedMaps},
        {"ObjImportFileNamesLatin1", TestObjImportFileNamesLatin1},
    };
}
