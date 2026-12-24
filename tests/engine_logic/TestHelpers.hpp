#pragma once
#include "../ActiveAssert.hpp"
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#ifndef TEST_ASSET_DIR
    #define TEST_ASSET_DIR "tests/assets"
#endif

// Helper: check float equality with epsilon
inline bool FloatEqual(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) < eps;
}

// Helper: check vec3 equality
inline bool Vec3Equal(const glm::vec3& a, const glm::vec3& b, float eps = 1e-3f) {
    return glm::length(a - b) < eps;
}

// Cùng một phép quay (q và -q là một), so từng thành phần. Không so bằng tích vô hướng: nó gần như phẳng khi hai phép quay
// sát nhau, dot > 1 - 1e-6 còn nhận hai phép quay lệch 0,16 độ.
inline bool IsSameRotation(const glm::quat& a, const glm::quat& b, float tolerance = 1e-4f)
{
    const float sign = glm::dot(a, b) < 0.0f ? -1.0f : 1.0f;
    const glm::vec4 difference(a.x - sign * b.x, a.y - sign * b.y, a.z - sign * b.z, a.w - sign * b.w);
    return glm::all(glm::lessThan(glm::abs(difference), glm::vec4(tolerance)));
}

// count ma trận, mỗi cái một phép xoay ngẫu nhiên (luôn cùng một dãy), tỉ lệ scale và một shear degrees độ giữa hai trục.
inline std::vector<glm::mat4> ShearedMatrices(size_t count, float scale, float degrees)
{
    std::mt19937 random(1); // NOLINT(bugprone-random-generator-seed): test cần cùng một dãy phép xoay mỗi lần chạy
    std::normal_distribution<float> normal;
    glm::mat4 shear(1.0f);
    shear[1][0] = std::tan(glm::radians(degrees));
    std::vector<glm::mat4> matrices;
    for (size_t i = 0; i < count; ++i)
    {
        const glm::quat rotation(normal(random), normal(random), normal(random), normal(random));
        matrices.push_back(
            glm::mat4_cast(glm::normalize(rotation)) * shear * glm::scale(glm::mat4(1.0f), glm::vec3(scale))
        );
    }
    return matrices;
}

// Ghi các file { tên, nội dung } vào một thư mục tạm riêng rồi trả về thư mục đó.
inline std::filesystem::path WriteModelFiles(const std::string& folder, const std::vector<std::pair<std::string, std::string>>& files) {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / folder;
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    for (const auto& [name, text] : files) std::ofstream(root / name) << text;
    return root;
}

inline std::string ReadFileBytes(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    assert(stream);
    return { std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>() };
}

inline std::string ToUtf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return { text.begin(), text.end() };
}

// Importer mà Editor chọn cho file: importer glTF riêng cho .gltf và .glb, Assimp cho định dạng khác.
class FileSceneImporter : public Model::ISceneImporter {
public:
    explicit FileSceneImporter(CoreEngine::BaseResourceManager* resources) : mResources(resources) {}
    std::unique_ptr<Model::ImportedScene> ImportScene(const char* file, size_t maxEntities) override {
        return Model::SceneImporterFactory::Create(Model::SceneImporterFactory::GetSpec(file ? file : ""), mResources)->ImportScene(file, maxEntities);
    }

private:
    CoreEngine::BaseResourceManager* mResources;
};

// Nguồn của texture mà vật liệu đang dùng, rỗng khi không có texture.
inline std::string SourceOf(const Model::ImportedScene& scene, const CoreEngine::ITexture* texture)
{
    const auto found = std::ranges::find(scene.Textures, texture, &Model::ImportedTexture::Texture);
    return found != scene.Textures.end() ? found->Source : std::string();
}

inline bool HasWarning(const Model::ImportedScene& scene, const std::string& text) {
    return std::any_of(scene.Warnings.begin(), scene.Warnings.end(), [&](const std::string& warning) { return warning.find(text) != std::string::npos; });
}

// Chỉ số của node đầu tiên có tên này.
inline int IndexOf(const Model::ImportedScene& scene, const std::string& name)
{
    const auto found = std::ranges::find(scene.Nodes, name, &Model::ImportedNode::Name);
    assert(found != scene.Nodes.end());
    return static_cast<int>(found - scene.Nodes.begin());
}

// Byte của ảnh mà texture này được tạo từ đó.
inline std::string ImageBytesOf(const Model::ImportedScene& scene, const CoreEngine::ITexture* texture) {
    for (const Model::ImportedTexture& known : scene.Textures) {
        if (known.Texture != texture) continue;
        if (known.EmbeddedBytes) return { known.EmbeddedBytes->begin(), known.EmbeddedBytes->end() };
        return ReadFileBytes(std::filesystem::path(std::u8string(known.Source.begin(), known.Source.end())));
    }
    assert(false && "texture not recorded");
    return {};
}

// Cảnh có một node mang một tam giác.
inline Model::ImportedScene MakeTriangleScene() {
    Model::ImportedScene scene;
    Model::ImportedNode& node = scene.Nodes.emplace_back();
    node.Name = "triangle";
    Model::ImportedMesh& mesh = node.Meshes.emplace_back();
    mesh.Name = "shape";
    mesh.Data.Positions = { { -1, 0, 0.1f }, { 1, 0, 0 }, { 0, 2, 0 } };
    mesh.Data.Normals.assign(3, { 0, 0, 2 }); // không dài 1
    mesh.Data.TextureCoordinates = { { 0, 0 }, { 1, 0 }, { 0, 1 } };
    mesh.Data.Indices = { 0, 1, 2 };
    return scene;
}

// Đặt các node của model vào tư thế của một clip tại một thời điểm (giây).
inline void PoseModel(const CoreEngine::Node& model, const std::string& clipName, float time)
{
    auto* animator = model.GetComponent<CoreEngine::AnimatorComponent>();
    assert(animator && animator->GetController());
    const auto clip = animator->GetController()->FindClip(clipName);
    assert(clip);
    animator->PreviewClip(*clip, time);
}
