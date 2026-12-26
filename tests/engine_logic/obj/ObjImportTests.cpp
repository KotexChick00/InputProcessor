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

std::vector<TestCase> GetObjImportTests()
{
    return {
        {"ObjImportGrouping", TestObjImportGrouping},
        {"ObjImportGeometry", TestObjImportGeometry},
        {"ObjImportGeometryNormalsAndPolygons", TestObjImportGeometryNormalsAndPolygons},
        {"ObjImportGeometryAttributes", TestObjImportGeometryAttributes},
        {"ObjImportGeometryRefusedAndNames", TestObjImportGeometryRefusedAndNames},
        {"ObjImportGeometryMissingIndices", TestObjImportGeometryMissingIndices},
        {"ObjImportSpider", TestObjImportSpider},
        {"ObjImportDamagedLines", TestObjImportDamagedLines},
    };
}
