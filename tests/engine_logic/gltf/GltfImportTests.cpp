#include "../../ActiveAssert.hpp"
#include "../EngineLogicTests.hpp"
#include "GltfTestFiles.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <ECS/ECS.hpp>
#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

using namespace CoreEngine;
using namespace Model;

namespace
{
void TestGltfImportGeometry() {
    std::cout << "[RUN] Importing glTF geometry...\n";
    const std::string node = R"("nodes":[{"mesh":0}],"meshes":[{"name":"shape","primitives":[)";

    // Hai tam giác gập vuông góc, chung hai đỉnh. Đặc tả: không có NORMAL thì normal phẳng, nên đỉnh chung phải tách, và
    // TANGENT của file bị bỏ.
    {
        GlbBuilder file;
        const int positions = file.AddFloats({ 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1 }, "VEC3");
        const int coordinates = file.AddFloats({ 0, 0, 1, 0, 0, 1, 1, 1 }, "VEC2");
        const int tangents = file.AddFloats({ 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1 }, "VEC4");
        const int indices = file.AddIndices({ 0, 1, 2, 0, 3, 1 });
        const auto scene = ImportGltf(file.Write(node + std::format(R"({{"attributes":{{"POSITION":{},"TEXCOORD_0":{},"TANGENT":{}}},"indices":{}}}]}}])", positions, coordinates, tangents, indices)));
        assert(scene && scene->CountMeshes() == 1 && scene->Nodes[0].Meshes[0].Name == "shape");
        const MeshData& data = scene->Nodes[0].Meshes[0].Data;
        assert(data.IsValid() && data.Positions.size() == 6 && data.Normals.size() == 6 && data.Indices.size() == 6);
        for (size_t i = 0; i < 6; ++i) assert(Vec3Equal(data.Normals[data.Indices[i]], i < 3 ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0)));
        assert(data.Tangents.size() == 6);
        for (size_t i = 0; i < 3; ++i) assert(Vec3Equal(data.Tangents[data.Indices[i]], { 1, 0, 0 })); // không phải (0, 0, 1) của file
        assert(data.TextureCoordinates[data.Indices[2]] == glm::vec2(0, 0) && data.TextureCoordinates[data.Indices[0]] == glm::vec2(0, 1)); // V lật
    }
    const auto quad = [&](const std::string& mode, const std::vector<uint16_t>& indices) {
        GlbBuilder file;
        const int positions = file.AddFloats({ 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0 }, "VEC3");
        const int normals = file.AddFloats({ 0, 0, 2, 0, 0, 1, 0, 0, 1, 0, 0, 1 }, "VEC3"); // normal đầu tiên không dài 1
        const std::string indexKey = indices.empty() ? "" : std::format(R"("indices":{},)", file.AddIndices(indices));
        return ImportGltf(file.Write(node + std::format(R"({{"attributes":{{"POSITION":{},"NORMAL":{}}},{}"mode":{}}}]}}])", positions, normals, indexKey, mode)));
    };
    using Indices = std::vector<unsigned int>;
    assert(quad("5", {})->Nodes[0].Meshes[0].Data.Indices == (Indices{ 0, 1, 2, 1, 3, 2 }));
    assert(quad("6", {})->Nodes[0].Meshes[0].Data.Indices == (Indices{ 1, 2, 0, 2, 3, 0 }));
    assert(Vec3Equal(quad("4", { 0, 1, 2 })->Nodes[0].Meshes[0].Data.Normals[0], { 0, 0, 1 }));
    // Đỉnh không tam giác nào dùng bị bỏ và chỉ số được đánh lại; hai chỉ số thừa ở cuối không thành tam giác.
    const auto partial = quad("4", { 3, 2, 1, 0, 1 });
    assert(partial->Nodes[0].Meshes[0].Data.Positions.size() == 3 && partial->Nodes[0].Meshes[0].Data.Indices == (Indices{ 2, 1, 0 }));
    assert(Vec3Equal(partial->Nodes[0].Meshes[0].Data.Positions[2], { 1, 1, 0 }));
    assert(!quad("4", { 0, 1, 4 })); // chỉ số bằng số đỉnh
    for (const char* mode : { "0", "1", "2", "3" }) {
        const auto scene = quad(mode, {});
        assert(scene && scene->CountMeshes() == 0 && HasWarning(*scene, "points or lines"));
    }

    {
        GlbBuilder file;
        const int positions = file.AddFloats({ 0, 0, 0, 1, 0, 0, 0, 1, 0 }, "VEC3");
        const int colors = file.Add(std::vector<uint8_t>{ 255, 0, 0, 0, 255, 0, 0, 0, 51 }, GltfComponentType::UnsignedByte, "VEC3", true);
        const int shortNormals = file.AddFloats({ 0, 0, 1 }, "VEC3");
        const std::string triangle = std::format(R"({{"attributes":{{"POSITION":{},"COLOR_0":{}}}}})", positions, colors);
        const std::string points = std::format(R"({{"attributes":{{"POSITION":{}}},"mode":0}})", positions);
        const auto scene = ImportGltf(file.Write(node + triangle + "," + points + "]}]"));
        assert(scene && scene->CountMeshes() == 1 && scene->Warnings.size() == 1 && HasWarning(*scene, "points or lines"));
        const Model::ImportedMesh& mesh = scene->Nodes[0].Meshes[0];
        assert(mesh.Name == "shape-0" && mesh.HasVertexColors);
        assert(mesh.Data.Colors[0].Red == 1 && mesh.Data.Colors[0].Green == 0 && mesh.Data.Colors[0].Alpha == 1 && FloatEqual(mesh.Data.Colors[2].Blue, 0.2f));
        // Số phần tử của các thuộc tính phải bằng nhau.
        assert(!ImportGltf(file.Write(node + std::format(R"({{"attributes":{{"POSITION":{},"NORMAL":{}}}}}]}}])", positions, shortNormals))));
        // Mesh không có vị trí thì không có gì để vẽ.
        const auto empty = ImportGltf(file.Write(node + R"({"attributes":{}}]}])"));
        assert(empty && empty->CountMeshes() == 0 && HasWarning(*empty, "shape"));
    }
    {
        GlbBuilder file;
        const int positions = file.AddFloats({ 0, 0, 0, 1, 0, 0, 0, std::numeric_limits<float>::quiet_NaN(), 0 }, "VEC3");
        assert(!ImportGltf(file.Write(node + std::format(R"({{"attributes":{{"POSITION":{}}}}}]}}])", positions))));
    }
    std::cout << "  -> glTF geometry PASS!\n";
}

// Số node bị báo có shear khi mỗi ma trận là một node của file glTF.
size_t CountShearedNodes(const std::vector<glm::mat4>& matrices)
{
    std::string nodes, roots;
    for (size_t n = 0; n < matrices.size(); ++n)
    {
        std::string numbers;
        for (int i = 0; i < 16; ++i) numbers += std::format("{}{:.9g}", i ? "," : "", matrices[n][i / 4][i % 4]);
        nodes += std::format(R"({}{{"matrix":[{}]}})", n ? "," : "", numbers);
        roots += std::format("{}{}", n ? "," : "", n);
    }
    const auto scene = ImportGltf(
        GltfJson(R"("nodes":[)" + nodes + R"(],"scenes":[{"nodes":[)" + roots + R"(]}],"scene":0)"), nullptr, {}, 100000
    );
    assert(scene);
    return static_cast<size_t>(std::count_if(scene->Nodes.begin(), scene->Nodes.end(), [](const auto& node) {
        return node.HasShear;
    }));
}

// Shear được tìm ra theo tỉ lệ của node: node rất nhỏ (cm, mm) và rất lớn được xét như nhau.
void TestGltfImportShearScale()
{
    std::cout << "[RUN] Finding the shear of tiny and huge glTF nodes...\n";
    for (const float scale : {10000.0f, 1000.0f, 1.0f, 0.01f, 1e-3f, 1e-4f})
    {
        assert(CountShearedNodes(ShearedMatrices(2000, scale, 0.0f)) == 0);
        assert(CountShearedNodes(ShearedMatrices(200, scale, 1.0f)) == 200);
    }
    // Node bị ép dẹt, một cột chỉ còn nhiễu làm tròn: không phải shear.
    glm::mat4 flat(1.0f);
    flat[1] = glm::vec4(1e-9f, 0.0f, 0.0f, 0.0f);
    assert(CountShearedNodes({flat}) == 0);
    std::cout << "  -> glTF shear scale PASS!\n";
}

// Các test so phép quay dựa vào hàm này: lệch 0,05 độ không phải cùng một phép quay.
void TestGltfImportRotationCompare()
{
    std::cout << "[RUN] Comparing rotations of the glTF tests...\n";
    const glm::vec3 axis(0.0f, 0.0f, 1.0f);
    const glm::quat turn = glm::angleAxis(glm::radians(40.0f), axis);
    assert(IsSameRotation(turn, turn) && IsSameRotation(turn, -turn));
    assert(!IsSameRotation(turn, glm::angleAxis(glm::radians(40.05f), axis)));
    std::cout << "  -> Rotation compare PASS!\n";
}

void TestGltfImportNodes() {
    std::cout << "[RUN] Importing glTF nodes...\n";
    const std::filesystem::path assets = std::filesystem::path(TEST_ASSET_DIR) / "features/gltf";
    const auto load = [&](const char* name) { return Model::GltfSceneImporter(nullptr).ImportScene((assets / name).string().c_str(), 1000); };

    const glm::mat4 expected = glm::translate(glm::mat4(1), { 1, 2, 3 }) * glm::rotate(glm::mat4(1), glm::radians(90.0f), { 0, 1, 0 }) * glm::scale(glm::mat4(1), { -2, 3, 4 });
    const auto importMatrix = [](const glm::mat4& matrix) {
        std::string numbers;
        for (int i = 0; i < 16; ++i) numbers += std::format("{}{}", i ? "," : "", matrix[i / 4][i % 4]);
        return ImportGltf(GltfJson(R"("nodes":[{"matrix":[)" + numbers + "]}]"))->Nodes[0];
    };
    const auto recompose = [](const Model::ImportedNode& node) {
        return glm::translate(glm::mat4(1), node.Position) * glm::mat4_cast(node.Rotation) * glm::scale(glm::mat4(1), node.Scale);
    };
    const auto matches = [&](const glm::mat4& matrix) {
        const Model::ImportedNode node = importMatrix(matrix);
        const glm::mat4 actual = recompose(node);
        for (int i = 0; i < 16; ++i) if (!FloatEqual(actual[i / 4][i % 4], matrix[i / 4][i % 4], 1e-5f)) return false;
        return !node.HasShear && FloatEqual(glm::length(node.Rotation), 1.0f);
    };
    assert(matches(expected) && matches(glm::mat4(1)));
    // Một, hai hoặc cả ba trục bị ép về 0: vẫn phải ra một phép xoay hợp lệ.
    for (const glm::vec3& scale : { glm::vec3(2, 0, 3), glm::vec3(0, 0, 3), glm::vec3(0) }) assert(matches(glm::rotate(glm::mat4(1), 0.5f, { 0, 1, 0 }) * glm::scale(glm::mat4(1), scale)));

    assert(load("shear.gltf")->Nodes[0].HasShear);

    const auto lights = load("lights.gltf"); // 4 node gốc: thêm một node cha
    assert(lights && lights->Nodes.size() == 6 && lights->Nodes[0].Parent == -1);
    for (size_t i = 1; i < lights->Nodes.size(); ++i) assert(lights->Nodes[i].Parent >= 0 && lights->Nodes[i].Parent < static_cast<int>(i));
    const auto sun = std::find_if(lights->Nodes.begin(), lights->Nodes.end(), [](const auto& node) { return node.Name == "Sun"; });
    assert(sun != lights->Nodes.end() && sun->Lights.size() == 1 && sun->Lights[0].Name == "Sun"); // tên node, không phải "SunLight"
    assert(Vec3Equal(sun->Lights[0].Color, { 1, 1, 0.9f }) && sun->Lights[0].Intensity == 3.0f && sun->Lights[0].Type == Model::LightType::Directional);

    const std::string onlyLight = GltfJson(R"("nodes":[{"extensions":{"KHR_lights_punctual":{"light":0}}}],"extensions":{"KHR_lights_punctual":{"lights":[{"type":"point"}]}})");
    assert(ImportGltf(onlyLight)->Nodes[0].Lights.size() == 1);
    assert(!ImportGltf(GltfJson(""))); // không có node nào
    // Chỉ node của scene được chọn; thứ tự cha trước con, theo chiều sâu.
    const auto second = ImportGltf(GltfJson(R"("nodes":[{"name":"a"},{"name":"b","children":[2,4]},{"name":"c","children":[3]},{"name":"d"},{"name":"e"}],"scenes":[{"nodes":[0]},{"nodes":[1]}],"scene":1)"));
    std::string names;
    for (const auto& node : second->Nodes) names += node.Name;
    assert(names == "bcde" && second->Nodes[1].Parent == 0 && second->Nodes[2].Parent == 1 && second->Nodes[3].Parent == 0 && HasWarning(*second, "scene"));

    // Quá maxEntities thì gộp: 1 node và 1 mesh cần 2 entity.
    const std::string triangle = (assets / "triangle.gltf").string();
    assert(Model::GltfSceneImporter(nullptr).ImportScene(triangle.c_str(), 1)->Flattened);
    assert(!Model::GltfSceneImporter(nullptr).ImportScene(triangle.c_str(), 1000)->Flattened);
    assert(!Model::GltfSceneImporter(nullptr).ImportScene(nullptr, 1000) && !Model::GltfSceneImporter(nullptr).ImportScene("", 1000));
    assert(!load("invalid.gltf") && !load("missing.gltf"));
    // Tính năng không đọc được phải được báo.
    const auto fox = Model::GltfSceneImporter(nullptr).ImportScene((std::filesystem::path(TEST_ASSET_DIR) / "models/gltf/Fox.gltf").string().c_str(), 1000);
    assert(
        fox->Animations.size() == 3 && !HasWarning(*fox, "animation") && !HasWarning(*fox, "skin") &&
        fox->Skins.size() == 1
    );
    std::cout << "  -> glTF nodes PASS!\n";
}

// Extension trong extensionsRequired mà ta không hiểu làm đổi cả cách đọc dữ liệu (nén), nên phải từ chối; extension chỉ
// đổi vẻ ngoài thì mở và báo.
void TestGltfImportExtensions() {
    std::cout << "[RUN] Importing files that require glTF extensions...\n";
    const std::filesystem::path assets = std::filesystem::path(TEST_ASSET_DIR) / "features/gltf";
    const std::string triangle = ReadFileBytes(assets / "triangle.gltf");
    const auto require = [&](const std::string& extension) {
        const std::string members = "\"extensionsUsed\":[\"" + extension + "\"],\"extensionsRequired\":[\"" + extension + "\"],";
        return ImportGltf(std::string(triangle).insert(triangle.find('{') + 1, members), nullptr, assets);
    };
    for (const char* refused : { "KHR_draco_mesh_compression", "EXT_meshopt_compression", "KHR_texture_basisu", "ACME_unknown" }) assert(!require(refused));
    for (const char* ignored : {"KHR_materials_clearcoat", "KHR_texture_transform", "KHR_animation_pointer"})
    {
        const auto scene = require(ignored);
        assert(scene && scene->CountMeshes() == 1 && scene->Warnings.size() == 1 && HasWarning(*scene, ignored));
    }
    for (const char* supported :
         {"KHR_mesh_quantization", "KHR_lights_punctual", "KHR_node_visibility", "KHR_materials_unlit"})
        assert(require(supported)->Warnings.empty());

    // File nén bằng meshopt có buffer không có dữ liệu: lỗi phải nêu extension chứ không phải buffer.
    try {
        Model::GltfSceneImporter(nullptr).ImportDocument(GltfReader::Read(AsBytes(GltfJson(R"("nodes":[{}],"buffers":[{"byteLength":4}],"extensionsRequired":["EXT_meshopt_compression"])")), {}), {}, 1000);
        assert(false && "not refused");
    } catch (const GltfError& error) {
        assert(std::string(error.what()).find("EXT_meshopt_compression") != std::string::npos);
    }
    std::cout << "  -> glTF extensions PASS!\n";
}

// Resource manager nhận mọi byte ảnh: file hỏng có thể làm hỏng cả ảnh nhúng.
class AcceptingResources : public ConfiguredResources {
public:
    CoreEngine::ITexture* CreateTexture(
        const std::string&,
        CoreEngine::TextureColorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& = {}
    ) override
    {
        return &texture;
    }
    CoreEngine::ITexture* CreateTextureFromMemory(
        const unsigned char*,
        unsigned int,
        CoreEngine::TextureColorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& = {}
    ) override
    {
        return &texture;
    }
};

// Mỗi file nhỏ bị cắt ở mọi độ dài và bị đổi từng byte. Kết quả phải là một cảnh dùng được hoặc bị từ chối bằng GltfError:
// không crash, không treo, không ngoại lệ khác.
void TestGltfImportDamagedFiles() {
    std::cout << "[RUN] Importing damaged glTF files...\n";
    const std::filesystem::path features = std::filesystem::path(TEST_ASSET_DIR) / "features";
    // mask 0: cắt ở mọi độ dài; khác 0: XOR từng byte với mask. Trả về số lần nhập được và số lần bị từ chối.
    const auto damage = [](const std::filesystem::path& path, char mask) {
        AcceptingResources resources;
        std::pair<size_t, size_t> counts;
        const std::string original = ReadFileBytes(path);
        std::string changed = original;
        for (size_t i = 0; i < original.size(); ++i) {
            changed[i] = static_cast<char>(original[i] ^ mask);
            const auto scene = ImportGltf(mask ? changed : original.substr(0, i), &resources, path.parent_path());
            changed[i] = original[i];
            ++(scene ? counts.first : counts.second);
            if (!scene) continue;
            for (const auto& node : scene->Nodes) for (const auto& mesh : node.Meshes) assert(mesh.Data.IsValid());
            for (const auto& animation : scene->Animations)
            {
                for (const auto& channel : animation.Channels)
                {
                    assert(channel.Node >= 0 && channel.Node < static_cast<int>(scene->Nodes.size()));
                    assert(channel.Times.size() == channel.Values.size());
                    assert(std::is_sorted(channel.Times.begin(), channel.Times.end()));
                }
            }
        }
        return counts;
    };
    std::vector<std::future<std::pair<size_t, size_t>>> runs; // khoảng 34.000 lần nhập: chia cho nhiều luồng
    for (const char* name :
         {"glb/embedded.glb",
          "glb/shared-image.glb",
          "gltf/lights.gltf",
          "gltf/normal_map.gltf",
          "gltf/animation.gltf",
          "gltf/cameras.gltf",
          "gltf/visibility.gltf"})
    {
        for (const char mask : { '\0', '\xFF', '\x01' }) runs.push_back(std::async(std::launch::async, damage, features / name, mask));
    }
    size_t imported = 0, refused = 0;
    for (auto& run : runs) {
        const auto [importedByRun, refusedByRun] = run.get();
        imported += importedByRun;
        refused += refusedByRun;
    }
    assert(imported > 0 && refused > 0);
    std::cout << "  -> Damaged glTF files PASS! (" << imported << " imported, " << refused << " refused)\n";
}

// Camera của file: số đo giữ nguyên, hướng nhìn theo node, và camera hỏng bị bỏ kèm cảnh báo.
void TestGltfImportCameras()
{
    std::cout << "[RUN] Reading the cameras of a glTF file...\n";
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/cameras.gltf").string();
    const auto scene = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(scene && scene->Nodes.size() == 5);
    const auto hasCamera = [&](size_t node) {
        return scene->Nodes[node].Camera.has_value();
    };
    assert(!hasCamera(0) && hasCamera(1) && hasCamera(2) && hasCamera(3) && !hasCamera(4));
    const Model::ImportedCamera wide = scene->Nodes[1].Camera.value_or(Model::ImportedCamera());
    assert(wide.Type == Model::CameraType::Perspective && FloatEqual(wide.FovY, 0.7f));
    assert(FloatEqual(wide.NearClip, 0.01f) && FloatEqual(wide.FarClip, 50) && FloatEqual(wide.AspectRatio, 1.5f));
    assert(FloatEqual(wide.Exposure, -1.5f) && !wide.HasFixedAspectRatio);
    const Model::ImportedCamera endless = scene->Nodes[2].Camera.value_or(Model::ImportedCamera());
    assert(FloatEqual(endless.FovY, 1) && endless.FarClip == 0 && endless.AspectRatio == 0 && endless.Exposure == 0);
    const Model::ImportedCamera flat = scene->Nodes[3].Camera.value_or(Model::ImportedCamera());
    assert(flat.Type == Model::CameraType::Orthographic && FloatEqual(flat.Height, 3)); // ymag là nửa chiều cao
    assert(FloatEqual(flat.AspectRatio, 2) && flat.NearClip == 0 && FloatEqual(flat.FarClip, 20));
    assert(scene->Warnings.size() == 1 && HasWarning(*scene, "'broken'"));

    const Unique<Node> root = Node::Create("Scene");
    const Node* model = Model::ModelNodeBuilder::Build(*scene, *root);
    const auto* camera = model->FindChild("wide")->GetComponent<CameraComponent>();
    assert(camera && camera->IsEnabled() && camera->GetProjection() == CoreEngine::CameraProjection::Perspective);
    assert(FloatEqual(camera->GetFovY(), 0.7f) && FloatEqual(camera->GetNearClip(), 0.01f));
    assert(FloatEqual(camera->GetFarClip(), 50) && FloatEqual(camera->GetExposure(), -1.5f));
    assert(camera->IsAspectRatioFromViewport() && FloatEqual(camera->GetAspectRatio(), 1.5f));
    assert(
        Vec3Equal(camera->GetPosition(), {1, 2, 3}) && Vec3Equal(camera->GetForward(), {-1, 0, 0})
    ); // xoay 90° quanh Y
    const auto* endlessCamera = model->FindChild("endless")->GetComponent<CameraComponent>();
    assert(endlessCamera->GetFarClip() == Model::UnlimitedFarClip);
    assert(endlessCamera->IsAspectRatioFromViewport() && endlessCamera->GetAspectRatio() == 1);
    const auto* ortho = model->FindChild("flat")->GetComponent<CameraComponent>();
    assert(
        ortho->GetProjection() == CoreEngine::CameraProjection::Orthographic &&
        FloatEqual(ortho->GetOrthographicHeight(), 3)
    );
    assert(!model->FindChild("broken")->GetComponent<CameraComponent>());

    const auto merged = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1);
    assert(merged && merged->Flattened && merged->Nodes.size() == 1 && !merged->Nodes[0].Camera);
    assert(HasWarning(*merged, "4 camera(s)"));

    // Tỉ lệ 0 hay âm trong file là số hỏng, không phải "không nêu".
    for (const char* ratio : {"0", "-1"})
    {
        const auto folder = WriteModelFiles(
            "ip_gltf_camera",
            {{"bad.gltf",
              std::string(
                  R"({"asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],"nodes":[{"name":"eye","camera":0}],)"
              ) + R"("cameras":[{"type":"perspective","perspective":{"yfov":1,"znear":0.1,"aspectRatio":)" +
                  ratio + "}}]}"}}
        );
        const auto bad = Model::GltfSceneImporter(nullptr).ImportScene((folder / "bad.gltf").string().c_str(), 1000);
        assert(bad && !bad->Nodes[0].Camera && HasWarning(*bad, "'eye'"));
        std::filesystem::remove_all(folder);
    }
    ECS::Shutdown();
    std::cout << "  -> Cameras PASS!\n";
}

// Node ẩn của file: mesh và đèn của nó và của mọi node con có component bị tắt.
void TestGltfImportNodeVisibility()
{
    std::cout << "[RUN] Hiding the hidden nodes of a glTF file...\n";
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/visibility.gltf").string();
    const auto scene = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(scene && scene->Warnings.empty() && scene->Nodes.size() == 6);
    for (const auto& node : scene->Nodes) assert(node.IsVisible == (node.Name != "hidden")); // cờ của riêng từng node

    const Unique<Node> root = Node::Create("Scene");
    const Node* model = Model::ModelNodeBuilder::Build(*scene, *root);
    const Node* hidden = model->FindChild("hidden");
    assert(model->GetComponent<MeshComponent>()->IsEnabled());
    assert(model->FindChild("shown")->GetComponent<MeshComponent>()->IsEnabled());
    assert(model->FindChild("lamp")->GetComponent<PointLightComponent>()->IsEnabled());
    assert(!hidden->GetComponent<PointLightComponent>()->IsEnabled());
    assert(!hidden->FindChild("child")->GetComponent<MeshComponent>()->IsEnabled());
    assert(!hidden->FindChild("childLamp")->GetComponent<PointLightComponent>()->IsEnabled());
    size_t enabled = 0, disabled = 0; // mesh hai phần của "hidden" nằm trên hai node con mà ModelNodeBuilder thêm
    model->Traverse([&](const Node& node) {
        assert(node.GetComponent<TransformComponent>()->IsEnabled());
        if (const auto* mesh = node.GetComponent<MeshComponent>()) ++(mesh->IsEnabled() ? enabled : disabled);
    });
    assert(enabled == 2 && disabled == 3);

    const auto merged = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1);
    assert(merged && merged->Flattened && merged->CountMeshes() == 2 && merged->Nodes[0].Lights.size() == 1);
    assert(HasWarning(*merged, "3 hidden node(s)"));
    ECS::Shutdown();
    std::cout << "  -> Hidden nodes PASS!\n";
}

// File có nhiều scene: người gọi được hỏi một lần, và chỉ khi có gì để chọn.
void TestGltfImportChooseScene()
{
    std::cout << "[RUN] Choosing the scene of a glTF file...\n";
    const std::string folder = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/").string();
    int calls = 0;
    std::optional<size_t> answer;
    const Model::SceneChooser choose = [&](const std::vector<std::string>& names, size_t defaultScene) {
        ++calls;
        assert((names == std::vector<std::string>{"one", "Scene 1", "three"}) && defaultScene == 1);
        return answer;
    };
    const auto load = [&](const char* name, const Model::SceneChooser& chooser) {
        return Model::SceneImporterFactory::Create(Model::SceneImporterSpec::Gltf, nullptr, chooser)
            ->ImportScene((folder + name).c_str(), 1000);
    };
    for (const size_t scene : {size_t{0}, size_t{1}, size_t{2}})
    {
        answer = scene;
        const auto chosen = load("scenes.gltf", choose);
        assert(chosen && chosen->CountMeshes() == scene + 1); // scene thứ i của file có i + 1 mesh
        assert(HasWarning(*chosen, "only scene " + std::to_string(scene) + " of 3"));
    }
    assert(calls == 3);
    answer = 3; // không có scene này
    const auto outside = load("scenes.gltf", choose);
    answer = std::nullopt; // người dùng bỏ
    const auto cancelled = load("scenes.gltf", choose);
    assert(!outside && !cancelled && calls == 5);
    const auto standard = load("scenes.gltf", {}); // không ai chọn: scene mặc định của file
    assert(standard && standard->CountMeshes() == 2 && HasWarning(*standard, "only scene 1 of 3"));
    const auto single = load("triangle.gltf", choose); // chỉ một scene: không hỏi
    assert(single && calls == 5);
    std::cout << "  -> Choosing a scene PASS!\n";
}

// Giới hạn entity tính node (cả node gốc thêm vào), từng primitive và từng đèn: đúng bằng giới hạn thì giữ cây node.
void TestGltfImportEntityLimit()
{
    std::cout << "[RUN] Importing a glTF file at the entity limit...\n";
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const std::string primitive = std::format(R"({{"attributes":{{"POSITION":{}}}}})", positions);
    const std::string meshes =
        std::format(R"("meshes":[{{"primitives":[{0},{0}]}},{{"primitives":[{0}]}}],)", primitive);
    // 2 node + 3 primitive + 1 đèn = 6 entity.
    const std::string oneRoot = file.Write(
        meshes +
        R"("extensions":{"KHR_lights_punctual":{"lights":[{"type":"point"}]}},)"
        R"("nodes":[{"mesh":0,"children":[1],"extensions":{"KHR_lights_punctual":{"light":0}}},{"mesh":1}])"
    );
    const auto kept = ImportGltf(oneRoot, nullptr, {}, 6);
    assert(kept && !kept->Flattened && kept->Nodes.size() == 2 && kept->Warnings.empty());
    const auto merged = ImportGltf(oneRoot, nullptr, {}, 5);
    assert(merged && merged->Flattened && merged->Nodes.size() == 1 && merged->CountMeshes() == 3);
    assert(merged->Nodes[0].Lights.size() == 1 && HasWarning(*merged, "up to 6 entities (limit 5)"));

    // Hai gốc: thêm node ROOT, nên 3 node + 2 primitive = 5 entity.
    const std::string twoRoots = file.Write(meshes + R"("nodes":[{"mesh":1},{"mesh":1}])");
    const auto pair = ImportGltf(twoRoots, nullptr, {}, 5);
    assert(pair && !pair->Flattened && pair->Nodes.size() == 3);
    const auto pairMerged = ImportGltf(twoRoots, nullptr, {}, 4);
    assert(pairMerged && pairMerged->Flattened && HasWarning(*pairMerged, "up to 5 entities (limit 4)"));
    std::cout << "  -> Entity limit PASS!\n";
}

}

std::vector<TestCase> GetGltfImportTests()
{
    return {
        {"GltfImportGeometry", TestGltfImportGeometry},
        {"GltfImportRotationCompare", TestGltfImportRotationCompare},
        {"GltfImportNodes", TestGltfImportNodes},
        {"GltfImportShearScale", TestGltfImportShearScale},
        {"GltfImportExtensions", TestGltfImportExtensions},
        {"GltfImportDamagedFiles", TestGltfImportDamagedFiles},
        {"GltfImportCameras", TestGltfImportCameras},
        {"GltfImportNodeVisibility", TestGltfImportNodeVisibility},
        {"GltfImportChooseScene", TestGltfImportChooseScene},
        {"GltfImportEntityLimit", TestGltfImportEntityLimit},
    };
}
