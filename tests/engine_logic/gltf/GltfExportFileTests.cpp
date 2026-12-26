#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <Model/Exporters/SceneExporterFactory.hpp>
#include <Model/Formats/Gltf/GltfAccessorReader.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <ECS/ECS.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <stb_image.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <variant>

using namespace CoreEngine;
using namespace Model;

namespace
{
static std::ptrdiff_t CountEntries(const std::filesystem::path& directory)
{
    return std::distance(std::filesystem::directory_iterator(directory), std::filesystem::directory_iterator());
}

// Cảnh có một tam giác cho mỗi file ảnh.
static Model::ImportedScene SceneWithImages(
    ExportResources& resources, const std::vector<std::filesystem::path>& images
)
{
    Model::ImportedScene scene;
    for (const std::filesystem::path& image : images)
    {
        Model::ImportedNode& node = scene.Nodes.emplace_back(MakeTriangleScene().Nodes[0]);
        node.Name = ToUtf8(image.filename());
        CoreEngine::ITexture* loaded = resources.CreateTextureFromMemory(nullptr, 0);
        node.Meshes[0].Material.BaseColorTexture = loaded;
        scene.Textures.push_back({loaded, ToUtf8(image), nullptr, {}});
    }
    return scene;
}

static bool SaveGltf(const Model::ImportedScene& scene, const std::filesystem::path& file)
{
    return Model::GltfSceneExporter().ExportScene(scene, ToUtf8(file).c_str());
}

static auto OpenGltf(ExportResources& resources, const std::filesystem::path& file)
{
    return Model::GltfSceneImporter(&resources).ImportScene(ToUtf8(file).c_str(), 1000);
}

void TestGltfExportFiles() {
    std::cout << "[RUN] Checking the files of an exported glTF...\n";
    namespace Fs = std::filesystem;
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const Fs::path folder = root / u8"mô hình gỗ";
    Fs::create_directories(folder);
    ExportResources resources;
    const Fs::path texture = Fs::path(TEST_ASSET_DIR) / "features/textures/texture.png";

    // Tên có dấu và dấu cách, ở thư mục, file và ảnh.
    const Fs::path wood = folder / u8"ảnh gỗ.png", target = folder / u8"cảnh 1.gltf";
    Fs::copy_file(texture, wood);
    assert(SaveGltf(SceneWithImages(resources, {wood}), target));
    assert(Fs::exists(folder / u8"cảnh 1.bin") && ReadFileBytes(folder / u8"cảnh 1_textures" / u8"ảnh gỗ.png") == ReadFileBytes(texture));
    auto scene = OpenGltf(resources, target);
    assert(scene && scene->Warnings.empty() && scene->Nodes[0].Meshes[0].Material.BaseColorTexture);

    // Xuất đè lên chính file vừa mở: ảnh nguồn cũng là ảnh đích.
    assert(SaveGltf(*scene, target) && CountEntries(folder / u8"cảnh 1_textures") == 1);
    scene = OpenGltf(resources, target);
    assert(
        scene && ImageBytesOf(*scene, scene->Nodes[0].Meshes[0].Material.BaseColorTexture) == ReadFileBytes(texture)
    );
    Fs::remove_all(root);
    std::cout << "  -> Exported glTF files PASS!\n";
}

void TestGltfExportFilesFailedSave()
{
    namespace Fs = std::filesystem;
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const Fs::path folder = root / u8"mô hình gỗ";
    Fs::create_directories(folder);
    ExportResources resources;
    const Fs::path wood = folder / u8"ảnh gỗ.png", target = folder / u8"cảnh 1.gltf";
    Fs::copy_file(Fs::path(TEST_ASSET_DIR) / "features/textures/texture.png", wood);
    assert(SaveGltf(SceneWithImages(resources, {wood}), target));
    const auto scene = OpenGltf(resources, target);
    assert(scene);

    // Xuất thất bại: file cũ còn nguyên, không để lại file tạm.
    const std::string oldJson = ReadFileBytes(target), oldData = ReadFileBytes(folder / u8"cảnh 1.bin");
    const auto files = CountEntries(folder);
    Model::ImportedScene broken = *scene;
    broken.Nodes[0].Position.x = std::numeric_limits<float>::quiet_NaN();
    assert(
        !SaveGltf(broken, target) && !SaveGltf(SceneWithImages(resources, {folder / "missing.png"}), target) &&
        !SaveGltf(*scene, folder / "no such folder" / "x.glb")
    );
    Fs::create_directory(folder / "taken.gltf"); // một thư mục đã chiếm tên file đích
    assert(!SaveGltf(MakeTriangleScene(), folder / "taken.gltf"));
    Fs::remove(folder / "taken.gltf");
    assert(
        ReadFileBytes(target) == oldJson && ReadFileBytes(folder / u8"cảnh 1.bin") == oldData &&
        CountEntries(folder) == files
    );
    Fs::remove_all(root);
    std::cout << "  -> Failed glTF export PASS!\n";
}

void TestGltfExportFilesTwinImages()
{
    namespace Fs = std::filesystem;
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const Fs::path folder = root / u8"mô hình gỗ";
    Fs::create_directories(folder);
    ExportResources resources;
    Fs::create_directories(folder / "a");
    Fs::create_directories(folder / "b");
    const Fs::path texture = Fs::path(TEST_ASSET_DIR) / "features/textures/texture.png";

    // Hai ảnh khác nhau trùng tên (Windows không phân biệt hoa thường), và một ảnh dùng hai lần.
    std::ofstream(folder / "a/wood.png", std::ios::binary) << ReadFileBytes(texture);
    std::ofstream(folder / "b/Wood.png", std::ios::binary) << ReadFileBytes(texture.parent_path() / "alpha_disc.png");
    const auto twins =
        SceneWithImages(resources, {folder / "a/wood.png", folder / "b/Wood.png", folder / "a/wood.png"});
    assert(SaveGltf(twins, root / "twins.gltf") && CountEntries(root / "twins_textures") == 2);
    assert(SaveGltf(twins, root / "twins.glb"));
    for (const char* name : { "twins.gltf", "twins.glb" }) {
        const auto again = OpenGltf(resources, root / name);
        assert(again && again->Nodes.size() == 4); // thêm node gốc
        for (size_t i = 0; i < 3; ++i) {
            assert(
                ImageBytesOf(*again, again->Nodes[i + 1].Meshes[0].Material.BaseColorTexture) ==
                ImageBytesOf(twins, twins.Nodes[i].Meshes[0].Material.BaseColorTexture)
            );
        }
        assert(GltfReader::ReadFile(root / name).Images.size() == 2);
    }
    Fs::remove_all(root);
    std::cout << "  -> Exported glTF image names PASS!\n";
}

void TestGltfExportFilesImageFormats()
{
    namespace Fs = std::filesystem;
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const Fs::path folder = root / u8"mô hình gỗ";
    Fs::create_directories(folder);
    ExportResources resources;

    // Ảnh không phải PNG hay JPEG được đổi sang PNG, giữ nguyên hàng và kênh màu. BMP 2x2, hàng dưới đứng trước, thứ tự BGR.
    const std::vector<unsigned char> bmp{ 'B', 'M', 70, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 1, 0, 24, 0, 0, 0, 0, 0, 16, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        255, 0, 0, 255, 255, 255, 0, 0, 0, 0, 255, 0, 255, 0, 0, 0 }; // dưới: xanh dương, trắng; trên: đỏ, lục
    std::ofstream(folder / "paint.bmp", std::ios::binary).write(reinterpret_cast<const char*>(bmp.data()), static_cast<std::streamsize>(bmp.size()));
    assert(SaveGltf(SceneWithImages(resources, {folder / "paint.bmp"}), root / "paint.gltf"));
    const std::string png = ReadFileBytes(root / "paint_textures/paint.png");
    assert(png.substr(0, 4) == "\x89PNG" && GltfReader::ReadFile(root / "paint.gltf").Images[0].Uri == "paint_textures/paint.png");
    int width = 0, height = 0, channels = 0;
    stbi_set_flip_vertically_on_load(false);
    unsigned char* pixels = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(png.data()), static_cast<int>(png.size()), &width, &height, &channels, 3);
    assert(pixels && width == 2 && height == 2);
    assert(std::equal(pixels, pixels + 12, std::vector<unsigned char>{ 255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255 }.begin()));
    stbi_image_free(pixels);
    // File không phải ảnh, dù tên là .png.
    std::ofstream(folder / "text.png") << "not an image";
    assert(
        !SaveGltf(SceneWithImages(resources, {folder / "text.png"}), root / "text.gltf") &&
        !Fs::exists(root / "text.gltf") && !Fs::exists(root / "text_textures")
    );
    Fs::remove_all(root);
    std::cout << "  -> Exported glTF image formats PASS!\n";
}

void TestGltfExportFilesWithoutMeshes()
{
    namespace Fs = std::filesystem;
    const auto root = WriteModelFiles("ip_gltf_export", {});
    ExportResources resources;

    // Chỉ có đèn: không có file .bin.
    Model::ImportedScene lamp;
    lamp.Nodes.emplace_back().Lights.emplace_back();
    assert(
        SaveGltf(lamp, root / "lamp.gltf") && !Fs::exists(root / "lamp.bin") &&
        OpenGltf(resources, root / "lamp.gltf")->Nodes[0].Lights.size() == 1
    );
    assert(!SaveGltf({}, root / "empty.gltf") && !Fs::exists(root / "empty.gltf"));
    assert(!Model::GltfSceneExporter().ExportScene(lamp, "") && !Model::GltfSceneExporter().ExportScene(lamp, nullptr));
    assert(SaveGltf(lamp, root / "UPPER.GLB") && ReadFileBytes(root / "UPPER.GLB").substr(0, 4) == "glTF");
    Fs::remove_all(root);
    std::cout << "  -> Exported glTF without meshes PASS!\n";
}

// Ảnh nguồn nằm trong thư mục ảnh của file đích không được bị ghi đè bằng ảnh khác trùng tên: lần xuất sau còn đọc nó.
void TestGltfExportKeepsSourceImages() {
    std::cout << "[RUN] Exporting twice over the images the scene uses...\n";
    namespace Fs = std::filesystem;
    const Fs::path textures = Fs::path(TEST_ASSET_DIR) / "features/textures";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    Fs::create_directories(root / "other");
    Fs::create_directories(root / "scene_textures");
    Fs::copy_file(textures / "texture.png", root / "other/wood.png");
    Fs::copy_file(textures / "alpha_disc.png", root / "scene_textures/wood.png");
    const std::string first = ReadFileBytes(root / "other/wood.png"), second = ReadFileBytes(root / "scene_textures/wood.png");
    ExportResources resources;
    Model::ImportedScene scene;
    for (const char* image : { "other/wood.png", "scene_textures/wood.png" }) {
        CoreEngine::ITexture* texture = resources.CreateTextureFromMemory(nullptr, 0);
        scene.Nodes.emplace_back(MakeTriangleScene().Nodes[0]).Meshes[0].Material.BaseColorTexture = texture;
        scene.Textures.push_back({ texture, ToUtf8(root / image), nullptr, {} });
    }
    const std::string file = ToUtf8(root / "scene.gltf");
    for (int i = 0; i < 2; ++i) {
        assert(Model::GltfSceneExporter().ExportScene(scene, file.c_str()));
        assert(ReadFileBytes(root / "scene_textures/wood.png") == second);
        const auto again = Model::GltfSceneImporter(&resources).ImportScene(file.c_str(), 1000);
        assert(again && again->Nodes.size() == 3); // thêm node gốc
        assert(ImageBytesOf(*again, again->Nodes[1].Meshes[0].Material.BaseColorTexture) == first);
        assert(ImageBytesOf(*again, again->Nodes[2].Meshes[0].Material.BaseColorTexture) == second);
    }
    assert(std::distance(Fs::directory_iterator(root / "scene_textures"), Fs::directory_iterator()) == 2);
    Fs::remove_all(root);
    std::cout << "  -> Source images PASS!\n";
}

// Một file đích không thay được: mọi file cũ còn nguyên, kể cả những file đứng trước nó.
void TestGltfExportRestoresFiles() {
    std::cout << "[RUN] Exporting over files that can't be replaced...\n";
    namespace Fs = std::filesystem;
    const auto root = WriteModelFiles("ip_gltf_export", {});
    ExportResources resources;
    CoreEngine::ITexture* texture = resources.CreateTextureFromMemory(nullptr, 0);
    const auto makeScene = [&](const char* image, float x) {
        Model::ImportedScene scene = MakeTriangleScene();
        scene.Nodes[0].Meshes[0].Data.Positions[0].x = x;
        scene.Nodes[0].Meshes[0].Material.BaseColorTexture = texture;
        const std::string bytes = ReadFileBytes(Fs::path(TEST_ASSET_DIR) / "features/textures" / image);
        scene.Textures.push_back({ texture, "picture", std::make_shared<const std::vector<unsigned char>>(bytes.begin(), bytes.end()), {} });
        return scene;
    };
    const auto snapshot = [&] {
        std::map<std::string, std::string> files;
        for (const auto& entry : Fs::recursive_directory_iterator(root)) {
            if (entry.is_regular_file()) files[ToUtf8(entry.path())] = ReadFileBytes(entry.path());
        }
        return files;
    };
    const std::string file = ToUtf8(root / "scene.gltf");
    // File của người dùng có tên giống file tạm: không bị đụng tới.
    const std::vector<std::string> notes{ "scene.gltf.tmp", "scene.bin.tmp", "scene.bin.old" };
    for (const std::string& name : notes) std::ofstream(root / name) << "mine";
    assert(Model::GltfSceneExporter().ExportScene(makeScene("texture.png", -1), file.c_str()));
    assert(Model::GltfSceneExporter().ExportScene(makeScene("alpha_disc.png", -2), file.c_str()));
    for (const std::string& name : notes) assert(ReadFileBytes(root / name) == "mine");
    const auto old = snapshot();
    assert(old.size() == 3 + notes.size());
#ifdef _WIN32 // hệ khác cho thay một file đang mở hoặc chỉ đọc
    {
        const std::ifstream reader(root / "scene.gltf", std::ios::binary); // như một chương trình đang xem file
        assert(!Model::GltfSceneExporter().ExportScene(makeScene("texture.png", -3), file.c_str()) && snapshot() == old);
    }
    constexpr Fs::perms Write = Fs::perms::owner_write | Fs::perms::group_write | Fs::perms::others_write;
    for (const char* name : { "scene.bin", "scene.gltf" }) {
        Fs::permissions(root / name, Write, Fs::perm_options::remove);
        assert((Fs::status(root / name).permissions() & Fs::perms::owner_write) == Fs::perms::none);
        assert(!Model::GltfSceneExporter().ExportScene(makeScene("texture.png", -3), file.c_str()) && snapshot() == old);
        Fs::permissions(root / name, Write, Fs::perm_options::add);
    }
#endif
    assert(Model::GltfSceneExporter().ExportScene(makeScene("texture.png", -3), file.c_str()) && snapshot().size() == old.size() && snapshot() != old);
    Fs::remove_all(root);
    std::cout << "  -> Older files PASS!\n";
}
}

// Tên các file và thư mục đi kèm: .gltf có .bin và thư mục ảnh, .glb không có gì.
static void TestGltfExportCompanionNames()
{
    using Names = std::vector<std::string>;
    const Model::GltfSceneExporter exporter;
    assert((exporter.GetCompanionNames("D:/x/car.gltf") == Names{"car.bin", "car_textures"}));
    assert(exporter.GetCompanionNames("D:/x/car.glb").empty() && exporter.GetCompanionNames("car.GLB").empty());
    std::cout << "  -> glTF export companion names PASS!\n";
}

std::vector<TestCase> GetGltfExportFileTests()
{
    return {
        {"GltfExportFiles", TestGltfExportFiles},
        {"GltfExportFilesFailedSave", TestGltfExportFilesFailedSave},
        {"GltfExportFilesTwinImages", TestGltfExportFilesTwinImages},
        {"GltfExportFilesImageFormats", TestGltfExportFilesImageFormats},
        {"GltfExportFilesWithoutMeshes", TestGltfExportFilesWithoutMeshes},
        {"GltfExportKeepsSourceImages", TestGltfExportKeepsSourceImages},
        {"GltfExportRestoresFiles", TestGltfExportRestoresFiles},
        {"GltfExportCompanionNames", TestGltfExportCompanionNames},
    };
}
