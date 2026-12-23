// Force `assert()` to remain active even when the build system defines
// NDEBUG (Release presets, third-party toolchains). Without this guard the
// entire test suite silently degrades to a no-op because every check is an
// `assert(...)` call.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "ExitOnFailure.hpp"
#include <algorithm>
#include <iostream>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <tuple>
#include <variant>
#include <wx/defs.h>
#include <Model/Importers/AssimpModelImporter/AssimpModelImporter.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpBoundingBox.h>
#include <Model/Importers/AssimpModelImporter/AssimpSceneImporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/Gltf/GltfAccessorReader.hpp>
#include <Model/Gltf/GltfError.hpp>
#include <Model/Gltf/GltfReader.hpp>
#include <Model/Gltf/GltfSceneExporter.hpp>
#include <Model/Gltf/GltfSceneImporter.hpp>
#include <Model/Gltf/GltfUri.hpp>
#include <Model/Gltf/GltfWriter.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <ECS/ECS.hpp>
#include <ECS/EntityManager.hpp>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <stb_image.h>

// Math & Core
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

// Camera
#include <Camera/OrbitCamera/OrbitCamera.hpp>
#include <Camera/OrbitCamera/OrbitCameraController.hpp>

// Input
#include <Input/InputState.hpp>
#include <Input/Wx/WxMouseInput.hpp>
#include <Input/Wx/WxKeyboardInput.hpp>

// Importers
// (ModelImporter/ chain-of-responsibility folder removed; tests now use
// AssimpModelImporter directly.)

using OrbitCamera = Domain::Camera::OrbitCamera::OrbitCamera;
using OrbitCameraController = Domain::Camera::OrbitCamera::OrbitCameraController;
using namespace CoreEngine;
using namespace Model;

// Helper: check float equality with epsilon
bool FloatEqual(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) < eps;
}

// Helper: check vec3 equality
bool Vec3Equal(const glm::vec3& a, const glm::vec3& b, float eps = 1e-3f) {
    return glm::length(a - b) < eps;
}

void TestOrbitCamera() {
    std::cout << "[RUN] Testing OrbitCamera...\n";

    glm::vec3 target(0.0f, 1.0f, 0.0f);
    float distance = 10.0f;
    OrbitCamera camera(target, distance);

    // Initial position: Azimuth=0, Elevation=0 -> x=0, y=target.y, z=target.z + distance
    glm::vec3 initialPos = camera.GetPosition();
    assert(FloatEqual(initialPos.x, 0.0f));
    assert(FloatEqual(initialPos.y, 1.0f));
    assert(FloatEqual(initialPos.z, 10.0f));

    // Forward direction must point from eye to target: target - eye = (0, 1, 0) - (0, 1, 10) = (0, 0, -10) -> normalized (0, 0, -1)
    glm::vec3 forward = camera.GetForward();
    assert(Vec3Equal(forward, glm::vec3(0.0f, 0.0f, -1.0f)));

    // Up vector must be (0, 1, 0)
    glm::vec3 up = camera.GetUp();
    assert(Vec3Equal(up, glm::vec3(0.0f, 1.0f, 0.0f)));

    // Right vector must be (1, 0, 0)
    glm::vec3 right = camera.GetRight();
    assert(Vec3Equal(right, glm::vec3(1.0f, 0.0f, 0.0f)));

    // Test Zoom
    camera.Zoom(2.0f); // Zoom in by 2 -> distance should be 8.0f
    glm::vec3 zoomedPos = camera.GetPosition();
    assert(FloatEqual(zoomedPos.z, 8.0f));

    // Test Zoom Clamp to Min (kMinZoomDistance = 0.1f)
    camera.Zoom(100.0f);
    assert(camera.GetPosition().z >= 0.1f);

    // Test Rotation: Rotate Azimuth by 90 degrees (pi/2)
    OrbitCamera rotCam(glm::vec3(0.0f), 5.0f);
    rotCam.Rotate(glm::half_pi<float>(), 0.0f);
    glm::vec3 rotPos = rotCam.GetPosition();
    // At azimuth = pi/2, x = 5 * sin(pi/2) = 5, z = 5 * cos(pi/2) = 0
    assert(FloatEqual(rotPos.x, 5.0f));
    assert(FloatEqual(rotPos.z, 0.0f));

    // Test Elevation Clamping: cannot go beyond +/- 90 degrees
    rotCam.Rotate(0.0f, 10.0f); // Try to rotate elevation way past pi/2
    glm::vec3 clampedPos = rotCam.GetPosition();
    assert(clampedPos.y < 5.0f); // Y cannot equal or exceed distance because of kElevationEpsilon clamp

    // Matrices are valid and non-zero
    const glm::mat4& viewMat = rotCam.GetViewMatrix();
    assert(viewMat[3][3] == 1.0f);
    const glm::mat4& projMat = rotCam.GetProjectionMatrix();
    assert(FloatEqual(projMat[2][3], -1.0f)); // Standard perspective projection (row 3, col 2 in column-major)

    std::cout << "  -> OrbitCamera PASS!\n";
}

void TestOrbitCameraController() {
    std::cout << "[RUN] Testing OrbitCameraController...\n";

    OrbitCamera camera(glm::vec3(0.0f), 5.0f);

    WxMouseInput mouse;
    WxKeyboardInput keyboard;
    InputState state{ &keyboard, &mouse };
    OrbitCameraController controller(camera, state);

    // Case 1: Mouse moves with NO button pressed -> camera must NOT rotate
    mouse.SetDelta(50.0f, 20.0f);
    controller.Update(0.016f);
    glm::vec3 posUnpressed = camera.GetPosition();
    assert(Vec3Equal(posUnpressed, glm::vec3(0.0f, 0.0f, 5.0f)));

    // Case 2: Mouse Left button pressed + mouse delta -> camera MUST rotate
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    mouse.SetDelta(10.0f, 0.0f); // Drag horizontally
    controller.Update(0.016f);
    controller.Update(0.016f); // The team controller enters the gesture at the end of Update.
    glm::vec3 posRotated = camera.GetPosition();
    assert(!Vec3Equal(posRotated, posUnpressed));

    // Case 3: Continuous dragging across frames (Held state test)
    mouse.Update(); // End of Frame 1
    // In Frame 2, button is still held, mouse moves further
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == true);
    mouse.SetDelta(10.0f, 0.0f);
    controller.Update(0.016f);
    glm::vec3 posRotated2 = camera.GetPosition();
    assert(!Vec3Equal(posRotated2, posRotated)); // Rotated even further!

    // Case 4: Zoom via mouse scroll
    mouse.SetScroll(0.0f, 2.0f); // Scroll up
    controller.Update(0.016f);
    // Camera zoomed in -> distance reduced
    assert(glm::length(camera.GetPosition()) < glm::length(posRotated2));

    // Case 5: Null mouse safety
    InputState nullState{ nullptr, nullptr };
    OrbitCameraController nullController(camera, nullState);
    nullController.Update(0.016f); // Must not crash!

    std::cout << "  -> OrbitCameraController PASS!\n";
}

void TestWxInputStateMachine() {
    std::cout << "[RUN] Testing WxInput State Machine...\n";

    // --- Mouse Tests ---
    WxMouseInput mouse;

    // Initially idle
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == false);
    assert(mouse.CheckIsSinglePressed(MouseButton::ButtonLeft) == false);
    assert(mouse.CheckIsReleased(MouseButton::ButtonLeft) == true);

    // Frame 1: Button Pressed down
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == true);
    assert(mouse.CheckIsSinglePressed(MouseButton::ButtonLeft) == true);
    assert(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::Pressed);

    // Frame 1 ends: Update() called
    mouse.SetDelta(12.0f, -8.0f);
    mouse.SetScroll(0.0f, 1.0f);
    mouse.Update();

    // Frame 2: Still held!
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == true);      // Must STILL be true!
    assert(mouse.CheckIsSinglePressed(MouseButton::ButtonLeft) == false); // Not "just pressed" anymore!
    assert(mouse.GetDeltaX() == 0.0f); // Delta reset
    assert(mouse.GetScrollY() == 0.0f); // Scroll reset

    // Frame 2: Button Released
    mouse.NotifyButtonUp(MouseButton::ButtonLeft);
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == false);
    assert(mouse.CheckIsReleased(MouseButton::ButtonLeft) == true);
    assert(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::Released);

    // Frame 2 ends: Update() called
    mouse.Update();
    assert(mouse.CheckIsHeld(MouseButton::ButtonLeft) == false);
    assert(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::None);

    // --- Keyboard Tests ---
    WxKeyboardInput keyboard;
    assert(keyboard.CheckIsHeld(KeyboardKey::Space) == false);

    // Key Down
    keyboard.NotifyKeyDown(32); // ' ' ASCII = Space
    assert(keyboard.CheckIsHeld(KeyboardKey::Space) == true);
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Space) == true);

    keyboard.Update();
    // Still held next frame
    assert(keyboard.CheckIsHeld(KeyboardKey::Space) == true);
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Space) == false);

    // Key Up
    keyboard.NotifyKeyUp(32);
    assert(keyboard.CheckIsHeld(KeyboardKey::Space) == false);
    assert(keyboard.CheckIsReleased(KeyboardKey::Space) == true);

    keyboard.Update();
    assert(keyboard.GetKeyState(KeyboardKey::Space) == KeyState::None);

    std::cout << "  -> WxInput State Machine PASS!\n";
}

// Mock handler removed (chain-of-responsibility folder was deleted).
// TestRealGltfImports below now exercises AssimpModelImporter directly.

// Nhấn + nhả trong cùng một frame (bấm rất nhanh hoặc FPS thấp) vẫn phải được tính là "vừa nhấn".
void TestWxInputTapWithinOneFrame() {
    std::cout << "[RUN] Testing taps/clicks that start and end within one frame...\n";

    WxKeyboardInput keyboard;
    keyboard.NotifyKeyDown('2');
    keyboard.NotifyKeyUp('2');
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    assert(!keyboard.CheckIsHeld(KeyboardKey::Two));
    assert(keyboard.GetKeyState(KeyboardKey::Two) == KeyState::Released);
    keyboard.Update();
    assert(!keyboard.CheckIsSinglePressed(KeyboardKey::Two)); // chỉ một frame
    assert(keyboard.GetKeyState(KeyboardKey::Two) == KeyState::None);

    // Giữ phím: auto-repeat của hệ điều hành gửi thêm key-down nhưng không phải lần nhấn mới.
    keyboard.NotifyKeyDown('2');
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    keyboard.Update();
    keyboard.NotifyKeyDown('2');
    assert(!keyboard.CheckIsSinglePressed(KeyboardKey::Two) && keyboard.CheckIsHeld(KeyboardKey::Two));
    // Nhả rồi nhấn lại trong cùng một frame: là lần nhấn mới.
    keyboard.NotifyKeyUp('2');
    keyboard.NotifyKeyDown('2');
    assert(keyboard.CheckIsSinglePressed(KeyboardKey::Two) && keyboard.CheckIsHeld(KeyboardKey::Two));
    keyboard.Update();
    assert(!keyboard.CheckIsSinglePressed(KeyboardKey::Two));
    // Phím khác không bị ảnh hưởng.
    assert(!keyboard.CheckIsSinglePressed(KeyboardKey::Three));

    WxMouseInput mouse;
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    mouse.NotifyButtonUp(MouseButton::ButtonLeft);
    assert(mouse.CheckIsSinglePressed(MouseButton::ButtonLeft));
    assert(!mouse.CheckIsHeld(MouseButton::ButtonLeft));
    assert(mouse.GetMouseButtonState(MouseButton::ButtonLeft) == MouseButtonState::Released);
    mouse.Update();
    assert(!mouse.CheckIsSinglePressed(MouseButton::ButtonLeft));
    mouse.NotifyButtonDown(MouseButton::ButtonLeft);
    mouse.Update();
    mouse.NotifyButtonDown(MouseButton::ButtonLeft); // sự kiện lặp khi đang giữ
    assert(!mouse.CheckIsSinglePressed(MouseButton::ButtonLeft));
    assert(!mouse.CheckIsSinglePressed(MouseButton::ButtonRight));

    // Ở mức controller camera:
    OrbitCamera camera(glm::vec3(0.0f), 5.0f);
    WxKeyboardInput keys;
    WxMouseInput buttons;
    InputState state{ &keys, &buttons };
    OrbitCameraController controller(camera, state);

    // Bấm nhanh R (nhấn + nhả cùng frame) vẫn reset camera — trước đây bị mất.
    camera.Rotate(0.5f, 0.2f);
    keys.NotifyKeyDown('R');
    keys.NotifyKeyUp('R');
    controller.Update(0.016f);
    assert(FloatEqual(camera.GetAzimuth(), 0.0f) && FloatEqual(camera.GetElevation(), 0.0f));
    keys.Update();
    buttons.Update();

    // Đang kéo chuột trái (orbit) mà click nhanh chuột phải: cú click đã nhả không được
    // giành quyền gesture đang giữ, orbit vẫn tiếp tục và không pan.
    buttons.NotifyButtonDown(MouseButton::ButtonLeft);
    buttons.SetDelta(10.0f, 0.0f);
    controller.Update(0.016f);
    controller.Update(0.016f);
    keys.Update();
    buttons.Update();
    const float azimuth = camera.GetAzimuth();
    const glm::vec3 target = camera.GetTarget();
    buttons.NotifyButtonDown(MouseButton::ButtonRight);
    buttons.NotifyButtonUp(MouseButton::ButtonRight);
    buttons.SetDelta(10.0f, 0.0f);
    controller.Update(0.016f);
    controller.Update(0.016f);
    assert(!FloatEqual(camera.GetAzimuth(), azimuth));
    assert(Vec3Equal(camera.GetTarget(), target));

    std::cout << "  -> Tap within one frame PASS!\n";
}

#ifndef TEST_ASSET_DIR
#define TEST_ASSET_DIR "tests/assets"
#endif

class TestTexture : public CoreEngine::ITexture {
public:
    void Config(const CoreEngine::TextureConfiguration&) override {}
    CoreEngine::TextureID GetTextureId() const override { return 1; }
};

class TestResources : public CoreEngine::BaseResourceManager {
public:
    int externalCount = 0, embeddedCount = 0;
    TestTexture texture;
    CoreEngine::IVertexBuffer* GetVertexBuffer(unsigned int) override { return nullptr; }
    CoreEngine::IIndexBuffer* GetIndexBuffer(unsigned int) override { return nullptr; }
    CoreEngine::IShader* GetShader(unsigned int) override { return nullptr; }
    CoreEngine::ITexture* GetTexture(unsigned int) override { return nullptr; }
    CoreEngine::ICubeMap* GetCubeMap(unsigned int) override { return nullptr; }
    CoreEngine::IUniformBuffer* GetUniformBuffer(unsigned int) override { return nullptr; }
    CoreEngine::IVertexBuffer* CreateVertexBuffer() override { return nullptr; }
    CoreEngine::IIndexBuffer* CreateIndexBuffer() override { return nullptr; }
    CoreEngine::IShader* CreateShaderFromSources(const std::string&, const std::string&) override { return nullptr; }
    CoreEngine::IShader* CreateShaderFromFiles(const std::string&, const std::string&) override { return nullptr; }
    CoreEngine::ICubeMap* CreateCubeMap(const CoreEngine::CubemapTextureFiles&) override { return nullptr; }
    CoreEngine::ICubeMap* CreateCubeMapFromFile(const std::string&) override { return nullptr; }
    CoreEngine::ICubeMap* CreateCubeMapFromFaces(const CoreEngine::CubeMapFaceImages&) override { return nullptr; }
    CoreEngine::IUniformBuffer* CreateUniformBuffer() override { return nullptr; }
    CoreEngine::ITexture* CreateTexture(
        const std::string& path,
        CoreEngine::TextureColorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& = {}
    ) override
    {
        assert(std::filesystem::exists(path));
        assert(std::filesystem::path(path).filename() == "texture.png");
        ++externalCount;
        return &texture;
    }
    CoreEngine::ITexture* CreateTextureFromMemory(
        const unsigned char* data,
        unsigned int size,
        CoreEngine::TextureColorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& = {}
    ) override
    {
        assert(size > 8 && data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G');
        ++embeddedCount;
        return &texture;
    }
};

// Nguồn của texture mà vật liệu đang dùng, rỗng khi không có texture.
std::string SourceOf(const Model::ImportedScene& scene, const CoreEngine::ITexture* texture)
{
    const auto found = std::ranges::find(scene.Textures, texture, &Model::ImportedTexture::Texture);
    return found != scene.Textures.end() ? found->Source : std::string();
}

// Shader ghi lại uniform nó nhận, để kiểm vật liệu mà không cần GL.
class RecordingShader : public CoreEngine::IShader
{
public:
    std::map<std::string, std::vector<float>> Values;
    std::map<std::string, CoreEngine::ITexture*> Textures;

    void SetUniformMatrix4fv(const std::string&, const float*) override { }
    void SetUniformMatrix3fv(const std::string&, const float*) override { }
    void SetUniform1i(const std::string& name, int value) override { Values[name] = {static_cast<float>(value)}; }
    void SetUniform1f(const std::string& name, float value) override { Values[name] = {value}; }
    void SetUniform2f(const std::string& name, float v0, float v1) override { Values[name] = {v0, v1}; }
    void SetUniform3f(const std::string& name, float v0, float v1, float v2) override { Values[name] = {v0, v1, v2}; }
    void SetUniform4f(const std::string& name, float v0, float v1, float v2, float v3) override
    {
        Values[name] = {v0, v1, v2, v3};
    }
    void SetUniformBuffer(const std::string&, unsigned int) override { }
    void SetUniformTexture(const std::string& name, CoreEngine::ITexture* texture) override
    {
        Textures[name] = texture;
    }
    bool HasUniform(const std::string&) const override { return true; }
    bool HasUniformBlock(const std::string&) const override { return true; }
    void Use() override { }
    void Unuse() override { }
    CoreEngine::ShaderID GetShaderId() const override { return 1; }
};

// Hai loại vật liệu gửi các trường chung (alpha cutoff, hai mặt, màu đỉnh, normal map) bằng cùng uniform, và bóng của cả
// hai bị khoét theo alpha của màu nền.
template <typename TMaterialData>
void CheckMaterialUniforms(
    CoreEngine::ColorRGBA TMaterialData::* baseColor,
    CoreEngine::ITexture* TMaterialData::* baseTexture,
    const std::string& baseName
)
{
    using Values = std::vector<float>;
    TestTexture base, normal;
    TMaterialData material;
    {
        RecordingShader shader;
        material.ApplyMaterial(&shader);
        assert(shader.Values.at("uMaterial.AlphaCutoff") == Values{0.0f});
        assert(shader.Values.at("uMaterial.DoubleSided") == Values{0.0f});
        assert(shader.Values.at("uMaterial.UseVertexColor") == Values{0.0f});
        assert(shader.Values.at("uMaterial.HasNormalTexture") == Values{0.0f});
        assert(shader.Values.at("uMaterial.Has" + baseName + "Texture") == Values{0.0f});
        assert(shader.Textures.empty());

        RecordingShader shadow;
        material.ApplyShadowMaterial(&shadow); // không có alpha cutoff: bóng đặc, không gán gì
        assert(shadow.Values.empty() && shadow.Textures.empty());
    }

    material.AlphaCutoff = 0.25f;
    material.DoubleSided = true;
    material.UseVertexColor = true;
    material.NormalTexture = &normal;
    material.NormalScale = 0.5f;
    material.*baseColor = CoreEngine::ColorRGBA(0.1f, 0.2f, 0.3f, 0.75f);
    material.*baseTexture = &base;
    RecordingShader shader;
    material.ApplyMaterial(&shader);
    assert(shader.Values.at("uMaterial.AlphaCutoff") == Values{0.25f});
    assert(shader.Values.at("uMaterial.DoubleSided") == Values{1.0f});
    assert(shader.Values.at("uMaterial.UseVertexColor") == Values{1.0f});
    assert(shader.Values.at("uMaterial.HasNormalTexture") == Values{1.0f});
    assert(shader.Values.at("uMaterial.NormalScale") == Values{0.5f});
    assert((shader.Values.at("uMaterial." + baseName) == Values{0.1f, 0.2f, 0.3f, 0.75f}));
    assert(shader.Values.at("uMaterial.Has" + baseName + "Texture") == Values{1.0f});
    assert(shader.Textures.size() == 2);
    assert(shader.Textures.at("uMaterial.NormalTexture") == &normal);
    assert(shader.Textures.at("uMaterial." + baseName + "Texture") == &base);

    RecordingShader shadow;
    material.ApplyShadowMaterial(&shadow);
    assert(shadow.Values.at(CoreEngine::SHADER_UNIFORM_SHADOW_ALPHA_CUTOFF) == Values{0.25f});
    assert(shadow.Values.at(CoreEngine::SHADER_UNIFORM_SHADOW_BASE_ALPHA) == Values{0.75f});
    assert(shadow.Values.at(CoreEngine::SHADER_UNIFORM_SHADOW_ALPHA_USE_VERTEX_COLOR) == Values{1.0f});
    assert(shadow.Values.at(CoreEngine::SHADER_UNIFORM_SHADOW_ALPHA_HAS_TEXTURE) == Values{1.0f});
    assert(shadow.Textures.size() == 1 && shadow.Textures.at(CoreEngine::SHADER_UNIFORM_SHADOW_ALPHA_TEXTURE) == &base);

    material.ApplyMaterial(nullptr);
    material.ApplyShadowMaterial(nullptr);
}

void TestMaterialUniforms()
{
    std::cout << "[RUN] Uniforms of the Phong and PBR materials...\n";
    using CoreEngine::PbrMaterialData, CoreEngine::PhongMaterialData;
    CheckMaterialUniforms(&PhongMaterialData::Diffuse, &PhongMaterialData::DiffuseTexture, "Diffuse");
    CheckMaterialUniforms(&PbrMaterialData::BaseColor, &PbrMaterialData::BaseColorTexture, "BaseColor");
    std::cout << "  -> Material uniforms PASS!\n";
}

void TestRealGltfImports() {
    std::cout << "[RUN] Reading real GLTF and GLB assets...\n";
    TestResources resources;
    AssimpModelImporter importer(&resources);
    auto load = [&](const char* name) {
        return importer.Import((std::filesystem::path(TEST_ASSET_DIR) / name).string().c_str());
    };
    for (const char* name : {"features/gltf/triangle.gltf", "features/gltf/textured.gltf", "features/glb/embedded.glb"}) {
        auto model = load(name);
        assert(model && model->GetMeshes().size() == 1);
        const auto& mesh = model->GetMeshes().front();
        assert(mesh.Vertices.size() == 3 && mesh.Indices.size() == 3);
        Model::AssimpBoundingBox bounds;
        for (const auto& v : mesh.Vertices) {
            bounds.expand(v.Position);
            assert(std::isfinite(v.Normal.x) && FloatEqual(glm::length(v.Normal), 1.0f));
        }
        assert(Vec3Equal(bounds.getMin(), {2, 3, 4}));
        assert(Vec3Equal(bounds.getMax(), {4, 5, 4}));
        // Every corner must fit inside the projected viewport, including a tall viewport.
        auto fit = Model::FitCameraToBox(bounds, 45, 0.4f);
        for (const auto& v : mesh.Vertices) {
            glm::vec4 clip = fit.ViewProjection() * glm::vec4(v.Position, 1);
            glm::vec3 ndc = glm::vec3(clip) / clip.w;
            assert(std::abs(ndc.x) < 1 && std::abs(ndc.y) < 1 && std::abs(ndc.z) < 1);
        }
    }
    assert(resources.externalCount == 1 && resources.embeddedCount == 1);
    resources.embeddedCount = 0;
    auto shared = load("features/glb/shared-image.glb");
    assert(shared && shared->GetMeshes().size() == 2);
    assert(resources.embeddedCount == 1); // Shared images must be uploaded once per import.
    shared = load("features/glb/shared-image.glb");
    assert(shared && resources.embeddedCount == 2); // Cache keys must not outlive an Assimp scene.
    assert(!load("features/gltf/invalid.gltf"));
    assert(!load("features/glb/missing.glb"));
    // .obj fallback is now handled by Assimp directly (no chain); an unknown
    // .obj file is reported as a load failure rather than forwarded to a
    // chain-of-responsibility next handler.
    assert(!load("unknown.obj"));
    assert(!importer.Import(nullptr));
    assert(!importer.Import(""));
    std::cout << "  -> Real GLTF/GLB imports PASS!\n";
}

// KHR_lights_punctual: the light reaches no farther than its range; without one it is infinite, so its light must not
// be cut near the scene (100 m away the falloff window still lets 99.9 % through).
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

void TestSceneImportLightRange() {
    std::cout << "[RUN] Range of the imported lights...\n";
    TestResources resources;
    FileSceneImporter importer(&resources);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/lights.gltf").string();
    // As a tree, then flattened into one node (at most 2 entities)
    for (size_t maxEntities : { size_t(1000), size_t(2) }) {
        auto scene = importer.ImportScene(file.c_str(), maxEntities);
        assert(scene);
        Unique<Node> root = Node::Create("Scene");
        assert(Model::ModelNodeBuilder::Build(*scene, *root, "lights"));

        // The point light has "range": 8; the spot light has none
        const auto points = LightManager::GetInstance().GetPointLights();
        int pointCount = 0;
        for (const PointLightComponent& light : points) {
            assert(FloatEqual(light.Range, 8.0f));
            ++pointCount;
        }
        assert(pointCount == 1);
        int spotCount = 0;
        for (const SpotLightComponent& light : LightManager::GetInstance().GetSpotLights()) {
            const float ratio = 100.0f / light.Range;
            const float window = 1.0f - ratio * ratio * ratio * ratio;
            assert(window * window > 0.999f);
            ++spotCount;
        }
        assert(spotCount == 1);
    }
    std::cout << "  -> Light range PASS!\n";
}

// FBX stores the full angle of a spot light's cones, the engine (as glTF) half of it: spot_light.fbx has 40 and 60 degrees.
void TestSceneImportFbxSpotCone() {
    std::cout << "[RUN] Cones of an FBX spot light...\n";
    TestResources resources;
    Model::AssimpSceneImporter importer(&resources);
    auto scene = importer.ImportScene((std::filesystem::path(TEST_ASSET_DIR) / "features/fbx/spot_light.fbx").string().c_str(), 1000);
    assert(scene);
    Unique<Node> root = Node::Create("Scene");
    assert(Model::ModelNodeBuilder::Build(*scene, *root, "spot"));

    int spotCount = 0;
    for (const SpotLightComponent& light : LightManager::GetInstance().GetSpotLights()) {
        std::cout << "  half-angles " << glm::degrees(light.InnerConeAngle) << " and " << glm::degrees(light.OuterConeAngle) << " degrees, expected 20 and 30\n";
        assert(FloatEqual(light.InnerConeAngle, glm::radians(20.0f)) && FloatEqual(light.OuterConeAngle, glm::radians(30.0f)));
        const TransformComponent* transform = ECS::ComponentManager::GetInstance().GetComponentByEntityID<TransformComponent>(light.GetOwner());
        assert(transform && Vec3Equal(transform->GetWorldPosition(), { 0, 0.03f, 0 }) && Vec3Equal(transform->GetForward(), { 0, -1, 0 }));
        ++spotCount;
    }
    assert(spotCount == 1);
    std::cout << "  -> FBX spot cone PASS!\n";
}

void TestSceneImportBuildsNodeTree() {
    std::cout << "[RUN] Importing a model into a Node tree...\n";
    TestResources resources;
    FileSceneImporter importer(&resources);
    auto path = [](const char* name) { return (std::filesystem::path(TEST_ASSET_DIR) / name).string(); };
    ECS::EntityManager& entities = ECS::EntityManager::GetInstance();

    // lights.gltf: gốc + Triangle, Sun, Bulb, Rig, Spot; đèn nằm ngay trên node của nó.
    {
        auto scene = importer.ImportScene(path("features/gltf/lights.gltf").c_str(), 1000);
        assert(scene && !scene->Flattened && scene->Nodes.size() == 6 && scene->CountMeshes() == 1);
        assert(scene->Nodes[0].Parent == -1 && scene->Nodes[1].Parent == 0);

        const size_t before = entities.GetAliveCount();
        {
            Unique<Node> root = Node::Create("Scene");
            Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "lights");
            assert(model && model->GetName() == "lights" && model->GetParent() == root.get());
            assert(entities.GetAliveCount() == before + 7); // "Scene" + 6 node, không có node con phụ

            Node* triangle = root->FindChild("Triangle", true);
            assert(triangle && triangle->HasComponent<MeshComponent>() && triangle->HasComponent<MeshMaterialComponent>());
            assert(triangle->GetComponent<MeshComponent>()->GetVertexCount() == 3);

            // Sun: node xoay -90° quanh X, ánh sáng chiếu thẳng xuống; màu = color * intensity.
            Node* sun = root->FindChild("Sun", true);
            assert(sun && sun->HasComponent<DirectionalLightComponent>());
            assert(Vec3Equal(sun->GetComponent<DirectionalLightComponent>()->GetRadiance(), { 3, 3, 2.7f }));
            assert(Vec3Equal(sun->GetComponent<TransformComponent>()->GetForward(), { 0, -1, 0 }));

            Node* bulb = root->FindChild("Bulb", true);
            assert(bulb && bulb->HasComponent<PointLightComponent>());
            assert(Vec3Equal(bulb->GetComponent<TransformComponent>()->GetWorldPosition(), { 1, 2, 3 }));
            assert(Vec3Equal(bulb->GetComponent<PointLightComponent>()->GetRadiance(), { 2, 1, 0.5f }));

            // Spot: node con (0,0,5) của Rig (0,10,0) -> thế giới (0,10,5), chiếu theo -Z.
            Node* spot = root->FindChild("Spot", true);
            assert(spot && spot->GetParent() == root->FindChild("Rig", true) && spot->HasComponent<SpotLightComponent>());
            assert(Vec3Equal(spot->GetComponent<TransformComponent>()->GetWorldPosition(), { 0, 10, 5 }));
            assert(Vec3Equal(spot->GetComponent<TransformComponent>()->GetForward(), { 0, 0, -1 }));
            const SpotLightComponent* spotLight = spot->GetComponent<SpotLightComponent>();
            assert(FloatEqual(spotLight->InnerConeAngle, 0.2f) && FloatEqual(spotLight->OuterConeAngle, 0.5f));
        }
        assert(entities.GetAliveCount() == before); // Node huỷ cả cây
    }

    // Quá giới hạn entity: gộp thành 1 node, đỉnh và đèn theo toạ độ thế giới.
    {
        auto scene = importer.ImportScene(path("features/gltf/lights.gltf").c_str(), 2);
        assert(scene && scene->Flattened && scene->Nodes.size() == 1 && scene->CountMeshes() == 1);
        assert(scene->Nodes[0].Lights.size() == 3);

        Unique<Node> root = Node::Create("Scene");
        Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "flat");
        assert(model && model->GetChildCount() == 3); // 3 đèn -> 3 node con
        Node* spot = model->FindChild("Spot");
        assert(spot && spot->HasComponent<SpotLightComponent>());
        assert(Vec3Equal(spot->GetComponent<TransformComponent>()->GetWorldPosition(), { 0, 10, 5 }));
        assert(Vec3Equal(spot->GetComponent<TransformComponent>()->GetForward(), { 0, 0, -1 }));
        Node* sun = model->FindChild("Sun");
        assert(sun && Vec3Equal(sun->GetComponent<TransformComponent>()->GetForward(), { 0, -1, 0 }));
    }

    // shear.gltf: node gốc có shear (bị bỏ khi đổi sang TRS), node con thì không.
    {
        auto scene = importer.ImportScene(path("features/gltf/shear.gltf").c_str(), 1000);
        assert(scene && scene->Nodes.size() == 2);
        assert(scene->Nodes[0].HasShear && !scene->Nodes[1].HasShear);
    }

    // Texture của vật liệu đi qua resource manager.
    {
        resources.externalCount = 0;
        auto scene = importer.ImportScene(path("features/gltf/textured.gltf").c_str(), 1000);
        assert(scene && scene->CountMeshes() == 1 && resources.externalCount == 1);
        Unique<Node> root = Node::Create("Scene");
        assert(Model::ModelNodeBuilder::Build(*scene, *root));
        bool found = false;
        root->Traverse([&](Node& node) {
            if (!node.HasComponent<MeshMaterialComponent>()) return;
            const PbrMaterialData* material =
                node.GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PbrMaterialData>();
            assert(material && material->BaseColorTexture == &resources.texture);
            found = true;
        });
        assert(found);
    }

    // Không đọc được file, hoặc scene rỗng.
    assert(!importer.ImportScene(path("features/glb/missing.glb").c_str(), 1000));
    assert(!importer.ImportScene(path("features/gltf/invalid.gltf").c_str(), 1000));
    assert(!importer.ImportScene(nullptr, 1000));
    assert(!importer.ImportScene("", 1000));
    {
        Unique<Node> root = Node::Create("Scene");
        assert(!Model::ModelNodeBuilder::Build(Model::ImportedScene(), *root));
    }

    ECS::Shutdown();
    std::cout << "  -> Scene import to Node tree PASS!\n";
}

// Cây Node (và bản gộp khi quá giới hạn entity) phải giữ đúng hình học của bản import phẳng cũ:
// cùng số đỉnh và cùng hộp bao theo toạ độ thế giới, trên nhiều file (gồm model FBX thật).
void TestSceneImportKeepsGeometry() {
    std::cout << "[RUN] Node tree keeps the geometry of the flattened import...\n";
    TestResources resources;
    Model::AssimpModelImporter reference(&resources);
    FileSceneImporter importer(&resources);
    const std::filesystem::path assets(TEST_ASSET_DIR);
    const std::string cube = (assets / "../../assets/models/Cube/Cube.fbx").string();
    // shear.gltf không có mặt ở đây: TRS bỏ shear nên hình học khác bản phẳng (xem TestSceneImportBuildsNodeTree).
    const std::string files[] = { (assets / "features/gltf/textured.gltf").string(), (assets / "features/glb/embedded.glb").string(),
        (assets / "features/glb/shared-image.glb").string(), (assets / "features/gltf/lights.gltf").string(), cube };

    for (const std::string& file : files) {
        auto flat = reference.Import(file.c_str());
        assert(flat);
        Model::AssimpBoundingBox expected;
        size_t expectedVertices = 0;
        const float unit = file == cube ? 0.01f : 1.0f; // The old import keeps the file's centimeters
        for (const auto& mesh : flat->GetMeshes()) {
            expectedVertices += mesh.Vertices.size();
            for (const auto& vertex : mesh.Vertices) expected.expand(vertex.Position * unit);
        }
        assert(expectedVertices > 0);
        const float tolerance = 1e-3f * std::max(1.0f, glm::length(expected.getMax() - expected.getMin()));

        // 1000 entity: cây đầy đủ; 1: buộc gộp thành một node.
        for (size_t maxEntities : { size_t(1000), size_t(1) }) {
            auto scene = importer.ImportScene(file.c_str(), maxEntities);
            assert(scene);
            assert(scene->Flattened == (maxEntities == 1));

            Unique<Node> root = Node::Create("Scene");
            Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "model");
            assert(model);

            Model::AssimpBoundingBox actual;
            size_t vertices = 0;
            root->Traverse([&](Node& node) {
                const MeshComponent* mesh = node.GetComponent<MeshComponent>();
                if (!mesh) return;
                const glm::mat4 world = node.GetComponent<TransformComponent>()->GetModelMatrix();
                for (const glm::vec3& position : mesh->GetMeshData().Positions) {
                    ++vertices;
                    actual.expand(glm::vec3(world * glm::vec4(position, 1.0f)));
                }
            });
            assert(vertices == expectedVertices);
            assert(Vec3Equal(actual.getMin(), expected.getMin(), tolerance));
            assert(Vec3Equal(actual.getMax(), expected.getMax(), tolerance));
            if (maxEntities == 1) assert(scene->Flattened && scene->Nodes.size() == 1);
        }
    }
    ECS::Shutdown();
    std::cout << "  -> Node tree geometry PASS!\n";
}

// Every length is in meters (SI). An FBX file says how many centimeters its unit is (Cube.fbx is Blender's default cube, 2 m
// wide, stored as 200), a COLLADA file how many meters (cube_with_2UVs.DAE is 2 inches wide), glTF is always in meters.
// OBJ, STL, PLY and 3DS don't say: their unit counts as a meter.
void TestSceneImportLengthsInMeters() {
    std::cout << "[RUN] Imported lengths in meters...\n";
    FileSceneImporter importer(nullptr);
    struct Sample { const char* File; glm::vec3 Size; };
    const Sample samples[] = {
        { "../../assets/models/Cube/Cube.fbx", { 2, 2, 2 } },
        { "models/fbx/Wolf_One_fbx7.4_binary.fbx", { 0.225f, 0.5757f, 1.015f } },
        { "models/fbx/cubes_with_mirroring_and_pivot.fbx", { 0.2093f, 0.305f, 0.3277f } }, // Its unit is 100 cm
        { "models/dae/cube_with_2UVs.DAE", { 0.0508f, 0.0508f, 0.0508f } },
        { "models/glb/TestCharacter.glb", { 0.8838f, 1.965f, 0.315f } },
        { "models/ply/cube_uv.ply", { 2, 2, 2 } },
    };
    for (const Sample& sample : samples) {
        const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / sample.File).string();
        // As a tree, then flattened into one node
        for (size_t maxEntities : { size_t(1000), size_t(1) }) {
            auto scene = importer.ImportScene(file.c_str(), maxEntities);
            assert(scene);
            Unique<Node> root = Node::Create("Scene");
            assert(Model::ModelNodeBuilder::Build(*scene, *root, "model"));
            Model::AssimpBoundingBox box;
            root->Traverse([&box](Node& node) {
                const MeshComponent* mesh = node.GetComponent<MeshComponent>();
                if (!mesh) return;
                const glm::mat4 world = node.GetComponent<TransformComponent>()->GetModelMatrix();
                for (const glm::vec3& position : mesh->GetMeshData().Positions) box.expand(glm::vec3(world * glm::vec4(position, 1.0f)));
            });
            const glm::vec3 size = box.getMax() - box.getMin();
            std::cout << "  " << sample.File << (scene->Flattened ? " (flattened)" : "") << ": " << size.x << " x " << size.y << " x " << size.z << " m\n";
            assert(Vec3Equal(size, sample.Size, 1e-3f * glm::length(sample.Size)));
        }
    }
    ECS::Shutdown();
    std::cout << "  -> Lengths in meters PASS!\n";
}

// UV của mesh theo quy ước Assimp (gốc dưới-trái, V hướng lên), khớp OpenglTexture lật ảnh khi nạp: file glTF
// ghi V hướng xuống nên V trong MeshData phải là 1 - V của file. triangle.gltf có UV == (x, y) của đỉnh.
void TestSceneImportTextureCoordinates() {
    std::cout << "[RUN] Importing texture coordinates in the Assimp convention...\n";
    TestResources resources;
    FileSceneImporter importer(&resources);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/triangle.gltf").string();
    auto scene = importer.ImportScene(file.c_str(), 1000);
    assert(scene && scene->CountMeshes() == 1);

    size_t checked = 0;
    for (const auto& node : scene->Nodes) {
        for (const auto& mesh : node.Meshes) {
            const auto& data = mesh.Data;
            assert(data.TextureCoordinates.size() == data.Positions.size() && data.Positions.size() == 3);
            for (size_t i = 0; i < data.Positions.size(); ++i) {
                assert(FloatEqual(data.TextureCoordinates[i].x, data.Positions[i].x));
                assert(FloatEqual(data.TextureCoordinates[i].y, 1.0f - data.Positions[i].y));
                ++checked;
            }
        }
    }
    assert(checked == 3);
    std::cout << "  -> Texture coordinates PASS!\n";
}

// FBX hay ghi đường dẫn texture gãy (tuyệt đối trên máy tác giả): importer phải tìm lại theo tên file, cạnh model
// hoặc trong thư mục "textures". Dựng bản sao textured.gltf có uri trỏ vào thư mục không tồn tại.
void TestSceneImportTextureFallback() {
    std::cout << "[RUN] Importing a model whose texture path is broken...\n";
    namespace fs = std::filesystem;
    const fs::path assets = TEST_ASSET_DIR;
    const fs::path root = fs::temp_directory_path() / "ip_texture_fallback";
    // Lần 1 texture nằm cạnh model, lần 2 nằm trong thư mục "textures" cạnh model.
    for (const char* sub : { "", "textures" }) {
        fs::remove_all(root);
        fs::create_directories(root / sub);
        fs::copy_file(assets / "features/gltf/triangle.bin", root / "triangle.bin");
        fs::copy_file(assets / "features/textures/texture.png", root / sub / "texture.png");
        std::ifstream in(assets / "features/gltf/textured.gltf");
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const std::string original = "\"../textures/texture.png\"";
        const size_t at = text.find(original);
        assert(at != std::string::npos);
        text.replace(at, original.size(), "\"Nowhere/Deep/texture.png\"");
        std::ofstream(root / "broken.gltf") << text;
        TestResources resources;
        FileSceneImporter importer(&resources);
        const std::string file = (root / "broken.gltf").string();
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && resources.externalCount == 1);
    }
    fs::remove_all(root);
    std::cout << "  -> Texture fallback PASS!\n";
}

// alphaMode của glTF được đọc vào ImportedMaterial: alpha_modes.gltf có 2 quad OPAQUE (mặc định) và 1 quad BLEND;
// bản sao đổi BLEND thành MASK với alphaCutoff 0.3. Không cần texture nên importer chạy không có resource manager.
void TestSceneImportAlphaMode() {
    std::cout << "[RUN] Importing the glTF alphaMode of materials...\n";
    namespace fs = std::filesystem;
    const fs::path assets = TEST_ASSET_DIR;

    auto alphaOf = [](const Model::ImportedScene& scene, const std::string& meshName) {
        for (const auto& node : scene.Nodes)
        {
            for (const auto& mesh : node.Meshes)
            {
                if (mesh.Name == meshName) return mesh.Material;
            }
        }
        assert(false && "mesh not found");
        return Model::ImportedMaterial();
    };

    FileSceneImporter importer(nullptr);
    const std::string blendFile = (assets / "features/gltf/alpha_modes.gltf").string();
    auto blend = importer.ImportScene(blendFile.c_str(), 1000);
    assert(blend && blend->CountMeshes() == 3);
    assert(alphaOf(*blend, "orientation_quad").Alpha == Model::AlphaMode::Opaque);
    assert(alphaOf(*blend, "backdrop_quad").Alpha == Model::AlphaMode::Opaque);
    assert(alphaOf(*blend, "alpha_disc_quad").Alpha == Model::AlphaMode::Blend);

    const fs::path root = fs::temp_directory_path() / "ip_alpha_mask";
    fs::remove_all(root);
    fs::create_directories(root);
    fs::copy_file(assets / "features/gltf/alpha_modes.bin", root / "alpha_modes.bin");
    std::ifstream in(assets / "features/gltf/alpha_modes.gltf");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string blendMode = "\"alphaMode\": \"BLEND\"";
    const size_t at = text.find(blendMode);
    assert(at != std::string::npos);
    text.replace(at, blendMode.size(), "\"alphaMode\": \"MASK\", \"alphaCutoff\": 0.3");
    std::ofstream(root / "alpha_modes.gltf") << text;
    const std::string maskFile = (root / "alpha_modes.gltf").string();
    auto mask = importer.ImportScene(maskFile.c_str(), 1000);
    assert(mask && mask->CountMeshes() == 3);
    const Model::ImportedMaterial masked = alphaOf(*mask, "alpha_disc_quad");
    assert(masked.Alpha == Model::AlphaMode::Mask);
    assert(FloatEqual(masked.AlphaCutoff, 0.3f));
    fs::remove_all(root);
    std::cout << "  -> Alpha mode PASS!\n";
}

// ModelNodeBuilder chỉ bật blending cho material Blend: alpha_disc_quad (BLEND) có MeshConfigComponent blending bật,
// ghi depth tắt; hai quad Opaque không có; bản sao đổi sang MASK thì alpha_disc_quad cũng không blending.
void TestSceneImportAlphaBlending() {
    std::cout << "[RUN] Building Node tree with blending only for Blend materials...\n";
    namespace fs = std::filesystem;
    const fs::path assets = TEST_ASSET_DIR;
    FileSceneImporter importer(nullptr);

    auto blendingOf = [&](const std::string& file, const char* meshName) {
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 3);
        Unique<Node> root = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*scene, *root, "alpha");
        Node* node = root->FindChild(meshName, true);
        assert(node && node->HasComponent<MeshComponent>());
        if (!node->HasComponent<MeshConfigComponent>()) return std::pair<bool, bool>(false, false);
        const MeshConfigComponent* config = node->GetComponent<MeshConfigComponent>();
        return std::pair<bool, bool>(config->BlendOptions.Enabled, config->DepthOptions.Operation == CoreEngine::DepthOperation::ReadAndWrite);
    };

    auto cutoffOf = [&](const std::string& file, const char* meshName) {
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 3);
        Unique<Node> root = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*scene, *root, "alpha");
        Node* node = root->FindChild(meshName, true);
        assert(node && node->HasComponent<MeshMaterialComponent>());
        return node->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PbrMaterialData>()->AlphaCutoff;
    };

    const std::string blendFile = (assets / "features/gltf/alpha_modes.gltf").string();
    assert(cutoffOf(blendFile, "alpha_disc_quad") == 0.0f); // Blend không alpha test
    const auto disc = blendingOf(blendFile, "alpha_disc_quad");
    assert(disc.first && !disc.second); // blending bật, không ghi depth
    assert(!blendingOf(blendFile, "orientation_quad").first);
    assert(!blendingOf(blendFile, "backdrop_quad").first);

    const fs::path root = fs::temp_directory_path() / "ip_alpha_blending_mask";
    fs::remove_all(root);
    fs::create_directories(root);
    fs::copy_file(assets / "features/gltf/alpha_modes.bin", root / "alpha_modes.bin");
    std::ifstream in(assets / "features/gltf/alpha_modes.gltf");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string blendMode = "\"alphaMode\": \"BLEND\"";
    const size_t at = text.find(blendMode);
    assert(at != std::string::npos);
    text.replace(at, blendMode.size(), "\"alphaMode\": \"MASK\", \"alphaCutoff\": 0.3");
    std::ofstream(root / "alpha_modes.gltf") << text;
    const std::string maskFile = (root / "alpha_modes.gltf").string();
    assert(!blendingOf(maskFile, "alpha_disc_quad").first);
    assert(FloatEqual(cutoffOf(maskFile, "alpha_disc_quad"), 0.3f)); // Mask: alpha test theo alphaCutoff
    assert(cutoffOf(maskFile, "backdrop_quad") == 0.0f);
    fs::remove_all(root);
    std::cout << "  -> Alpha blending PASS!\n";
}

// Texture nhớ cách lấy mẫu của nó.
class ConfiguredTexture : public CoreEngine::ITexture {
public:
    CoreEngine::TextureConfiguration Applied;
    CoreEngine::TextureColorSpace ColorSpace = CoreEngine::TextureColorSpace::Linear;
    void Config(const CoreEngine::TextureConfiguration& config) override { Applied = config; }
    CoreEngine::TextureID GetTextureId() const override { return 1; }
};

// Mỗi texture nhớ cách lấy mẫu và không gian màu được yêu cầu, để biết importer xin gì cho ảnh nào. Như resource manager
// thật: một texture cho mỗi (file, không gian màu, cách lấy mẫu), và một texture mới cho mỗi lần tạo từ bộ nhớ.
class ConfiguredResources : public TestResources {
public:
    std::vector<std::unique_ptr<ConfiguredTexture>> Created;
    CoreEngine::ITexture* CreateTexture(
        const std::string& path,
        CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& sampler = {}
    ) override
    {
        TestResources::CreateTexture(path);
        return FromFile(path, colorSpace, sampler);
    }
    CoreEngine::ITexture* CreateTextureFromMemory(
        const unsigned char* data,
        unsigned int size,
        CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& sampler = {}
    ) override
    {
        TestResources::CreateTextureFromMemory(data, size);
        return Add(colorSpace, sampler);
    }

protected:
    CoreEngine::ITexture* FromFile(
        const std::string& path,
        CoreEngine::TextureColorSpace colorSpace,
        const CoreEngine::TextureConfiguration& sampler
    )
    {
        auto [entry, isNew] = mFiles.try_emplace({path, colorSpace, sampler}, nullptr);
        if (isNew) entry->second = Add(colorSpace, sampler);
        return entry->second;
    }
    CoreEngine::ITexture* Add(CoreEngine::TextureColorSpace colorSpace, const CoreEngine::TextureConfiguration& sampler)
    {
        ConfiguredTexture* texture = Created.emplace_back(std::make_unique<ConfiguredTexture>()).get();
        texture->ColorSpace = colorSpace;
        texture->Applied = sampler;
        return texture;
    }

private:
    std::map<
        std::tuple<std::string, CoreEngine::TextureColorSpace, CoreEngine::TextureConfiguration>,
        CoreEngine::ITexture*>
        mFiles;
};

// wrapS/wrapT của sampler glTF được đặt cho texture. Trong texture_wrap.gltf một ảnh dùng nhiều sampler: mỗi cách wrap
// là một texture riêng, cùng ảnh và cùng wrap thì dùng chung. Ảnh là file ngoài ("file_*") hoặc nhúng ("embedded_*").
void TestSceneImportTextureWrap() {
    std::cout << "[RUN] Importing the wrap modes of glTF samplers...\n";
    ConfiguredResources resources;
    FileSceneImporter importer(&resources);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/texture_wrap.gltf").string();
    auto scene = importer.ImportScene(file.c_str(), 1000);
    assert(scene && scene->CountMeshes() == 7);

    auto materialOf = [&](const std::string& nodeName) {
        for (const auto& node : scene->Nodes) {
            if (node.Name == nodeName) return node.Meshes.at(0).Material;
        }
        assert(false && "node not found");
        return Model::ImportedMaterial();
    };
    auto hasWrap = [&](const std::string& nodeName, WrapMethod wrapS, WrapMethod wrapT) {
        const auto* texture = static_cast<const ConfiguredTexture*>(materialOf(nodeName).BaseColorTexture);
        assert(texture);
        return texture->Applied.WrapSMethod == wrapS && texture->Applied.WrapTMethod == wrapT;
    };
    for (const std::string image : { "file", "embedded" }) {
        assert(hasWrap(image + "_repeat", WrapMethod::Repeat, WrapMethod::Repeat)); // không có sampler
        assert(hasWrap(image + "_clamp_s", WrapMethod::ClampToEdge, WrapMethod::Repeat));
        assert(hasWrap(image + "_mirror_t", WrapMethod::Repeat, WrapMethod::MirroedRepeat));
    }
    assert(materialOf("file_clamp_s").BaseColorTexture == materialOf("file_clamp_s_again").BaseColorTexture);
    assert(resources.Created.size() == 6);
    // Editor vẫn biết texture đến từ file nào, dù wrap khác nhau.
    assert(!SourceOf(*scene, materialOf("file_repeat").BaseColorTexture).empty());
    assert(
        SourceOf(*scene, materialOf("file_clamp_s").BaseColorTexture) ==
        SourceOf(*scene, materialOf("file_repeat").BaseColorTexture)
    );
    std::cout << "  -> Texture wrap PASS!\n";
}

// doubleSided của glTF: false (mặc định) thì bỏ mặt sau, vẫn đọc/ghi depth như mesh đặc; true thì vẽ cả hai mặt.
// Định dạng khác không nêu mặt nào được vẽ: giữ như cũ, vẽ cả hai mặt.
void TestSceneImportDoubleSided() {
    std::cout << "[RUN] Building Node tree with culling only for single-sided glTF materials...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    FileSceneImporter importer(nullptr);
    const std::string file = (assets / "features/gltf/double_sided.gltf").string();
    {
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 3);
        Unique<Node> root = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*scene, *root, "sides");
        for (const char* name : { "single_sided", "mirrored" }) {
            const MeshConfigComponent* config = root->FindChild(name, true)->GetComponent<MeshConfigComponent>();
            assert(config && config->CullFaceOptions.Enabled && config->CullFaceOptions.CullFaceMode == CullFaceMode::Back);
            assert(!config->BlendOptions.Enabled && config->DepthOptions.Enabled);
            assert(config->DepthOptions.Operation == DepthOperation::ReadAndWrite && config->DepthOptions.PassFunc == DepthPassFunc::Less);
        }
        const MeshConfigComponent* both = root->FindChild("double_sided", true)->GetComponent<MeshConfigComponent>();
        assert(!both || !both->CullFaceOptions.Enabled);

        auto obj = importer.ImportScene((assets / "models/obj/spider.obj").string().c_str(), 1000);
        assert(obj);
        Unique<Node> objRoot = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*obj, *objRoot, "spider");
        objRoot->Traverse([](Node& node) { assert(!node.HasComponent<MeshConfigComponent>()); });
    }
    ECS::Shutdown();
    std::cout << "  -> Double-sided materials PASS!\n";
}

// Gộp thành một node thì transform được áp vào đỉnh: node có scale âm phải đảo thứ tự đỉnh, nếu không mặt trước của
// tam giác quay ngược với normal và bị bỏ khi cull.
void TestSceneImportFlattenMirroredWinding() {
    std::cout << "[RUN] Flattening a mirrored node keeps its triangles facing their normals...\n";
    FileSceneImporter importer(nullptr);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/double_sided.gltf").string();
    auto scene = importer.ImportScene(file.c_str(), 1);
    assert(scene && scene->Flattened && scene->CountMeshes() == 3);
    for (const auto& mesh : scene->Nodes.at(0).Meshes) {
        const auto& data = mesh.Data;
        assert(data.Indices.size() == 3 && data.Normals.size() == 3);
        const glm::vec3 first = data.Positions[data.Indices[0]];
        const glm::vec3 facing = glm::cross(data.Positions[data.Indices[1]] - first, data.Positions[data.Indices[2]] - first);
        assert(glm::dot(facing, data.Normals[data.Indices[0]]) > 0.0f);
    }
    std::cout << "  -> Mirrored winding PASS!\n";
}

// Ghi các file { tên, nội dung } vào một thư mục tạm riêng rồi trả về thư mục đó.
std::filesystem::path WriteModelFiles(const std::string& folder, const std::vector<std::pair<std::string, std::string>>& files) {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / folder;
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    for (const auto& [name, text] : files) std::ofstream(root / name) << text;
    return root;
}

// Renderer chỉ vẽ tam giác: mesh lẫn đường/điểm chỉ giữ tam giác, và đỉnh riêng của đường/điểm (normal NaN, nằm xa
// tam giác) không được còn lại trong mesh. Đường đứng trước tam giác trong file nên chỉ số phải được đánh lại.
void TestSceneImportMixedPrimitives() {
    std::cout << "[RUN] Importing a mesh that mixes a triangle with a line and a point...\n";
    const auto root = WriteModelFiles("ip_mixed_primitives", { { "mixed.obj",
        "v 5 5 5\nv 9 9 9\nv 0 0 0\nv 1 0 0\nv 0 1 0\nv 7 7 7\n"
        "l 1 2\nf 3 4 5\np 6\n" } });
    Model::AssimpSceneImporter importer(nullptr);
    const std::string file = (root / "mixed.obj").string();
    for (const size_t maxEntities : { size_t(1000), size_t(1) }) { // cây node, rồi gộp thành một node
        auto scene = importer.ImportScene(file.c_str(), maxEntities);
        assert(scene && scene->Flattened == (maxEntities == 1) && scene->CountMeshes() == 1);
        for (const auto& node : scene->Nodes) {
            for (const auto& mesh : node.Meshes) {
                const auto& data = mesh.Data;
                assert(data.IsValid() && data.Indices.size() == 3 && data.Positions.size() == 3 && data.Normals.size() == 3);
                const glm::vec3 corners[3] = { glm::vec3(0, 0, 0), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0) };
                for (size_t i = 0; i < 3; i++) {
                    assert(glm::distance(data.Positions[data.Indices[i]], corners[i]) < 1e-5f);
                    assert(glm::distance(data.Normals[data.Indices[i]], glm::vec3(0, 0, 1)) < 1e-5f); // sai cả khi NaN
                }
            }
        }
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> Mixed primitives PASS!\n";
}

// File chỉ có đường, hoặc đám mây điểm (không có mặt nào), không được thành tam giác giả: đọc được nhưng không có mesh.
void TestSceneImportWithoutTriangles() {
    std::cout << "[RUN] Importing files with only lines or points gives no mesh...\n";
    const auto root = WriteModelFiles("ip_without_triangles", {
        { "lines.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\nl 1 2\nl 2 3\nl 3 4\n" },
        { "points.ply", "ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\nproperty float y\nproperty float z\nend_header\n"
                        "0 0 0\n1 0 0\n0 1 0\n0 0 1\n" } });
    Model::AssimpSceneImporter importer(nullptr);
    for (const char* name : { "lines.obj", "points.ply" }) {
        const std::string file = (root / name).string();
        for (const size_t maxEntities : { size_t(1000), size_t(1) }) {
            auto scene = importer.ImportScene(file.c_str(), maxEntities);
            assert(scene && !scene->Nodes.empty() && scene->CountMeshes() == 0);
        }
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> Files without triangles PASS!\n";
}

// COLLADA khai báo độ trong suốt bằng <transparent>/<transparency>, không bằng alpha của màu diffuse: file có diffuse
// alpha 0 mà không có <transparent> là vật liệu đục.
void TestSceneImportColladaDiffuseAlpha() {
    std::cout << "[RUN] Importing COLLADA materials takes the opacity from <transparent>, not the diffuse alpha...\n";
    const auto document = [](const std::string& transparency) {
        return R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><up_axis>Y_UP</up_axis></asset>
<library_effects><effect id="fx"><profile_COMMON><technique sid="common"><phong>
<diffuse><color>0.2 0.4 0.6 0</color></diffuse>)" + transparency + R"(
</phong></technique></profile_COMMON></effect></library_effects>
<library_materials><material id="mat"><instance_effect url="#fx"/></material></library_materials>
<library_geometries><geometry id="geo"><mesh>
<source id="pos"><float_array id="pos-array" count="9">0 0 0 1 0 0 0 1 0</float_array>
<technique_common><accessor source="#pos-array" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="vert"><input semantic="POSITION" source="#pos"/></vertices>
<triangles count="1" material="m"><input semantic="VERTEX" source="#vert" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="scene"><node id="node"><instance_geometry url="#geo"><bind_material><technique_common>
<instance_material symbol="m" target="#mat"/></technique_common></bind_material></instance_geometry></node></visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#scene"/></scene>
</COLLADA>
)";
    };
    const auto root = WriteModelFiles("ip_collada_alpha", {
        { "opaque.dae", document("") },
        { "blend.dae", document("<transparent><color>1 1 1 1</color></transparent><transparency><float>0.5</float></transparency>") } });

    Model::AssimpSceneImporter importer(nullptr);
    const auto materialOf = [&](const char* name) {
        const std::string file = (root / name).string();
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 1);
        for (const auto& node : scene->Nodes) {
            if (!node.Meshes.empty()) return node.Meshes[0].Material;
        }
        assert(false && "mesh not found");
        return Model::ImportedMaterial();
    };
    const Model::ImportedMaterial blend = materialOf("blend.dae");
    assert(blend.Alpha == Model::AlphaMode::Blend && FloatEqual(blend.BaseColor.a, 0.5f));
    const Model::ImportedMaterial opaque = materialOf("opaque.dae");
    assert(FloatEqual(opaque.BaseColor.r, 0.2f) && FloatEqual(opaque.BaseColor.g, 0.4f) && FloatEqual(opaque.BaseColor.b, 0.6f));
    assert(opaque.Alpha == Model::AlphaMode::Opaque && FloatEqual(opaque.BaseColor.a, 1.0f));
    std::filesystem::remove_all(root);
    std::cout << "  -> COLLADA diffuse alpha PASS!\n";
}

// Những gì file có mà AssimpSceneImporter bỏ qua phải nằm trong ImportedScene::Warnings, để Editor báo cho người dùng.
void TestSceneImportWarnings()
{
    std::cout << "[RUN] The parts of a file that Assimp reads and the importer skips are reported...\n";
    const std::string collada = R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><up_axis>Y_UP</up_axis></asset>
<library_cameras><camera id="cam" name="Shot"><optics><technique_common><perspective>
<yfov>45</yfov><aspect_ratio>1</aspect_ratio><znear>0.1</znear><zfar>10</zfar></perspective></technique_common></optics></camera></library_cameras>
<library_lights><light id="sky" name="Sky"><technique_common><ambient><color>1 1 1</color></ambient></technique_common></light></library_lights>
<library_geometries><geometry id="geo"><mesh>
<source id="pos"><float_array id="pos-array" count="9">0 0 0 1 0 0 0 1 0</float_array>
<technique_common><accessor source="#pos-array" count="3" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="vert"><input semantic="POSITION" source="#pos"/></vertices>
<triangles count="1"><input semantic="VERTEX" source="#vert" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_animations><animation id="move">
<source id="in"><float_array id="in-array" count="2">0 1</float_array>
<technique_common><accessor source="#in-array" count="2" stride="1"><param name="TIME" type="float"/></accessor></technique_common></source>
<source id="out"><float_array id="out-array" count="6">0 0 0 1 0 0</float_array>
<technique_common><accessor source="#out-array" count="2" stride="3"><param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/></accessor></technique_common></source>
<source id="curve"><Name_array id="curve-array" count="2">LINEAR LINEAR</Name_array>
<technique_common><accessor source="#curve-array" count="2" stride="1"><param name="INTERPOLATION" type="name"/></accessor></technique_common></source>
<sampler id="sampler"><input semantic="INPUT" source="#in"/><input semantic="OUTPUT" source="#out"/><input semantic="INTERPOLATION" source="#curve"/></sampler>
<channel source="#sampler" target="node/translate"/></animation></library_animations>
<library_visual_scenes><visual_scene id="scene">
<node id="node"><translate sid="translate">0 0 0</translate><instance_geometry url="#geo"/></node>
<node id="eye"><instance_camera url="#cam"/></node><node id="air"><instance_light url="#sky"/></node>
</visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#scene"/></scene>
</COLLADA>
)";
    const auto root = WriteModelFiles(
        "ip_import_warnings",
        {{"skipped.dae", collada},
         {"clean.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"},
         {"line.obj", "o part\nv 0 0 0\nv 1 0 0\nv 0 1 0\nl 1 2\nf 1 2 3\n"},
         {"missing.obj", "mtllib missing.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nusemtl paint\nf 1/1 2/1 3/1\n"},
         {"missing.mtl", "newmtl paint\nmap_Kd nowhere.png\n"}}
    );
    // Như resource manager thật: ảnh không có thì trả về nullptr.
    class NoImages : public TestResources
    {
    public:
        CoreEngine::ITexture* CreateTexture(
            const std::string&, CoreEngine::TextureColorSpace, const CoreEngine::TextureConfiguration&
        ) override
        {
            return nullptr;
        }
    };
    NoImages resources;
    Model::AssimpSceneImporter importer(&resources);
    // Các cảnh báo của file, mỗi cảnh báo phải chứa đúng một trong các đoạn chữ mong đợi.
    const auto check =
        [&](const std::filesystem::path& file, size_t maxEntities, const std::vector<std::string>& parts) {
            const auto scene = importer.ImportScene(file.string().c_str(), maxEntities);
            assert(scene && scene->Warnings.size() == parts.size());
            for (const std::string& part : parts)
            {
                const auto matches = std::ranges::count_if(scene->Warnings, [&](const std::string& warning) {
                    return warning.find(part) != std::string::npos;
                });
                assert(matches == 1);
            }
        };
    check(root / "skipped.dae", 1000, {"1 animation(s)", "1 camera(s)", "light 'air'"});
    check(root / "skipped.dae", 1, {"1 animation(s)", "1 camera(s)", "light 'air'", "merged into one node"});
    check(root / "clean.obj", 1000, {});
    check(root / "line.obj", 1000, {"points or lines"});
    check(root / "missing.obj", 1000, {"nowhere.png"});
    std::filesystem::remove_all(root);

    const std::filesystem::path models = std::filesystem::path(TEST_ASSET_DIR) / "models";
    Model::AssimpSceneImporter withoutTextures(nullptr);
    const auto fox = withoutTextures.ImportScene((models / "gltf/Fox.gltf").string().c_str(), 1000);
    assert(fox && fox->Warnings.size() == 2); // 3 animation và skin của mesh
    std::cout << "  -> Import warnings PASS!\n";
}

// Quad 2x2 trên mặt XY, normal +Z, UV của đỉnh (x, y) cho bởi textureCoordinate.
template <typename TTextureCoordinate>
MeshData MakeQuad(TTextureCoordinate&& textureCoordinate) {
    MeshData quad;
    for (const glm::vec2 corner : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
        quad.Positions.emplace_back(corner, 0.0f);
        quad.Normals.emplace_back(0.0f, 0.0f, 1.0f);
        quad.TextureCoordinates.push_back(textureCoordinate(corner.x, corner.y));
    }
    quad.Indices = { 0, 1, 2, 0, 2, 3 };
    return quad;
}

// Số góc tam giác có tangent sai: không vuông góc với normal, không dài 1, hoặc tangent/bitangent quay ngược với hướng
// U/V tăng, tính thẳng từ toạ độ và UV của tam giác. Tam giác có UV suy biến không có hướng đúng: bỏ qua.
int CountWrongTangents(const MeshData& data) {
    assert(!data.Tangents.empty() && data.Tangents.size() == data.Positions.size() && data.Indices.size() % 3 == 0);
    int wrong = 0;
    for (size_t i = 0; i < data.Indices.size(); i += 3) {
        const unsigned int corners[3] = { data.Indices[i], data.Indices[i + 1], data.Indices[i + 2] };
        const glm::vec3 edge1 = data.Positions[corners[1]] - data.Positions[corners[0]];
        const glm::vec3 edge2 = data.Positions[corners[2]] - data.Positions[corners[0]];
        const glm::vec2 uv1 = data.TextureCoordinates[corners[1]] - data.TextureCoordinates[corners[0]];
        const glm::vec2 uv2 = data.TextureCoordinates[corners[2]] - data.TextureCoordinates[corners[0]];
        const float area = uv1.x * uv2.y - uv2.x * uv1.y;
        if (std::fabs(area) < 1e-10f) continue;
        const glm::vec3 alongU = (edge1 * uv2.y - edge2 * uv1.y) / area;
        const glm::vec3 alongV = (edge2 * uv1.x - edge1 * uv2.x) / area;
        for (const unsigned int corner : corners) {
            const glm::vec3 normal = data.Normals[corner], tangent = glm::vec3(data.Tangents[corner]);
            const glm::vec3 bitangent = glm::cross(normal, tangent) * data.Tangents[corner].w;
            const bool unit = FloatEqual(glm::length(tangent), 1.0f, 1e-3f) && FloatEqual(glm::dot(tangent, normal), 0.0f, 1e-3f);
            if (!unit || glm::dot(tangent, alongU) <= 0.0f || glm::dot(bitangent, alongV) <= 0.0f) ++wrong;
        }
    }
    return wrong;
}

void TestMeshTangentsFollowTextureCoordinates() {
    std::cout << "[RUN] Generating tangents along the texture coordinates...\n";
    auto hasTangents = [](MeshData quad, const glm::vec4& expected) {
        assert(MeshTangentGenerator::Generate(quad));
        assert(quad.IsValid() && quad.Tangents.size() == 4 && CountWrongTangents(quad) == 0);
        for (const glm::vec4& tangent : quad.Tangents) assert(glm::length(tangent - expected) < 1e-3f);
    };
    hasTangents(MakeQuad([](float x, float y) { return glm::vec2(x, y); }), glm::vec4(1, 0, 0, 1));
    hasTangents(MakeQuad([](float x, float y) { return glm::vec2(y, -x); }), glm::vec4(0, 1, 0, 1));   // UV xoay 90 độ
    hasTangents(MakeQuad([](float x, float y) { return glm::vec2(-x, y); }), glm::vec4(-1, 0, 0, -1)); // UV lật ngang

    // Mesh không có Indices: mỗi 3 đỉnh là một tam giác.
    MeshData triangle = MakeQuad([](float x, float y) { return glm::vec2(x, y); });
    for (auto* values : { &triangle.Positions, &triangle.Normals }) values->resize(3);
    triangle.TextureCoordinates.resize(3);
    triangle.Indices.clear();
    assert(MeshTangentGenerator::Generate(triangle) && triangle.IsValid() && CountWrongTangents(triangle) == 0);
    std::cout << "  -> Tangents along the texture coordinates PASS!\n";
}

// Hai quad chung cạnh giữa, UV đối xứng qua cạnh đó (cách làm hay gặp ở nhân vật): đỉnh trên cạnh cần hai tangent
// ngược nhau nên phải được tách đôi. Tam giác, vị trí và các thuộc tính khác giữ nguyên.
void TestMeshTangentsSplitMirroredSeam() {
    std::cout << "[RUN] Generating tangents on the seam of mirrored texture coordinates...\n";
    MeshData mesh;
    for (const float y : { 0.0f, 1.0f }) {
        for (const float x : { -1.0f, 0.0f, 1.0f }) {
            mesh.Positions.emplace_back(x, y, 0.0f);
            mesh.Normals.emplace_back(0.0f, 0.0f, 1.0f);
            mesh.TextureCoordinates.emplace_back(std::fabs(x), y);
            mesh.Colors.emplace_back(std::fabs(x), y, 0.5f);
        }
    }
    mesh.Indices = { 0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4 };
    const MeshData original = mesh;

    assert(MeshTangentGenerator::Generate(mesh));
    assert(mesh.IsValid() && CountWrongTangents(mesh) == 0);
    assert(mesh.GetVertexCount() == 8 && mesh.Indices.size() == original.Indices.size());
    for (size_t i = 0; i < mesh.Indices.size(); ++i) {
        const unsigned int now = mesh.Indices[i], before = original.Indices[i];
        assert(mesh.Positions[now] == original.Positions[before] && mesh.Normals[now] == original.Normals[before]);
        assert(mesh.TextureCoordinates[now] == original.TextureCoordinates[before]);
        assert(mesh.Colors[now].Red == original.Colors[before].Red && mesh.Colors[now].Green == original.Colors[before].Green);
    }
    std::cout << "  -> Mirrored seam PASS!\n";
}

void TestMeshTangentsNeedTheirInputs() {
    std::cout << "[RUN] Generating tangents for meshes that can't have them...\n";
    const MeshData quad = MakeQuad([](float x, float y) { return glm::vec2(x, y); });
    MeshData noNormals = quad, noTextureCoordinates = quad, notTriangles = quad, badIndex = quad;
    noNormals.Normals.clear();
    noTextureCoordinates.TextureCoordinates.clear();
    notTriangles.Indices = { 0, 1, 2, 3 };
    badIndex.Indices[0] = 4;
    for (MeshData* mesh : { &noNormals, &noTextureCoordinates, &notTriangles, &badIndex }) {
        const std::vector<unsigned int> indices = mesh->Indices;
        assert(!MeshTangentGenerator::Generate(*mesh));
        assert(mesh->Tangents.empty() && mesh->Indices == indices && mesh->Positions.size() == 4);
    }
    // UV suy biến (mọi đỉnh cùng một điểm của ảnh) không có hướng U/V: tangent vẫn phải hữu hạn và dài 1, không NaN.
    MeshData flat = MakeQuad([](float, float) { return glm::vec2(0.5f); });
    assert(MeshTangentGenerator::Generate(flat) && flat.IsValid() && !flat.Tangents.empty());
    for (const glm::vec4& tangent : flat.Tangents) assert(FloatEqual(glm::length(glm::vec3(tangent)), 1.0f) && std::fabs(tangent.w) == 1.0f);
    std::cout << "  -> Tangent inputs PASS!\n";
}

// normal_map.gltf: mỗi node là một quad mặt +Z, phần lớn dùng chung một normal map.
class NormalMapResources : public TestResources {
public:
    std::vector<std::string> Files;
    CoreEngine::ITexture* CreateTexture(
        const std::string& path,
        CoreEngine::TextureColorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& = {}
    ) override
    {
        Files.push_back(path);
        return &texture;
    }
};

void TestSceneImportNormalMap() {
    std::cout << "[RUN] Importing glTF normal maps and tangents...\n";
    NormalMapResources resources;
    FileSceneImporter importer(&resources);
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/normal_map.gltf").string();
    {
        auto scene = importer.ImportScene(file.c_str(), 1000);
        assert(scene && scene->CountMeshes() == 10);
        auto meshOf = [&](const std::string& nodeName) -> const Model::ImportedMesh& {
            for (const auto& node : scene->Nodes) {
                if (node.Name == nodeName) return node.Meshes.at(0);
            }
            assert(false && "node not found");
            return scene->Nodes.at(0).Meshes.at(0);
        };

        const Model::ImportedMaterial& mapped = meshOf("upright").Material;
        assert(mapped.NormalTexture == &resources.texture && FloatEqual(mapped.NormalScale, 1.0f));
        assert(std::filesystem::path(SourceOf(*scene, mapped.NormalTexture)).filename() == "normal_tilt.png");
        assert(FloatEqual(meshOf("half_scale").Material.NormalScale, 0.5f));
        const Model::ImportedMaterial& plain = meshOf("plain").Material;
        assert(!plain.NormalTexture && FloatEqual(plain.NormalScale, 1.0f));

        auto hasTangents = [](const MeshData& data, const glm::vec4& expected) {
            assert(data.IsValid() && data.Tangents.size() == 4);
            for (const glm::vec4& tangent : data.Tangents) assert(glm::length(tangent - expected) < 1e-3f);
        };
        // File không có tangent: tính từ UV, cả khi vật liệu không có normal map (Editor có thể gán sau).
        hasTangents(meshOf("plain").Data, glm::vec4(1, 0, 0, 1));
        hasTangents(meshOf("upright").Data, glm::vec4(1, 0, 0, 1));
        hasTangents(meshOf("rotated_uv").Data, glm::vec4(0, 1, 0, 1));
        hasTangents(meshOf("mirrored_uv").Data, glm::vec4(-1, 0, 0, -1));
        // File có tangent: giữ nguyên, dù khác với hướng của UV.
        hasTangents(meshOf("file_tangent").Data, glm::vec4(0, 1, 0, -1));

        Unique<Node> root = Node::Create("Scene");
        Model::ModelNodeBuilder::Build(*scene, *root, "normal_map");
        auto materialOf = [&](const char* node) {
            return root->FindChild(node, true)
                ->GetComponent<MeshMaterialComponent>()
                ->GetMaterialDataAs<PbrMaterialData>();
        };
        assert(materialOf("upright")->NormalTexture == &resources.texture && FloatEqual(materialOf("upright")->NormalScale, 1.0f));
        assert(FloatEqual(materialOf("half_scale")->NormalScale, 0.5f));
        assert(!materialOf("plain")->NormalTexture);

        // Gộp thành một node thì transform được áp vào đỉnh: node lật (scale x = -1) đổi cả hướng lẫn phía của tangent.
        auto flat = importer.ImportScene(file.c_str(), 1);
        assert(flat && flat->Flattened && flat->CountMeshes() == 10);
        const auto& meshes = flat->Nodes.at(0).Meshes; // cùng thứ tự với các node của file
        hasTangents(meshes[1].Data, glm::vec4(1, 0, 0, 1));
        hasTangents(meshes[4].Data, glm::vec4(-1, 0, 0, -1)); // mirrored_node
        hasTangents(meshes[8].Data, glm::vec4(0, 1, 0, -1));
        hasTangents(meshes[9].Data, glm::vec4(0, 1, 0, 1));   // mirrored_file_tangent
    }
    ECS::Shutdown();
    std::cout << "  -> Normal map import PASS!\n";
}

// Model thật: tangent có sẵn trong file (cubes_with_mirroring_and_pivot.fbx) và tangent phải tính (các file còn lại).
// Con nhện có vài đỉnh mà normal của file quay ngược với mặt tam giác, nên ở đó không có tangent "đúng" để so: chỉ
// kiểm là mọi mesh của nó có tangent.
void TestSceneImportTangentsOfModels() {
    std::cout << "[RUN] Importing the tangents of real models...\n";
    FileSceneImporter importer(nullptr);
    for (const std::string name : { "fbx/cubes_with_mirroring_and_pivot.fbx", "glb/TestCharacter.glb", "fbx/spider.fbx", "obj/spider.obj" }) {
        auto scene = importer.ImportScene((std::filesystem::path(TEST_ASSET_DIR) / "models" / name).string().c_str(), 1000);
        assert(scene && scene->CountMeshes() > 0);
        const bool compare = name.find("spider") == std::string::npos;
        for (const auto& node : scene->Nodes) {
            for (const auto& mesh : node.Meshes) {
                assert(mesh.Data.IsValid() && !mesh.Data.Tangents.empty());
                assert(!compare || CountWrongTangents(mesh.Data) == 0);
            }
        }
    }
    std::cout << "  -> Tangents of real models PASS!\n";
}

void TestCameraBoundariesAndKeyboard() {
    OrbitCamera camera(glm::vec3(0), 5);
    auto projection = camera.GetProjectionMatrix();
    camera.SetViewportSize(100, 0);
    assert(camera.GetProjectionMatrix() == projection);
    camera.SetZoomLimits(0.001f, 1e6f);
    camera.SetDistance(10000);
    camera.CaptureAsInitial();
    camera.Zoom(5000);
    camera.SetTarget({1, 2, 3});
    camera.Reset();
    assert(FloatEqual(camera.GetDistance(), 10000) && Vec3Equal(camera.GetTarget(), {0, 0, 0}));
    bool rejected = false;
    try { camera.SetZoomLimits(10, 1); } catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);
    OrbitCamera limited({0, 0, 0}, 5);
    limited.SetZoomLimits(10, 20);
    limited.Reset();
    assert(FloatEqual(limited.GetDistance(), 10));
    limited.CaptureAsInitial();
    limited.SetZoomLimits(20, 30);
    limited.Reset();
    assert(FloatEqual(limited.GetDistance(), 20));
    camera.SetPerspective(0, 0.1f, 10); // Team API ignores invalid projection parameters.
    assert(camera.GetProjectionMatrix() == projection);

    WxKeyboardInput keyboard;
    InputState input{&keyboard, nullptr};
    OrbitCamera one(glm::vec3(0), 5), split(glm::vec3(0), 5);
    OrbitCameraController oneController(one, input), splitController(split, input);
    keyboard.NotifyKeyDown(WXK_RIGHT);
    oneController.Update(0);
    splitController.Update(0);
    oneController.Update(1);
    splitController.Update(0.5f);
    splitController.Update(0.5f);
    assert(Vec3Equal(one.GetPosition(), split.GetPosition()));
    assert(!Vec3Equal(one.GetPosition(), {0, 0, 5}));
    keyboard.NotifyKeyUp(WXK_RIGHT);
    keyboard.NotifyKeyDown(WXK_PAGEUP);
    oneController.Update(0);
    auto distance = one.GetDistance();
    oneController.Update(0.5f);
    assert(one.GetDistance() < distance);
    keyboard.NotifyKeyUp(WXK_PAGEUP);
    keyboard.NotifyKeyDown('D');
    oneController.Update(0);
    auto before = one.GetTarget();
    oneController.Update(0.5f);
    assert(glm::dot(one.GetTarget() - before, one.GetRight()) > 0);
    keyboard.NotifyKeyUp('D');
    keyboard.Update();
    before = one.GetTarget();
    oneController.Update(0.5f);
    assert(Vec3Equal(one.GetTarget(), before));
    std::cout << "  -> Camera boundaries and keyboard PASS!\n";
}

void TestCameraBindingsAndGestures() {
    using Action = Domain::Camera::OrbitCamera::OrbitCameraAction;
    // All keyboard directions use the same state machine and preserve time scaling.
    const int keys[] = {WXK_LEFT, WXK_RIGHT, WXK_UP, WXK_DOWN, 'A', 'D', 'W', 'S', WXK_PAGEUP, WXK_PAGEDOWN};
    for (int key : keys) {
        WxKeyboardInput keyboard;
        keyboard.NotifyKeyDown(key);
        InputState input{&keyboard, nullptr};
        OrbitCamera one({0, 0, 0}, 5), split({0, 0, 0}, 5);
        OrbitCameraController first(one, input), second(split, input);
        first.Update(0); second.Update(0);
        first.Update(0.2f); second.Update(0.1f); second.Update(0.1f);
        assert(!Vec3Equal(one.GetPosition(), {0, 0, 5}));
        assert(Vec3Equal(one.GetPosition(), split.GetPosition()));
        keyboard.NotifyKeyUp(key);
        auto position = one.GetPosition();
        first.Update(0.2f);
        assert(Vec3Equal(position, one.GetPosition()));
    }

    WxKeyboardInput keyboard;
    WxMouseInput mouse;
    InputState input{&keyboard, &mouse};
    OrbitCamera camera({0, 0, 0}, 5);
    OrbitCameraController controller(camera, input);
    controller.GetInputMap().BindAction(Action::OrbitRight, KeyboardKey::L);
    keyboard.NotifyKeyDown('L');
    controller.Update(0);
    mouse.SetDelta(100, 100); // Hover must not become a drag during keyboard control.
    controller.Update(0.1f);
    assert(FloatEqual(camera.GetAzimuth(), 0.1f) && FloatEqual(camera.GetElevation(), 0));
    keyboard.Update(); mouse.Update();

    // A newly pressed pan gesture overrides orbit; a held orbit resumes after releasing pan.
    mouse.NotifyButtonDown(MouseButton::ButtonRight);
    controller.Update(0);
    auto azimuth = camera.GetAzimuth();
    mouse.SetDelta(10, 0);
    controller.Update(0.1f);
    assert(FloatEqual(camera.GetAzimuth(), azimuth));
    assert(!Vec3Equal(camera.GetTarget(), {0, 0, 0}));
    mouse.NotifyButtonUp(MouseButton::ButtonRight);
    mouse.Update();
    controller.Update(0); // Pan -> Idle
    controller.Update(0); // Idle -> held Orbit
    controller.Update(0.1f);
    assert(camera.GetAzimuth() > azimuth);
    keyboard.NotifyKeyUp('L');
    keyboard.NotifyKeyDown('R');
    controller.Update(0);
    assert(Vec3Equal(camera.GetPosition(), {0, 0, 5}));

    auto map = Domain::Camera::OrbitCamera::CreateDefaultOrbitCameraInputMap();
    InputState empty;
    assert(!map.IsJustPressed(Action::Reset, empty));
    assert(!map.IsContinuousPressed(Action::Orbit, empty));
    assert(!map.IsReleased(Action::Reset, empty));
    std::cout << "  -> Camera bindings and gesture arbitration PASS!\n";
}

std::span<const unsigned char> AsBytes(std::string_view text) {
    return { reinterpret_cast<const unsigned char*>(text.data()), text.size() };
}

std::string ReadFileBytes(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    assert(stream);
    return { std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>() };
}

// Một file glTF nhỏ: phần asset đúng, cộng các khoá truyền vào.
std::string GltfJson(const std::string& members) {
    return R"({"asset":{"version":"2.0"})" + (members.empty() ? "" : "," + members) + "}";
}

// File .glb gồm phần đầu và các chunk { loại, nội dung }.
std::string GlbBytes(const std::vector<std::pair<uint32_t, std::string>>& chunks, uint32_t version = 2, uint32_t extraLength = 0) {
    const auto word = [](uint32_t value) {
        return std::string{ static_cast<char>(value), static_cast<char>(value >> 8), static_cast<char>(value >> 16), static_cast<char>(value >> 24) };
    };
    std::string body;
    for (const auto& [type, data] : chunks) body += word(static_cast<uint32_t>(data.size())) + word(type) + data;
    return "glTF" + word(version) + word(static_cast<uint32_t>(12 + body.size()) + extraLength) + body;
}
constexpr uint32_t GlbJsonChunk = 0x4E4F534A, GlbBinChunk = 0x004E4942;

// URI trong file glTF là dữ liệu không tin cậy: chỉ nhận đường dẫn tương đối và data URI. Đường dẫn mạng bị từ chối vì
// Windows gửi thông tin đăng nhập tới máy đó khi mở nó.
void TestGltfUri() {
    std::cout << "[RUN] Testing glTF URIs...\n";
    for (const char* refused : { "http://a/b.png", "file:///c:/a.png", "C:/a.png", "C:a.png", "/etc/a", "//host/s/a.png", "\\\\host\\s\\a.png",
                                 "%5C%5Chost%5Cs%5Ca.png", "%2F%2Fhost/a.png", "a.png:stream", "a%00.png", "%FF.png", "" }) {
        assert(!GltfUri::ToRelativePath(refused));
    }
    assert(GltfUri::ToRelativePath("../textures/a%20b.png") == std::filesystem::path("../textures/a b.png"));
    assert(GltfUri::ToRelativePath("textures\\a.png") == std::filesystem::path("textures/a.png"));
    assert(GltfUri::ToRelativePath("100%.png") == std::filesystem::path("100%.png")); // dấu % không theo sau bởi hai chữ số hex
    assert(GltfUri::ToRelativePath("\xE1\xBA\xA3nh.png") == std::filesystem::path(u8"\u1ea3nh.png"));
    assert(GltfUri::ToRelativePath(GltfUri::Encode("\xE1\xBA\xA3nh g%20.png")) == std::filesystem::path(u8"\u1ea3nh g%20.png"));
    assert(GltfUri::Encode("a b/c#1.png") == "a%20b/c%231.png");

    assert(GltfUri::IsDataUri("data:image/png;base64,AA==") && !GltfUri::IsDataUri("data.bin"));
    using Bytes = std::vector<unsigned char>;
    assert(GltfUri::DecodeData("data:application/octet-stream;base64,AAEC") == (Bytes{ 0, 1, 2 }));
    assert(GltfUri::DecodeData("data:;base64,+/8=") == (Bytes{ 0xFB, 0xFF }));
    assert(GltfUri::DecodeData("data:;base64,+/8") == (Bytes{ 0xFB, 0xFF })); // thiếu dấu =
    assert(GltfUri::DecodeData("data:;base64,").empty());
    for (const char* broken : { "data:;base64,A", "data:;base64,A*==", "data:;base64,AA=A", "data:text/plain,abc", "data:;base64" }) {
        bool refused = false;
        try { GltfUri::DecodeData(broken); } catch (const GltfError&) { refused = true; }
        assert(refused);
    }
    std::cout << "  -> glTF URIs PASS!\n";
}

void TestGltfReaderReadsFixtures() {
    std::cout << "[RUN] Reading glTF documents...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;

    const GltfDocument lights = GltfReader::ReadFile(assets / "features/gltf/lights.gltf");
    assert(lights.Nodes.size() == 5 && lights.Scene == 0 && lights.Scenes[0].Nodes.size() == 4);
    assert(lights.Buffers.size() == 1 && lights.Buffers[0].Data.size() == 68);
    assert(lights.Lights.size() == 3);
    assert(lights.Lights[0].Type == GltfLightType::Directional && lights.Lights[0].Intensity == 3.0f && Vec3Equal(lights.Lights[0].Color, { 1, 1, 0.9f }));
    assert(lights.Lights[1].Type == GltfLightType::Point && lights.Lights[1].Range == 8.0f);
    assert(lights.Lights[2].Type == GltfLightType::Spot && !lights.Lights[2].Range);
    assert(FloatEqual(lights.Lights[2].InnerConeAngle, 0.2f) && FloatEqual(lights.Lights[2].OuterConeAngle, 0.5f));

    const GltfDocument embedded = GltfReader::ReadFile(assets / "features/glb/embedded.glb");
    assert(embedded.Images.size() == 1 && embedded.Images[0].BufferView == 3 && embedded.Images[0].MimeType == "image/png");
    const GltfBufferView& image = embedded.BufferViews[3];
    assert(embedded.Buffers[0].Data.size() >= image.ByteOffset + image.ByteLength);
    assert(embedded.Buffers[0].Data[image.ByteOffset] == 0x89 && embedded.Buffers[0].Data[image.ByteOffset + 1] == 'P');

    const GltfDocument fox = GltfReader::ReadFile(assets / "models/gltf/Fox.gltf"); // .bin nằm ở file riêng
    assert(fox.SkinCount == 1 && fox.Animations.size() == 3 && fox.Cameras.empty());
    assert(fox.Meshes[0].Primitives[0].Attributes.contains("JOINTS_0") && !fox.Buffers[0].Data.empty());

    const GltfDocument masked = GltfReader::ReadFile(assets / "features/gltf/alpha_modes_mask.gltf");
    assert(masked.Materials[0].Alpha == GltfAlphaMode::Opaque);
    assert(masked.Materials[2].Alpha == GltfAlphaMode::Mask && FloatEqual(masked.Materials[2].AlphaCutoff, 0.3f));
    std::cout << "  -> glTF documents PASS!\n";
}

// Các khoá không có trong file nhận giá trị mặc định của đặc tả, và những cách viết hợp lệ nhưng ít gặp vẫn đọc được.
void TestGltfReaderValues() {
    std::cout << "[RUN] Reading glTF values...\n";
    const auto read = [](const std::string& members) { return GltfReader::Read(AsBytes(GltfJson(members)), {}); };

    const GltfDocument defaults = read(R"("nodes":[{}],"materials":[{"pbrMetallicRoughness":{}},{}],"samplers":[{}],
        "extensions":{"KHR_lights_punctual":{"lights":[{"type":"spot"}]}})");
    assert(defaults.Nodes[0].Scale == glm::vec3(1) && defaults.Nodes[0].Rotation == glm::quat(1, 0, 0, 0) && !defaults.Nodes[0].Matrix);
    assert(defaults.Nodes[0].Mesh == -1 && defaults.Nodes[0].Light == -1);
    const GltfMaterial& material = defaults.Materials[0];
    assert(material.HasMetallicRoughness && !defaults.Materials[1].HasMetallicRoughness);
    assert(material.BaseColorFactor == glm::vec4(1) && material.MetallicFactor == 1 && material.RoughnessFactor == 1 && material.EmissiveFactor == glm::vec3(0));
    assert(material.Alpha == GltfAlphaMode::Opaque && material.AlphaCutoff == 0.5f && !material.DoubleSided && material.BaseColorTexture.Index == -1);
    assert(defaults.Samplers[0].WrapS == 10497 && defaults.Samplers[0].WrapT == 10497 && defaults.Samplers[0].MinFilter == 0);
    const GltfLight& light = defaults.Lights[0];
    assert(light.Color == glm::vec3(1) && light.Intensity == 1 && !light.Range && light.InnerConeAngle == 0 && FloatEqual(light.OuterConeAngle, 0.785398f));

    // Không có scene: mọi node không có cha là gốc. Có scene nhưng không nêu cái nào: lấy cái đầu.
    const GltfDocument noScene = read(R"("nodes":[{"children":[1]},{},{}])");
    assert(noScene.Scene == 0 && noScene.Scenes[0].Nodes == (std::vector<int>{ 0, 2 }));
    assert(read(R"("nodes":[{},{}],"scenes":[{"nodes":[1]},{"nodes":[0]}])").Scene == 0);
    assert(read(R"("nodes":[{},{}],"scenes":[{"nodes":[1]},{"nodes":[0]}],"scene":1)").Scene == 1);

    // Số nguyên viết như số thực; matrix theo cột; quaternion trong file là x, y, z, w.
    const GltfDocument numbers = read(R"("nodes":[{"mesh":0.0,"matrix":[1,0,0,0, 0,1,0,0, 0,0,1,0, 5,6,7,1]},{"rotation":[0,1,0,0]}],
        "meshes":[{"primitives":[{"attributes":{}}]}])");
    assert(numbers.Nodes[0].Mesh == 0 && numbers.Nodes[0].Matrix && (*numbers.Nodes[0].Matrix)[3] == glm::vec4(5, 6, 7, 1));
    assert(numbers.Nodes[1].Rotation == glm::quat(0, 0, 1, 0));
    assert(numbers.Meshes[0].Primitives[0].Mode == GltfPrimitiveMode::Triangles);

    const GltfDocument extended = read(R"("textures":[{"source":0}],"images":[{"uri":"a.png"}],"materials":[{
        "extensions":{"KHR_materials_pbrSpecularGlossiness":{"diffuseFactor":[1,0,0,0.5],"diffuseTexture":{"index":0}}},
        "normalTexture":{"index":0,"scale":0.5,"texCoord":1,"extensions":{"KHR_texture_transform":{"offset":[0.25,0],"texCoord":0}}},
        "occlusionTexture":{"index":0,"strength":0.75},
        "extras":{"InputProcessor":{"ambient":[0.1,0.2,0.3],"specular":[0.5,0.5,0.5],"shininess":64,"specularTexture":{"index":0}}}},
        {"extras":"text"},{"extras":{"InputProcessor":7}}],
        "nodes":[{"extras":{"InputProcessor":{"castShadows":{"mesh":false,"light":true}}}},{"extras":[1]}])");
    const GltfMaterial& phong = extended.Materials[0];
    assert(phong.SpecularGlossiness && phong.SpecularGlossiness->DiffuseFactor == glm::vec4(1, 0, 0, 0.5f) && phong.SpecularGlossiness->DiffuseTexture.Index == 0);
    assert(phong.NormalTexture.Scale == 0.5f && phong.NormalTexture.TexCoord == 1);
    const auto& transform = phong.NormalTexture.Transform;
    assert(transform && transform->Offset == glm::vec2(0.25f, 0) && transform->TexCoord == 0);
    assert(phong.OcclusionTexture.Scale == 0.75f);
    assert(phong.Phong && Vec3Equal(phong.Phong->Ambient, { 0.1f, 0.2f, 0.3f }) && phong.Phong->Shininess == 64 && phong.Phong->SpecularTexture.Index == 0);
    assert(!extended.Materials[1].Phong && !extended.Materials[2].Phong); // extras của chương trình khác
    assert(extended.Nodes[0].CastMeshShadows == false && extended.Nodes[0].CastLightShadows == true && !extended.Nodes[1].CastMeshShadows);

    // BOM ở đầu file; chunk lạ trong .glb được bỏ qua; BIN dài hơn byteLength vì phần đệm.
    assert(GltfReader::Read(AsBytes("\xEF\xBB\xBF" + GltfJson(R"("nodes":[{}])")), {}).Nodes.size() == 1);
    const std::string json = GltfJson(R"("buffers":[{"byteLength":2}])");
    const GltfDocument glb = GltfReader::Read(AsBytes(GlbBytes({ { GlbJsonChunk, json }, { GlbBinChunk, "abcd" }, { 0x12345678, "????" } })), {});
    assert(glb.Buffers[0].Data == (std::vector<unsigned char>{ 'a', 'b' }));
    std::cout << "  -> glTF values PASS!\n";
}

// File hỏng bị từ chối với thông báo nêu đúng chỗ sai, không đọc ra ngoài vùng nhớ.
void TestGltfReaderRejects() {
    std::cout << "[RUN] Refusing broken glTF files...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    const auto root = WriteModelFiles("ip_gltf_rejects", { { "short.bin", "abc" } });
    const auto refuse = [&](const std::string& bytes, const std::string& reason) {
        try {
            GltfReader::Read(AsBytes(bytes), root);
        } catch (const GltfError& error) {
            if (std::string(error.what()).find(reason) != std::string::npos) return;
            std::cerr << "Expected '" << reason << "', got '" << error.what() << "'\n";
            assert(false);
        }
        std::cerr << "Not refused: " << reason << "\n";
        assert(false);
    };
    refuse(ReadFileBytes(assets / "features/gltf/invalid.gltf"), "JSON");
    refuse("", "empty");
    // Lồng quá sâu không được làm tràn stack, kể cả khi JSON hợp lệ.
    refuse(std::string(1000000, '['), "JSON");
    const std::string nested = GltfJson("\"extras\":" + std::string(1000000, '[') + std::string(1000000, ']'));
    assert(GltfReader::Read(AsBytes(nested), root).Nodes.empty());
    refuse("[]", "object");
    refuse(R"({"asset":{"version":"1.0"}})", "1.0");
    refuse(R"({"asset":{"version":"2.1","minVersion":"2.1"}})", "2.1");
    refuse("{}", "asset");
    refuse(GltfJson(R"("nodes":{})"), "nodes");
    refuse(GltfJson(R"("nodes":[{"mesh":99}])"), "nodes[0].mesh");
    refuse(GltfJson(R"("nodes":[{"mesh":"a"}])"), "nodes[0].mesh");
    refuse(GltfJson(R"("nodes":[{"mesh":-1}])"), "nodes[0].mesh");
    refuse(GltfJson(R"("nodes":[{"mesh":0.5}])"), "nodes[0].mesh");
    refuse(GltfJson(R"("nodes":[{"scale":[1,1]}])"), "nodes[0].scale");
    refuse(GltfJson(R"("nodes":[{"scale":[1,1,1e300]}])"), "nodes[0].scale");
    refuse(GltfJson(R"("nodes":[{"children":[0]}])"), "node 0");
    refuse(GltfJson(R"("nodes":[{"children":[1]},{"children":[0]}])"), "cycle");
    refuse(GltfJson(R"("nodes":[{"children":[2]},{"children":[2]},{}])"), "node 2");
    refuse(GltfJson(R"("nodes":[{"children":[1]},{}],"scenes":[{"nodes":[1]}])"), "node 1");
    refuse(GltfJson(R"("nodes":[{}],"scenes":[{"nodes":[0,0]}])"), "node 0");
    refuse(GltfJson(R"("scene":3)"), "scene");
    refuse(GltfJson(R"("meshes":[{"primitives":[{"attributes":{"POSITION":7}}]}])"), "meshes[0].primitives[0].attributes.POSITION");
    refuse(GltfJson(R"("meshes":[{"primitives":[{"attributes":{},"mode":7}]}])"), "meshes[0].primitives[0].mode");
    refuse(GltfJson(R"("materials":[{"normalTexture":{"index":0}}])"), "materials[0].normalTexture.index");
    refuse(GltfJson(R"("materials":[{"normalTexture":{}}])"), "materials[0].normalTexture.index");
    refuse(GltfJson(R"("materials":[{"alphaMode":"GLASS"}])"), "materials[0].alphaMode");
    refuse(GltfJson(R"("accessors":[{"componentType":5124,"count":1,"type":"SCALAR"}])"), "accessors[0].componentType");
    refuse(GltfJson(R"("accessors":[{"componentType":5126,"type":"SCALAR"}])"), "accessors[0].count");
    // Offset và độ dài gần 2^64 không được cộng tràn thành số nhỏ.
    const std::string buffer = R"("buffers":[{"byteLength":3,"uri":"short.bin"}],)";
    refuse(GltfJson(buffer + R"("bufferViews":[{"buffer":0,"byteLength":4}])"), "bufferViews[0]");
    refuse(GltfJson(buffer + R"("bufferViews":[{"buffer":0,"byteOffset":3,"byteLength":1}])"), "bufferViews[0]");
    refuse(GltfJson(buffer + R"("bufferViews":[{"buffer":0,"byteOffset":18446744073709551615,"byteLength":2}])"), "bufferViews[0]");
    refuse(GltfJson(buffer + R"("bufferViews":[{"buffer":1,"byteLength":1}])"), "bufferViews[0].buffer");
    refuse(GltfJson(R"("buffers":[{"byteLength":4,"uri":"short.bin"}])"), "short.bin");
    refuse(GltfJson(R"("buffers":[{"byteLength":4,"uri":"missing.bin"}])"), "missing.bin");
    refuse(GltfJson(R"("buffers":[{"byteLength":1,"uri":"../ip_gltf_rejects"}])"), "ip_gltf_rejects"); // một thư mục
    refuse(GltfJson(R"("buffers":[{"byteLength":1,"uri":"NUL"}])"), "NUL");                               // một thiết bị của Windows
    refuse(GltfJson(R"("buffers":[{"byteLength":1,"uri":"//host/a.bin"}])"), "//host/a.bin");
    refuse(GltfJson(R"("buffers":[{"byteLength":9,"uri":"data:;base64,AAEC"}])"), "buffers[0]");

    const std::string json = GltfJson("");
    refuse(GlbBytes({ { GlbJsonChunk, json } }, 2, 1), "longer");
    refuse(GlbBytes({ { GlbJsonChunk, json } }, 3), "version 3");
    refuse(GlbBytes({ { GlbBinChunk, "abcd" }, { GlbJsonChunk, json } }), "JSON");
    refuse(GlbBytes({}), "JSON");
    refuse("glTF", "header");
    std::string longChunk = GlbBytes({ { GlbJsonChunk, json } });
    longChunk[15] = '\x7F'; // độ dài chunk vượt file
    refuse(longChunk, "chunk");
    refuse(GlbBytes({ { GlbJsonChunk, GltfJson(R"("buffers":[{"byteLength":5}])") }, { GlbBinChunk, "abcd" } }), "buffers[0]");
    std::filesystem::remove_all(root);
    std::cout << "  -> Broken glTF files PASS!\n";
}

// Thêm một accessor cùng buffer và bufferView riêng chứa đúng các giá trị đã cho; trả về chỉ số của accessor.
template <typename T>
int AddGltfAccessor(GltfDocument& document, const std::vector<T>& values, GltfComponentType componentType, GltfAccessorType type, uint64_t count) {
    GltfBuffer buffer;
    buffer.ByteLength = values.size() * sizeof(T);
    buffer.Data.resize(static_cast<size_t>(buffer.ByteLength));
    if (!values.empty()) std::memcpy(buffer.Data.data(), values.data(), buffer.Data.size());
    GltfBufferView view;
    view.Buffer = static_cast<int>(document.Buffers.size());
    view.ByteLength = buffer.ByteLength;
    GltfAccessor accessor;
    accessor.BufferView = static_cast<int>(document.BufferViews.size());
    accessor.ComponentType = componentType;
    accessor.Type = type;
    accessor.Count = count;
    document.Buffers.push_back(std::move(buffer));
    document.BufferViews.push_back(view);
    document.Accessors.push_back(accessor);
    return static_cast<int>(document.Accessors.size()) - 1;
}

// Thay giá trị của các phần tử indices trong accessor bằng values.
void MakeGltfSparse(GltfDocument& document, int accessor, const std::vector<uint16_t>& indices, const std::vector<float>& values) {
    const int indexAccessor = AddGltfAccessor(document, indices, GltfComponentType::UnsignedShort, GltfAccessorType::Scalar, indices.size());
    const int valueAccessor = AddGltfAccessor(document, values, GltfComponentType::Float, GltfAccessorType::Scalar, values.size());
    GltfSparse sparse;
    sparse.Count = indices.size();
    sparse.IndicesType = GltfComponentType::UnsignedShort;
    sparse.IndicesBufferView = document.Accessors[indexAccessor].BufferView;
    sparse.ValuesBufferView = document.Accessors[valueAccessor].BufferView;
    document.Accessors[accessor].Sparse = sparse;
}

void TestGltfAccessorValues() {
    std::cout << "[RUN] Reading glTF accessors...\n";
    using Floats = std::vector<float>;
    using Type = GltfComponentType;
    const auto readScalars = [](const auto& values, Type componentType, bool normalized) {
        GltfDocument document;
        const int accessor = AddGltfAccessor(document, values, componentType, GltfAccessorType::Scalar, values.size());
        document.Accessors[accessor].Normalized = normalized;
        return GltfAccessorReader(document).ReadFloats(accessor, GltfAccessorType::Scalar);
    };
    assert(readScalars(std::vector<uint8_t>{ 0, 255 }, Type::UnsignedByte, true) == (Floats{ 0, 1 }));
    assert(readScalars(std::vector<int8_t>{ -128, -127, 127 }, Type::Byte, true) == (Floats{ -1, -1, 1 }));
    assert(readScalars(std::vector<uint16_t>{ 65535 }, Type::UnsignedShort, true) == (Floats{ 1 }));
    assert(readScalars(std::vector<int16_t>{ -32768, 32767 }, Type::Short, true) == (Floats{ -1, 1 }));
    assert(readScalars(std::vector<int16_t>{ -5 }, Type::Short, false) == (Floats{ -5 }));
    assert(readScalars(std::vector<uint32_t>{ 70000 }, Type::UnsignedInt, false) == (Floats{ 70000 }));

    // Mỗi phần tử VEC3 chiếm 16 byte: số thứ tư là phần đệm, phần tử cuối không cần có đệm.
    GltfDocument strided;
    const int padded = AddGltfAccessor(strided, Floats{ -1, 1, 2, 3, 99, 4, 5, 6 }, Type::Float, GltfAccessorType::Vec3, 2);
    strided.Accessors[padded].ByteOffset = 4;
    strided.BufferViews[0].ByteStride = 16;
    assert(GltfAccessorReader(strided).ReadFloats(padded, GltfAccessorType::Vec3) == (Floats{ 1, 2, 3, 4, 5, 6 }));

    GltfDocument sparse;
    const int replaced = AddGltfAccessor(sparse, Floats{ 1, 2, 3 }, Type::Float, GltfAccessorType::Scalar, 3);
    MakeGltfSparse(sparse, replaced, { 1 }, { 9 });
    assert(GltfAccessorReader(sparse).ReadFloats(replaced, GltfAccessorType::Scalar) == (Floats{ 1, 9, 3 }));
    const int zeros = AddGltfAccessor(sparse, Floats{}, Type::Float, GltfAccessorType::Scalar, 3);
    sparse.Accessors[zeros].BufferView = -1;
    assert(GltfAccessorReader(sparse).ReadFloats(zeros, GltfAccessorType::Scalar) == (Floats{ 0, 0, 0 }));
    MakeGltfSparse(sparse, zeros, { 2 }, { 7 });
    assert(GltfAccessorReader(sparse).ReadFloats(zeros, GltfAccessorType::Scalar) == (Floats{ 0, 0, 7 }));

    GltfDocument indices;
    const int bytes = AddGltfAccessor(indices, std::vector<uint8_t>{ 0, 255 }, Type::UnsignedByte, GltfAccessorType::Scalar, 2);
    const int words = AddGltfAccessor(indices, std::vector<uint32_t>{ 4294967295u, 16777217u }, Type::UnsignedInt, GltfAccessorType::Scalar, 2);
    assert(GltfAccessorReader(indices).ReadIndices(bytes) == (std::vector<unsigned int>{ 0, 255 }));
    assert(GltfAccessorReader(indices).ReadIndices(words) == (std::vector<unsigned int>{ 4294967295u, 16777217u })); // float không giữ được
    assert(GltfAccessorReader(indices).ReadBytes(indices.Accessors[bytes].BufferView).size() == 2);
    std::cout << "  -> glTF accessors PASS!\n";
}

void TestGltfAccessorBounds() {
    std::cout << "[RUN] Refusing glTF accessors that reach outside their data...\n";
    using Type = GltfComponentType;
    // change sửa một accessor đúng (4 số thực, sparse ở phần tử 1 và 2) thành sai.
    const auto refuse = [](auto change, const std::string& reason, GltfAccessorType expected = GltfAccessorType::Scalar) {
        GltfDocument document;
        const int accessor = AddGltfAccessor(document, std::vector<float>{ 1, 2, 3, 4 }, Type::Float, GltfAccessorType::Scalar, 4);
        MakeGltfSparse(document, accessor, { 1, 2 }, { 8, 9 });
        assert(GltfAccessorReader(document).ReadFloats(accessor, GltfAccessorType::Scalar) == (std::vector<float>{ 1, 8, 9, 4 }));
        change(document, document.Accessors[accessor]);
        try {
            GltfAccessorReader(document).ReadFloats(accessor, expected);
        } catch (const GltfError& error) {
            if (std::string(error.what()).find(reason) != std::string::npos) return;
            std::cerr << "Expected '" << reason << "', got '" << error.what() << "'\n";
            assert(false);
        }
        std::cerr << "Not refused: " << reason << "\n";
        assert(false);
    };
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Count = 5; }, "past the end");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.ByteOffset = 1; }, "past the end"); // vượt đúng 1 byte
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.ByteOffset = UINT64_MAX; }, "past the end");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Count = 1ull << 62; }, "past the end"); // Count * 4 tràn thành 0
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Count = (1ull << 62) + 1; }, "past the end");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Count = 0; }, "no elements");
    refuse([](GltfDocument& document, GltfAccessor&) { document.BufferViews[0].ByteStride = 2; }, "byteStride");
    refuse([](GltfDocument& document, GltfAccessor&) { document.BufferViews[0].ByteStride = UINT64_MAX; }, "past the end");
    refuse([](GltfDocument& document, GltfAccessor&) { document.Buffers[0].Data.clear(); }, "no data");
    refuse([](GltfDocument&, GltfAccessor&) {}, "VEC2", GltfAccessorType::Vec2);
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.BufferView = -1; accessor.Count = (1u << 24) + 1; }, "elements");
    refuse([](GltfDocument& document, GltfAccessor&) { document.Buffers[1].Data = { 1, 0, 4, 0 }; }, "sparse"); // chỉ số bằng Count
    refuse([](GltfDocument& document, GltfAccessor&) { document.Buffers[1].Data = { 2, 0, 1, 0 }; }, "sparse"); // không tăng dần
    refuse([](GltfDocument& document, GltfAccessor&) { document.Buffers[1].Data = { 1, 0, 1, 0 }; }, "sparse");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Sparse->Count = 3; }, "past the end");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Sparse->Count = 5; }, "sparse");
    refuse([](GltfDocument&, GltfAccessor& accessor) { accessor.Sparse->IndicesType = Type::Float; }, "sparse");

    // Chỉ số tam giác: SCALAR, số nguyên không dấu, không normalized.
    const auto refuseIndices = [](Type componentType, GltfAccessorType type, bool normalized) {
        GltfDocument document;
        const int accessor = AddGltfAccessor(document, std::vector<uint32_t>{ 0, 1, 2, 3 }, componentType, type, 2);
        document.Accessors[accessor].Normalized = normalized;
        try { GltfAccessorReader(document).ReadIndices(accessor); } catch (const GltfError&) { return true; }
        return false;
    };
    assert(!refuseIndices(Type::UnsignedInt, GltfAccessorType::Scalar, false));
    assert(refuseIndices(Type::Float, GltfAccessorType::Scalar, false) && refuseIndices(Type::Short, GltfAccessorType::Scalar, false));
    assert(refuseIndices(Type::UnsignedInt, GltfAccessorType::Vec2, false) && refuseIndices(Type::UnsignedInt, GltfAccessorType::Scalar, true));
    std::cout << "  -> glTF accessor bounds PASS!\n";
}

// ImportedScene::Textures cho exporter biết texture từ đâu mà có: byte gốc của ảnh nhúng, và cách lấy mẫu (ITexture
// không cho đọc lại).
void TestSceneImportTextureOrigins() {
    std::cout << "[RUN] Recording where the textures of a model came from...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    ConfiguredResources resources;
    Model::AssimpSceneImporter importer(&resources);

    const auto embedded = importer.ImportScene((assets / "features/glb/embedded.glb").string().c_str(), 1000);
    assert(embedded && embedded->Textures.size() == 1);
    const Model::ImportedTexture& image = embedded->Textures[0];
    assert(
        image.Source == "embedded image 0" && image.Texture == embedded->Nodes[0].Meshes[0].Material.BaseColorTexture
    );
    assert(image.EmbeddedBytes && image.EmbeddedBytes->size() > 8);
    assert(std::equal(image.EmbeddedBytes->begin(), image.EmbeddedBytes->begin() + 4, std::vector<unsigned char>{ 0x89, 'P', 'N', 'G' }.begin()));

    const auto wrapped = importer.ImportScene((assets / "features/gltf/texture_wrap.gltf").string().c_str(), 1000);
    assert(wrapped && wrapped->Textures.size() == 6); // không còn texture của file trước
    for (const Model::ImportedNode& node : wrapped->Nodes) {
        if (node.Name != "file_clamp_s") continue;
        const auto found = std::find_if(
            wrapped->Textures.begin(), wrapped->Textures.end(), [&](const Model::ImportedTexture& texture) {
                return texture.Texture == node.Meshes[0].Material.BaseColorTexture;
            }
        );
        assert(found != wrapped->Textures.end() && !found->EmbeddedBytes);
        assert(found->Sampler.WrapSMethod == WrapMethod::ClampToEdge && found->Sampler.WrapTMethod == WrapMethod::Repeat);
        assert(std::filesystem::path(found->Source).filename() == "texture.png");
        std::cout << "  -> Texture origins PASS!\n";
        return;
    }
    assert(false && "file_clamp_s not found");
}

// Các giá trị mà file glTF xuất từ Editor mang theo: cường độ tách khỏi màu, đổ bóng, ambient.
void TestModelNodeBuilderLightAndShadow() {
    std::cout << "[RUN] Building light intensity, shadow casting and ambient...\n";
    Model::ImportedScene scene;
    Model::ImportedNode& node = scene.Nodes.emplace_back();
    const auto addLight = [&](const char* name, Model::LightType type, const glm::vec3& color, float intensity, bool castShadows) {
        Model::ImportedLight& light = node.Lights.emplace_back();
        light.Name = name;
        light.Type = type;
        light.Color = color;
        light.Intensity = intensity;
        light.CastShadows = castShadows;
        light.OuterConeAngle = 0.5f;
    };
    addLight("Sun", Model::LightType::Directional, { 1.0f, 0.5f, 0.0f }, 0.8f, true);
    addLight("Bulb", Model::LightType::Point, { 3.0f, 3.0f, 2.7f }, 1.0f, false); // Assimp gộp cường độ vào màu
    addLight("Spot", Model::LightType::Spot, { 2.0f, 1.0f, 0.0f }, 5.0f, true);
    Model::ImportedMesh& mesh = node.Meshes.emplace_back();
    mesh.Data.Positions = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } };
    mesh.CastShadows = false;
    std::get<Model::ImportedPhong>(mesh.Material.Shading).Ambient = {0.2f, 0.3f, 0.4f};

    const Unique<Node> root = Node::Create("Scene");
    assert(Model::ModelNodeBuilder::Build(scene, *root, "model"));
    const auto* sun = root->FindChild("Sun", true)->GetComponent<DirectionalLightComponent>();
    assert(FloatEqual(sun->Color.Red, 1.0f) && FloatEqual(sun->Color.Green, 0.5f) && FloatEqual(sun->Intensity, 0.8f) && sun->CastShadows);
    const auto* bulb = root->FindChild("Bulb", true)->GetComponent<PointLightComponent>();
    assert(FloatEqual(bulb->Color.Red, 1.0f) && FloatEqual(bulb->Color.Blue, 0.9f) && FloatEqual(bulb->Intensity, 3.0f) && !bulb->CastShadows);
    const auto* spot = root->FindChild("Spot", true)->GetComponent<SpotLightComponent>();
    assert(FloatEqual(spot->Color.Red, 1.0f) && FloatEqual(spot->Color.Green, 0.5f) && FloatEqual(spot->Intensity, 10.0f) && spot->CastShadows);

    const Node* model = root->FindChild("model", true);
    const MeshConfigComponent* config = model->GetComponent<MeshConfigComponent>();
    assert(config && !config->CastShadows && !config->CullFaceOptions.Enabled && !config->BlendOptions.Enabled);
    assert(config->DepthOptions.Enabled && config->DepthOptions.Operation == DepthOperation::ReadAndWrite);
    const PhongMaterialData* material = model->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>();
    assert(FloatEqual(material->Ambient.Red, 0.2f) && FloatEqual(material->Ambient.Green, 0.3f) && FloatEqual(material->Ambient.Blue, 0.4f));
    ECS::Shutdown();
    std::cout << "  -> Light intensity and shadow casting PASS!\n";
}

// Dựng một file .glb trong bộ nhớ: Add() thêm một accessor (kèm bufferView và dữ liệu), Write() ghép với phần JSON còn lại.
class GlbBuilder {
public:
    template <typename T>
    int Add(const std::vector<T>& values, GltfComponentType componentType, const std::string& type, bool normalized = false) {
        static const std::map<std::string, size_t> ComponentCounts{ { "SCALAR", 1 }, { "VEC2", 2 }, { "VEC3", 3 }, { "VEC4", 4 } };
        const size_t size = values.size() * sizeof(T);
        mViews += (mCount ? "," : "") + std::format(R"({{"buffer":0,"byteOffset":{},"byteLength":{}}})", mData.size(), size);
        mAccessors += (mCount ? "," : "") + std::format(R"({{"bufferView":{},"componentType":{},"count":{},"type":"{}","normalized":{}}})", mCount,
            static_cast<int>(componentType), values.size() / ComponentCounts.at(type), type, normalized);
        mData.append(reinterpret_cast<const char*>(values.data()), size);
        mData.resize((mData.size() + 3) / 4 * 4);
        return mCount++;
    }
    int AddFloats(const std::vector<float>& values, const std::string& type) { return Add(values, GltfComponentType::Float, type); }
    int AddIndices(const std::vector<uint16_t>& values) { return Add(values, GltfComponentType::UnsignedShort, "SCALAR"); }

    // members: các khoá còn lại của file (nodes, meshes...).
    std::string Write(const std::string& members) const {
        return GlbBytes({ { GlbJsonChunk, GltfJson(std::format(R"("buffers":[{{"byteLength":{}}}],"bufferViews":[{}],"accessors":[{}],)", mData.size(), mViews, mAccessors) + members) },
            { GlbBinChunk, mData } });
    }

private:
    std::string mData, mViews, mAccessors;
    int mCount = 0;
};

// Đọc các byte của một file glTF thành cảnh. nullptr khi file bị từ chối; ngoại lệ khác GltfError là lỗi của importer.
std::unique_ptr<Model::ImportedScene> ImportGltf(const std::string& bytes, CoreEngine::BaseResourceManager* resources = nullptr, const std::filesystem::path& directory = {}, size_t maxEntities = 1000) {
    try {
        return Model::GltfSceneImporter(resources).ImportDocument(GltfReader::Read(AsBytes(bytes), directory), directory, maxEntities);
    } catch (const GltfError&) {
        return nullptr;
    }
}

bool HasWarning(const Model::ImportedScene& scene, const std::string& text) {
    return std::any_of(scene.Warnings.begin(), scene.Warnings.end(), [&](const std::string& warning) { return warning.find(text) != std::string::npos; });
}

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
    assert(fox->Animations.size() == 3 && !HasWarning(*fox, "animation") && HasWarning(*fox, "skin"));
    std::cout << "  -> glTF nodes PASS!\n";
}

// Đặt các node của model vào tư thế của một clip tại một thời điểm (giây).
void PoseModel(const Node& model, const std::string& clipName, float time)
{
    auto* animator = model.GetComponent<AnimatorComponent>();
    assert(animator && animator->GetController());
    const auto clip = animator->GetController()->FindClip(clipName);
    assert(clip);
    animator->PreviewClip(*clip, time);
}

void TestGltfImportAnimations()
{
    std::cout << "[RUN] Importing glTF animations...\n";
    const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/animation.gltf").string();
    const auto scene = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(scene && scene->Warnings.empty());
    const Unique<Node> root = Node::Create("Scene");
    const Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "model");

    // Mỗi animation là một state; mở file không tự phát.
    const auto* animator = model->GetComponent<AnimatorComponent>();
    assert(animator && !animator->IsPlayOnStart() && !animator->IsPlaying());
    const AnimatorController& controller = *animator->GetController();
    assert(
        controller.GetStates().size() == 2 && controller.GetClips().size() == 2 && controller.GetDefaultState() == 0
    );
    assert(controller.GetStates()[0].Name == "Move" && controller.GetStates()[1].Name == "Turn");
    assert(
        controller.GetStates()[0].Clip->IsLooping() && FloatEqual(controller.GetStates()[1].Clip->GetDuration(), 2.0f)
    );

    // Hai node anh em cùng tên "Arm" (chỉ node sau chuyển động), và một node có dấu / trong tên.
    const auto transformOf = [&](size_t child) {
        return model->GetChild(child)->GetComponent<TransformComponent>();
    };
    const auto* tip = model->GetChild(2)->GetChild(0)->GetComponent<TransformComponent>();
    PoseModel(*model, "Move", 0.25f);
    assert(
        Vec3Equal(transformOf(0)->GetPosition(), {-2, 0, 0}) && Vec3Equal(transformOf(1)->GetPosition(), {2, 0.5f, 0})
    );
    assert(Vec3Equal(tip->GetScale(), glm::vec3(1))); // STEP: giữ nguyên tới key sau
    PoseModel(*model, "Move", 0.5f);
    assert(Vec3Equal(tip->GetScale(), glm::vec3(2)) && Vec3Equal(transformOf(1)->GetPosition(), {2, 1, 0}));
    PoseModel(*model, "Move", 0.99f);
    assert(Vec3Equal(tip->GetScale(), glm::vec3(2)));

    // CUBICSPLINE: công thức Hermite của đặc tả (phụ lục C.5), tiếp tuyến nhân với độ dài 2 s của đoạn.
    const float half = std::sqrt(0.5f);
    for (const float time : {0.0f, 0.1f, 0.5f, 1.03f, 1.7f, 2.0f})
    {
        const float t = time / 2.0f, t2 = t * t, t3 = t2 * t;
        const glm::vec4 start(0, 0, 0, 1), outTangent(0, 0.5f, 0, 0), end(0, half, 0, half), inTangent(0, -0.25f, 0, 0);
        const glm::vec4 value = glm::normalize(
            (2 * t3 - 3 * t2 + 1) * start + 2.0f * (t3 - 2 * t2 + t) * outTangent + (3 * t2 - 2 * t3) * end +
            2.0f * (t3 - t2) * inTangent
        );
        PoseModel(*model, "Turn", time);
        const glm::quat actual = model->GetComponent<TransformComponent>()->GetRotation();
        assert(std::fabs(glm::dot(actual, glm::quat(value.w, value.x, value.y, value.z))) > 0.999999f);
    }

    // Một bước nhảy viết bằng hai key LINEAR sát nhau hơn khoảng mà AnimationTrack::AddKey gộp lại.
    GlbBuilder jump;
    const int times = jump.AddFloats({0, 1, 1.00001f, 2}, "SCALAR");
    const int moves = jump.AddFloats({0, 0, 0, 1, 0, 0, 5, 0, 0, 5, 0, 0}, "VEC3");
    const auto jumping = ImportGltf(jump.Write(
        std::format(
            R"("nodes":[{{}}],"animations":[{{"name":"jump","samplers":[{{"input":{},"output":{}}}],"channels":[{{"sampler":0,"target":{{"node":0,"path":"translation"}}}}]}}])",
            times,
            moves
        )
    ));
    const Node* jumper = Model::ModelNodeBuilder::Build(*jumping, *root, "jumper");
    for (const auto& [time, x] :
         {std::pair(0.5f, 0.5f), std::pair(0.99f, 0.99f), std::pair(1.001f, 5.0f), std::pair(1.5f, 5.0f)})
    {
        PoseModel(*jumper, "jump", time);
        assert(FloatEqual(jumper->GetComponent<TransformComponent>()->GetPosition().x, x, 1e-3f));
    }
    ECS::Shutdown();
    std::cout << "  -> glTF animations PASS!\n";
}

// Track tìm node theo tên, còn glTF thì theo chỉ số: những tên mà ModelNodeBuilder tự thêm vào cũng có thể trùng.
void TestGltfImportAnimationNames()
{
    std::cout << "[RUN] Importing glTF animations of nodes with the same name...\n";
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const int times = file.AddFloats({0, 1}, "SCALAR");
    const int moves = file.AddFloats({0, 0, 0, 0, 0, 5}, "VEC3");
    const auto channel = [&](int node) {
        return std::format(
            R"({{"samplers":[{{"input":{},"output":{}}}],"channels":[{{"sampler":0,"target":{{"node":{},"path":"translation"}}}}]}})",
            times,
            moves,
            node
        );
    };
    const std::string primitive = std::format(R"({{"attributes":{{"POSITION":{}}}}})", positions);
    const auto scene = ImportGltf(file.Write(
        std::format(
            R"("meshes":[{{"name":"part","primitives":[{0},{0}]}}],"nodes":[{{"mesh":0,"children":[1,2]}},{{"name":"part-0"}},{{"name":"part-0"}}],"animations":[{1},{2},{1}])",
            primitive,
            channel(1),
            channel(2)
        )
    ));
    assert(scene && scene->Warnings.empty());
    const Unique<Node> root = Node::Create("Scene");
    const Node* model = Model::ModelNodeBuilder::Build(*scene, *root, "model");
    assert(model->GetChildCount() == 4); // hai mesh "part-0", "part-1", rồi hai node của file
    const auto& states = model->GetComponent<AnimatorComponent>()->GetController()->GetStates();
    assert(states.size() == 3 && states[0].Name != states[1].Name && states[0].Name != states[2].Name);
    for (const size_t moved : {0u, 1u})
    {
        PoseModel(*model, states[moved].Clip->GetName(), 1.0f);
        assert(Vec3Equal(model->GetChild(2 + moved)->GetComponent<TransformComponent>()->GetPosition(), {0, 0, 5}));
        for (size_t i = 0; i < 2; ++i)
            assert(Vec3Equal(model->GetChild(i)->GetComponent<TransformComponent>()->GetPosition(), glm::vec3(0)));
    }
    ECS::Shutdown();
    std::cout << "  -> glTF animations of nodes with the same name PASS!\n";
}

// Phần không đọc được thì báo và bỏ, model vẫn mở; chỉ số sai thì từ chối cả file như ở mọi phần khác.
void TestGltfImportAnimationProblems()
{
    std::cout << "[RUN] Importing glTF animations that can't be read...\n";
    GlbBuilder file;
    const int times = file.AddFloats({0, 1}, "SCALAR");
    const int moves = file.AddFloats({0, 0, 0, 0, 0, 5}, "VEC3");
    const int backwards = file.AddFloats({1, 0}, "SCALAR"), negative = file.AddFloats({-1, 0}, "SCALAR"),
              noNumber = file.AddFloats({0, NAN}, "SCALAR");
    const int endless = file.AddFloats({0, 0, 0, 0, INFINITY, 5}, "VEC3");
    const int turns = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 0}, "VEC4");
    const auto import = [&](int input,
                            int output,
                            const std::string& target,
                            const std::string& sampler = "",
                            size_t maxEntities = 1000) {
        return ImportGltf(
            file.Write(
                std::format(
                    R"("nodes":[{{}},{{}}],"scenes":[{{"nodes":[0]}}],"animations":[{{"name":"walk","samplers":[{{"input":{},"output":{}{}}}],"channels":[{{"sampler":0,"target":{{{}}}}}]}}])",
                    input,
                    output,
                    sampler,
                    target
                )
            ),
            nullptr,
            {},
            maxEntities
        );
    };
    const auto countStates = [](const Model::ImportedScene& scene) {
        const Unique<Node> root = Node::Create("Scene");
        const auto* animator = Model::ModelNodeBuilder::Build(scene, *root, "model")->GetComponent<AnimatorComponent>();
        return animator ? animator->GetController()->GetStates().size() : 0;
    };
    const std::string move = R"("node":0,"path":"translation")";
    const auto good = import(times, moves, move);
    assert(good && good->Warnings.empty() && countStates(*good) == 1);
    const auto isSkipped = [&](const std::unique_ptr<Model::ImportedScene>& scene) {
        return scene && HasWarning(*scene, "walk") && countStates(*scene) == 0;
    };
    assert(isSkipped(import(times, moves, R"("node":0,"path":"weights")")));
    assert(isSkipped(
        import(times, moves, R"("path":"pointer","extensions":{"KHR_animation_pointer":{"pointer":"/materials/0"}})")
    ));
    assert(isSkipped(import(times, moves, R"("node":1,"path":"translation")"))); // node 1 không thuộc scene
    for (const int input : {backwards, negative, noNumber, moves}) assert(isSkipped(import(input, moves, move)));
    assert(isSkipped(import(times, endless, move)) && isSkipped(import(times, times, move)));
    assert(
        isSkipped(import(times, turns, move)) &&
        isSkipped(import(times, moves, move, R"(,"interpolation":"CUBICSPLINE")"))
    );                                                                         // thiếu tiếp tuyến
    const auto turned = import(times, turns, R"("node":0,"path":"rotation")"); // quaternion dài 0
    assert(turned && countStates(*turned) == 1);

    assert(
        !import(99, moves, move) && !import(times, 99, move) &&
        !import(times, moves, R"("node":9,"path":"translation")")
    );
    assert(!import(times, moves, move, R"(,"interpolation":"SMOOTH")"));

    const std::string animated = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf/animation.gltf").string();
    const auto flattened = Model::GltfSceneImporter(nullptr).ImportScene(animated.c_str(), 2);
    assert(
        flattened && flattened->Flattened && HasWarning(*flattened, "2 animation(s)") && countStates(*flattened) == 0
    );
    ECS::Shutdown();
    std::cout << "  -> glTF animations that can't be read PASS!\n";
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

void TestGltfImportTextures() {
    std::cout << "[RUN] Importing glTF textures...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    const auto materialOf = [](const Model::ImportedScene& scene, const std::string& name) {
        for (const auto& node : scene.Nodes) if (node.Name == name) return node.Meshes.at(0).Material;
        assert(false && "node not found");
        return Model::ImportedMaterial();
    };
    {
        ConfiguredResources resources;
        const auto scene = Model::GltfSceneImporter(&resources).ImportScene((assets / "features/gltf/texture_wrap.gltf").string().c_str(), 1000);
        assert(scene && resources.Created.size() == 6 && scene->Textures.size() == 6 && scene->Warnings.empty());
        const auto samplerOf = [&](const std::string& name) {
            const CoreEngine::ITexture* texture = materialOf(*scene, name).BaseColorTexture;
            for (const auto& known : scene->Textures)
                if (known.Texture == texture) return known;
            assert(false && "texture not recorded");
            return Model::ImportedTexture();
        };
        assert(samplerOf("file_clamp_s").Sampler.WrapSMethod == WrapMethod::ClampToEdge && !samplerOf("file_clamp_s").EmbeddedBytes);
        assert(samplerOf("embedded_mirror_t").Sampler.WrapTMethod == WrapMethod::MirroedRepeat);
        assert(samplerOf("embedded_mirror_t").EmbeddedBytes && (*samplerOf("embedded_mirror_t").EmbeddedBytes)[1] == 'P');
    }

    // Một tam giác với các khoá material, textures, samplers, images cho trước, đặt cạnh texture.png.
    const auto root = WriteModelFiles("ip_gltf_textures", {});
    std::filesystem::copy_file(assets / "features/textures/texture.png", root / "texture.png");
    GlbBuilder file;
    const int positions = file.AddFloats({ 0, 0, 0, 1, 0, 0, 0, 1, 0 }, "VEC3");
    const std::string mesh = std::format(R"("nodes":[{{"name":"model","mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":{}}},"material":0}}]}}],)", positions);
    const std::string baseColor = R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],"textures":[{"source":0,"sampler":0}],)";
    const auto load = [&](const std::string& members, ConfiguredResources& resources) { return ImportGltf(file.Write(mesh + members), &resources, root); };
    {
        ConfiguredResources resources;
        const auto scene = load(baseColor + R"("samplers":[{"minFilter":9728,"magFilter":9728}],"images":[{"uri":"texture.png"}])", resources);
        assert(scene && scene->Textures.size() == 1 && resources.externalCount == 1 && resources.embeddedCount == 0);
        const auto& applied = resources.Created[0]->Applied;
        assert(applied.MinFilter == MinFilterMethod::Nearest && applied.MagFilter == MagFilterMethod::Nearest && applied.WrapSMethod == WrapMethod::Repeat);
        assert(scene->Textures[0].Sampler.MinFilter == MinFilterMethod::Nearest && !scene->Textures[0].EmbeddedBytes);
    }
    {
        // Sampler nêu đúng các giá trị mặc định: dùng chung texture với Editor, vốn không nêu sampler.
        ConfiguredResources resources;
        const auto scene = load(baseColor + R"("samplers":[{"minFilter":9987,"magFilter":9729,"wrapS":10497}],"images":[{"uri":"texture.png"}])", resources);
        assert(scene && resources.externalCount == 1 && resources.embeddedCount == 0);
    }
    for (const char* image : { R"({"uri":"missing%20one.png"})", R"({"uri":"data:image/png;base64,***"})", R"({"uri":"data:image/png;base64,"})", R"({})" }) {
        ConfiguredResources resources;
        const auto scene = load(baseColor + R"("samplers":[{}],"images":[)" + image + "]", resources);
        assert(
            scene && scene->CountMeshes() == 1 && !scene->Nodes[0].Meshes[0].Material.BaseColorTexture &&
            scene->Textures.empty() && scene->Warnings.size() == 1
        );
        if (std::string(image).find("missing") != std::string::npos) assert(HasWarning(*scene, "missing one.png"));
    }
    // Đường dẫn mạng không được mở; ảnh cùng tên cạnh model được dùng thay.
    for (const char* uri : { "//host/share/texture.png", "\\\\\\\\host\\\\share\\\\texture.png", "http://host/texture.png", "file:///C:/art/texture.png", "../elsewhere/texture.png" }) {
        ConfiguredResources resources;
        const auto scene = load(baseColor + R"("samplers":[{}],"images":[{"uri":")" + uri + "\"}]", resources);
        assert(
            scene && scene->Nodes[0].Meshes[0].Material.BaseColorTexture &&
            std::filesystem::path(scene->Textures.at(0).Source).parent_path() == root
        );
    }
    {
        ConfiguredResources resources;
        const std::string textures = R"("textures":[{"source":0}],"images":[{"uri":"texture.png"}])";
        const auto gloss = load(R"("materials":[{"extensions":{"KHR_materials_pbrSpecularGlossiness":{"diffuseFactor":[1,0.5,0,0.25],"diffuseTexture":{"index":0},"specularGlossinessTexture":{"index":0}}}}],)" + textures, resources);
        const Model::ImportedMaterial& material = gloss->Nodes[0].Meshes[0].Material;
        assert(material.BaseColor == glm::vec4(1, 0.5f, 0, 0.25f) && material.BaseColorTexture);
        assert(std::get<Model::ImportedPhong>(material.Shading).SpecularTexture);
        const auto phong = load(R"("materials":[{"normalTexture":{"index":0,"scale":0.5},"extras":{"InputProcessor":{"ambient":[0.1,0.2,0.3],"specular":[0.5,0.5,0.5],"shininess":64,"specularTexture":{"index":0}}}}],)" + textures, resources);
        const Model::ImportedMaterial& own = phong->Nodes[0].Meshes[0].Material;
        const auto& ownPhong = std::get<Model::ImportedPhong>(own.Shading);
        assert(
            Vec3Equal(ownPhong.Ambient, {0.1f, 0.2f, 0.3f}) && Vec3Equal(ownPhong.Specular, glm::vec3(0.5f)) &&
            ownPhong.Shininess == 64 && ownPhong.SpecularTexture
        );
        assert(
            own.NormalTexture && own.NormalScale == 0.5f && own.Sides == Model::FaceSides::Single &&
            !SourceOf(*phong, own.NormalTexture).empty()
        );
        // Bộ UV khác và KHR_texture_transform chưa vẽ được: phải báo.
        const auto moved = load(R"("materials":[{"normalTexture":{"index":0,"texCoord":1},"pbrMetallicRoughness":{"baseColorTexture":{"index":0,"extensions":{"KHR_texture_transform":{"scale":[2,2]}}}}}],)" + textures, resources);
        assert(moved->Warnings.size() == 2 && HasWarning(*moved, "TEXCOORD_1") && HasWarning(*moved, "KHR_texture_transform"));
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> glTF textures PASS!\n";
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

void TestSceneImporterFactorySpec() {
    std::cout << "[RUN] Choosing the importer of a file...\n";
    using Model::SceneImporterFactory;
    using Model::SceneImporterSpec;
    for (const char* file : { "a.gltf", "a.GLB", "D:/m\xC3\xB4/a.glb", "D:\\models.fbx\\a.Gltf", ".hidden.glb" }) assert(SceneImporterFactory::GetSpec(file) == SceneImporterSpec::Gltf);
    for (const char* file : { "a.fbx", "a", "gltf", "", "a.gltf/b", "a.glb.obj", "a.gltf2" }) assert(SceneImporterFactory::GetSpec(file) == SceneImporterSpec::Assimp);
    assert(dynamic_cast<Model::GltfSceneImporter*>(SceneImporterFactory::Create(SceneImporterSpec::Gltf, nullptr).get()));
    assert(dynamic_cast<Model::AssimpSceneImporter*>(SceneImporterFactory::Create(SceneImporterSpec::Assimp, nullptr).get()));
    std::cout << "  -> Importer choice PASS!\n";
}

// Ghi rồi đọc lại phải ra đúng document cũ, ở cả hai dạng file.
void TestGltfWriterRoundTrip() {
    std::cout << "[RUN] Writing glTF documents...\n";
    using Model::GltfWriter;
    GltfDocument document;
    document.Scenes = { { "main", { 0, 2 } } };
    document.Scene = 0;
    document.Nodes.resize(3);
    document.Nodes[0].Name = "\xE1\xBA\xA3nh \"g\xE1\xBB\x97\"\n"; // ảnh "gỗ" và một dấu xuống dòng
    document.Nodes[0].Children = { 1 };
    document.Nodes[0].Translation = { 0.1f, -2.5f, 1e-20f };
    document.Nodes[0].Rotation = glm::quat(0.5f, -0.5f, 0.5f, 0.5f);
    document.Nodes[0].Scale = { 1, -1, 3e10f };
    document.Nodes[0].Mesh = 0;
    document.Nodes[0].CastMeshShadows = false;
    document.Nodes[1].Matrix = glm::translate(glm::mat4(1), { 1, 2, 3 });
    document.Nodes[2].Light = 1;
    document.Nodes[2].Camera = 1;
    document.Nodes[2].IsVisible = false;
    document.Cameras = {
        {"near", Model::GltfCameraType::Perspective, 0.7f, 1.5f, 0, 0, 0.01f, 100.0f, -1.5f, true},
        {"", Model::GltfCameraType::Orthographic, 0, {}, 2, 1.5f, 0, 20.0f, 0, false},
        {"endless", Model::GltfCameraType::Perspective, 1, {}, 0, 0, 0.1f, {}, 0, false},
    };
    document.Nodes[2].CastLightShadows = true;
    GltfPrimitive primitive;
    primitive.Attributes = { { "POSITION", 0 }, { "_CUSTOM", 0 } };
    primitive.Indices = 1;
    primitive.Material = 0;
    primitive.Mode = Model::GltfPrimitiveMode::TriangleStrip;
    document.Meshes = { { "shape", { primitive, GltfPrimitive{ { { "POSITION", 0 } } } } } };
    document.Buffers = { { "data:application/octet-stream;base64,AAECAwQFBgcICQoLAQI=", 14, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 1, 2 } } };
    document.BufferViews = { { 0, 0, 12, 12, 34962 }, { 0, 12, 2, 0, 0 } };
    document.Accessors.resize(2);
    document.Accessors[0].BufferView = 0;
    document.Accessors[0].Count = 1;
    document.Accessors[0].Type = GltfAccessorType::Vec3;
    document.Accessors[0].Min = { static_cast<double>(0.1f), -1, 0 };
    document.Accessors[0].Max = { 1e30, 2, 0 };
    document.Accessors[1].BufferView = 1;
    document.Accessors[1].ByteOffset = 1;
    document.Accessors[1].Count = 1;
    document.Accessors[1].ComponentType = GltfComponentType::UnsignedByte;
    document.Accessors[1].Normalized = true;

    document.Materials.resize(2);
    GltfMaterial& material = document.Materials[0];
    material.Name = "all";
    material.HasMetallicRoughness = true;
    material.BaseColorFactor = { 0.1f, 0.2f, 0.3f, 0.4f };
    material.MetallicFactor = 0.0f;
    material.RoughnessFactor = 0.25f;
    material.BaseColorTexture = { 0, 1, 1.0f, Model::GltfTextureTransform{ { 0.5f, 0.25f }, 1.5f, { 2, 3 }, 0 } };
    material.MetallicRoughnessTexture.Index = 1;
    material.NormalTexture = { 1, 0, 0.5f, {} };
    material.OcclusionTexture = { 0, 0, 0.75f, {} };
    material.EmissiveTexture.Index = 0;
    material.EmissiveFactor = { 1, 0.5f, 0 };
    material.Alpha = Model::GltfAlphaMode::Mask;
    material.AlphaCutoff = 0.3f;
    material.DoubleSided = true;
    material.SpecularGlossiness = { { 1, 0, 0, 0.5f }, { 0.5f, 0.5f, 0.5f }, 0.125f, { 0 }, { 1 } };
    material.Phong = { { 0.1f, 0.2f, 0.3f }, { 1, 1, 1 }, 64.0f, { 1 } };
    document.Textures = { { 0, 0 }, { -1, 1 } };
    document.Samplers = { { 9728, 9986, 33071, 33648 } };
    document.Images = { { "wood", "wood%201.png", "", -1 }, { "", "", "image/png", 1 } };
    document.Lights.resize(2);
    document.Lights[0].Name = "sun";
    document.Lights[0].Intensity = 0.8f;
    document.Lights[1] = { "lamp", Model::GltfLightType::Spot, { 1, 0.96f, 0.9f }, 5.0f, 12.5f, 0.1f, 0.2f };
    document.Animations.resize(2);
    document.Animations[0] = {
        "all",
        Model::GltfAnimationWrap::PingPong,
        {{1, 0, Model::GltfAnimationPath::Rotation}, {0, 2, Model::GltfAnimationPath::Weights}},
        {{0, 1, Model::GltfInterpolation::Step}, {1, 0, Model::GltfInterpolation::CubicSpline}}};
    document.Animations[1] = {"", Model::GltfAnimationWrap::Loop, {{0, 1, Model::GltfAnimationPath::Scale}}, {{0, 0}}};
    document.ExtensionsUsed = {
        "KHR_lights_punctual", "KHR_materials_pbrSpecularGlossiness", "KHR_node_visibility", "KHR_texture_transform"};

    const std::string json = GltfWriter::WriteJson(document);
    assert(GltfReader::Read(AsBytes(json), {}) == document);
    assert(json.find("\"translation\": [0.1, -2.5, 1e-20]") != std::string::npos); // dạng ngắn nhất đọc lại đúng
    assert(json.find('\n') != std::string::npos);

    const std::vector<unsigned char> glb = GltfWriter::WriteGlb(document);
    GltfDocument embedded = document;
    embedded.Buffers[0].Uri.clear(); // dữ liệu nằm trong chunk BIN
    assert(GltfReader::Read(glb, {}) == embedded);
    const auto word = [&](size_t offset) { return glb[offset] | glb[offset + 1] << 8 | glb[offset + 2] << 16 | glb[offset + 3] << 24; };
    assert(glb.size() % 4 == 0 && word(4) == 2 && static_cast<size_t>(word(8)) == glb.size());
    const size_t jsonLength = static_cast<size_t>(word(12)), binary = 20 + jsonLength;
    assert(jsonLength % 4 == 0 && word(binary) == 16 && word(binary + 4) == 0x004E4942);
    assert(glb[glb.size() - 1] == 0 && glb[glb.size() - 2] == 0 && glb[glb.size() - 3] == 2); // BIN đệm bằng 0
    // Chunk JSON đệm bằng dấu cách: tên dài thêm từng ký tự thì đi qua mọi phần dư.
    for (int i = 0; i < 4; ++i) {
        embedded.Nodes[1].Name += 'x';
        const std::vector<unsigned char> bytes = GltfWriter::WriteGlb(embedded);
        const size_t length = bytes[12] | bytes[13] << 8;
        const size_t end = std::string(bytes.begin() + 20, bytes.begin() + 20 + static_cast<std::ptrdiff_t>(length)).find_last_of('}');
        for (size_t k = end + 1; k < length; ++k) assert(bytes[20 + k] == ' ');
        assert(length % 4 == 0 && GltfReader::Read(bytes, {}) == embedded);
    }

    // Đặc tả cấm mảng rỗng, và giá trị mặc định không cần ghi.
    GltfDocument small;
    small.Nodes.resize(1);
    small.Scenes = { { "", { 0 } } };
    small.Scene = 0;
    const std::string smallJson = GltfWriter::WriteJson(small);
    for (const char* key : { "materials", "meshes", "buffers", "extensionsUsed", "translation", "children", "name" }) assert(smallJson.find(key) == std::string::npos);
    assert(GltfReader::Read(AsBytes(smallJson), {}) == small && GltfReader::Read(GltfWriter::WriteGlb(small), {}) == small);
    // Tên không phải UTF-8 (FBX cũ) không được làm file thành thứ không đọc lại được.
    small.Nodes[0].Name = "a\xFFz\xE1\xBA";
    assert(GltfReader::Read(AsBytes(GltfWriter::WriteJson(small)), {}).Nodes[0].Name == "a\xEF\xBF\xBDz\xEF\xBF\xBD\xEF\xBF\xBD");
    std::cout << "  -> glTF writer PASS!\n";
}

// Resource manager nhận ảnh bất kỳ.
class ExportResources : public ConfiguredResources {
public:
    CoreEngine::ITexture* CreateTexture(
        const std::string& path,
        CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& sampler = {}
    ) override
    {
        return FromFile(path, colorSpace, sampler);
    }
    CoreEngine::ITexture* CreateTextureFromMemory(
        const unsigned char*,
        unsigned int,
        CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& sampler = {}
    ) override
    {
        return Add(colorSpace, sampler);
    }
};

std::string ToUtf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return { text.begin(), text.end() };
}

// Byte của ảnh mà texture này được tạo từ đó.
std::string ImageBytesOf(const Model::ImportedScene& scene, const CoreEngine::ITexture* texture) {
    for (const Model::ImportedTexture& known : scene.Textures) {
        if (known.Texture != texture) continue;
        if (known.EmbeddedBytes) return { known.EmbeddedBytes->begin(), known.EmbeddedBytes->end() };
        return ReadFileBytes(std::filesystem::path(std::u8string(known.Source.begin(), known.Source.end())));
    }
    assert(false && "texture not recorded");
    return {};
}

void AssertSameTexture(const Model::ImportedScene& before, const CoreEngine::ITexture* a, const Model::ImportedScene& after, const CoreEngine::ITexture* b) {
    assert((a == nullptr) == (b == nullptr));
    if (!a) return;
    assert(ImageBytesOf(before, a) == ImageBytesOf(after, b));
    const auto sampler = [](const CoreEngine::ITexture* texture) { return static_cast<const ConfiguredTexture*>(texture)->Applied; };
    const auto x = sampler(a), y = sampler(b);
    assert(x.WrapSMethod == y.WrapSMethod && x.WrapTMethod == y.WrapTMethod && x.MinFilter == y.MinFilter && x.MagFilter == y.MagFilter);
}

void AssertSameScene(const Model::ImportedScene& before, const Model::ImportedScene& after) {
    assert(before.Nodes.size() == after.Nodes.size());
    for (size_t n = 0; n < before.Nodes.size(); ++n) {
        const Model::ImportedNode &a = before.Nodes[n], &b = after.Nodes[n];
        assert(a.Name == b.Name && a.Parent == b.Parent && a.Meshes.size() == b.Meshes.size() && a.Lights.size() == b.Lights.size());
        assert(Vec3Equal(a.Position, b.Position, 1e-6f) && Vec3Equal(a.Scale, b.Scale, 1e-6f) && std::fabs(glm::dot(a.Rotation, b.Rotation)) > 1 - 1e-6f);
        for (size_t m = 0; m < a.Meshes.size(); ++m) {
            const MeshData &x = a.Meshes[m].Data, &y = b.Meshes[m].Data;
            assert(a.Meshes.size() > 1 || a.Meshes[m].Name == b.Meshes[m].Name);
            assert(x.Positions == y.Positions && x.Indices == y.Indices && a.Meshes[m].HasVertexColors == b.Meshes[m].HasVertexColors && a.Meshes[m].CastShadows == b.Meshes[m].CastShadows);
            assert(x.Normals.size() == y.Normals.size() && x.Tangents.size() == y.Tangents.size() && x.TextureCoordinates.size() == y.TextureCoordinates.size() && x.Colors.size() == y.Colors.size());
            for (size_t i = 0; i < x.Normals.size(); ++i) assert(Vec3Equal(glm::normalize(x.Normals[i]), y.Normals[i], 1e-6f));
            for (size_t i = 0; i < x.Tangents.size(); ++i) assert(Vec3Equal(glm::normalize(glm::vec3(x.Tangents[i])), glm::vec3(y.Tangents[i]), 1e-6f) && x.Tangents[i].w == y.Tangents[i].w);
            for (size_t i = 0; i < x.TextureCoordinates.size(); ++i) assert(Vec3Equal(glm::vec3(x.TextureCoordinates[i], 0), glm::vec3(y.TextureCoordinates[i], 0), 1e-6f * std::max(1.0f, glm::length(x.TextureCoordinates[i]))));
            for (size_t i = 0; i < x.Colors.size(); ++i) assert(x.Colors[i].Red == y.Colors[i].Red && x.Colors[i].Green == y.Colors[i].Green && x.Colors[i].Blue == y.Colors[i].Blue && x.Colors[i].Alpha == y.Colors[i].Alpha);
            const Model::ImportedMaterial &p = a.Meshes[m].Material, &q = b.Meshes[m].Material;
            assert(p.BaseColor == q.BaseColor && p.Alpha == q.Alpha && (p.Alpha != Model::AlphaMode::Mask || p.AlphaCutoff == q.AlphaCutoff));
            assert(p.Shading.index() == q.Shading.index());
            if (const auto* phong = std::get_if<Model::ImportedPhong>(&p.Shading))
            {
                const auto& other = std::get<Model::ImportedPhong>(q.Shading);
                assert(
                    phong->Ambient == other.Ambient && phong->Specular == other.Specular &&
                    phong->Shininess == other.Shininess
                );
                AssertSameTexture(before, phong->SpecularTexture, after, other.SpecularTexture);
            }
            else
            {
                const auto &x = std::get<Model::ImportedPbr>(p.Shading), &y = std::get<Model::ImportedPbr>(q.Shading);
                assert(x.Metallic == y.Metallic && x.Roughness == y.Roughness);
            }
            assert((!p.NormalTexture || p.NormalScale == q.NormalScale));
            assert(q.Sides == (p.Sides == Model::FaceSides::Single ? Model::FaceSides::Single : Model::FaceSides::Double)); // glTF chỉ có có/không
            AssertSameTexture(before, p.BaseColorTexture, after, q.BaseColorTexture);
            AssertSameTexture(before, p.NormalTexture, after, q.NormalTexture);
        }
        for (size_t l = 0; l < a.Lights.size(); ++l) {
            const Model::ImportedLight &x = a.Lights[l], &y = b.Lights[l];
            assert(x.Name == y.Name && x.Type == y.Type && x.Color == y.Color && x.Intensity == y.Intensity && x.Range == y.Range && x.CastShadows == y.CastShadows);
            assert(x.Type != Model::LightType::Spot || (x.InnerConeAngle == y.InnerConeAngle && x.OuterConeAngle == y.OuterConeAngle));
            assert(Vec3Equal(x.Position, y.Position, 1e-6f) && (x.Type == Model::LightType::Point || Vec3Equal(x.Direction, y.Direction, 1e-6f)));
        }
    }
}

void TestGltfExportRoundTrip() {
    std::cout << "[RUN] Exporting models and opening them again...\n";
    const std::filesystem::path assets = TEST_ASSET_DIR;
    const auto root = WriteModelFiles("ip_gltf_export", {});
    for (const char* name : { "features/gltf/alpha_modes.gltf", "features/gltf/alpha_modes_mask.gltf", "features/gltf/double_sided.gltf", "features/gltf/lights.gltf",
             "features/gltf/normal_map.gltf", "features/gltf/texture_wrap.gltf", "models/glb/TestCharacter.glb", "models/fbx/Wolf_One_fbx7.4_binary.fbx" }) {
        ExportResources resources;
        const auto scene = FileSceneImporter(&resources).ImportScene((assets / name).string().c_str(), 1000);
        assert(scene && !scene->Nodes.empty());
        for (auto& node : scene->Nodes) { // đèn của FBX lệch hướng với node nên thành node con khi xuất, xem GltfExportValues
            if (std::string(name).ends_with(".fbx")) node.Lights.clear();
        }
        for (const char* extension : { ".gltf", ".glb" }) {
            const std::filesystem::path file = root / (std::filesystem::path(name).stem().string() + extension);
            assert(Model::GltfSceneExporter().ExportScene(*scene, file.string().c_str()));
            const auto again = FileSceneImporter(&resources).ImportScene(file.string().c_str(), 1000);
            assert(again && again->Warnings.empty());
            AssertSameScene(*scene, *again);
        }
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> glTF round trip PASS!\n";
}

// Cảnh có một node mang một tam giác.
Model::ImportedScene MakeTriangleScene() {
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

void TestGltfExportValues() {
    std::cout << "[RUN] Checking the values an exported glTF holds...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = (root / "scene.gltf").string();
    const auto exportScene = [&](const Model::ImportedScene& scene) {
        assert(Model::GltfSceneExporter().ExportScene(scene, file.c_str()));
        return GltfReader::ReadFile(root / "scene.gltf");
    };
    {
        Model::ImportedScene scene = MakeTriangleScene();
        const GltfDocument plain = exportScene(scene);
        assert(
            plain.Materials[0].Phong == Model::GltfPhongExtras() && plain.Materials[0].DoubleSided &&
            plain.Materials[0].MetallicFactor == 0
        );
        assert(plain.Accessors[0].Min == (std::vector<double>{ -1, 0, 0 }) && plain.Accessors[0].Max == (std::vector<double>{ 1, 2, static_cast<double>(0.1f) }));
        const int normals = plain.Meshes[0].Primitives[0].Attributes.at("NORMAL"), indices = plain.Meshes[0].Primitives[0].Indices;
        assert(GltfAccessorReader(plain).ReadFloats(normals, GltfAccessorType::Vec3) == (std::vector<float>{ 0, 0, 1, 0, 0, 1, 0, 0, 1 }));
        assert(plain.Accessors[static_cast<size_t>(indices)].ComponentType == GltfComponentType::UnsignedShort);

        auto& material = std::get<Model::ImportedPhong>(scene.Nodes[0].Meshes[0].Material.Shading);
        material.Specular = glm::vec3(0.5f);
        material.Shininess = 64;
        material.Ambient = glm::vec3(0.2f);
        const GltfDocument phong = exportScene(scene);
        assert(FloatEqual(phong.Materials[0].RoughnessFactor, std::pow(2.0f / 66.0f, 0.25f), 1e-6f));
        const auto again = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        const auto& read = std::get<Model::ImportedPhong>(again->Nodes[0].Meshes[0].Material.Shading);
        assert(read.Specular == material.Specular && read.Shininess == 64 && read.Ambient == material.Ambient);

        // 65535 đỉnh: 65535 là chỉ số "bắt đầu lại" nên không được dùng, chỉ số lớn nhất 65534 vẫn vừa 16 bit.
        MeshData& data = scene.Nodes[0].Meshes[0].Data;
        data.Normals.clear();
        data.TextureCoordinates.clear();
        for (const size_t count : { size_t{ 65535 }, size_t{ 65536 } }) {
            data.Positions.resize(count);
            const GltfDocument large = exportScene(scene);
            assert(large.Accessors[static_cast<size_t>(large.Meshes[0].Primitives[0].Indices)].ComponentType == (count == 65535 ? GltfComponentType::UnsignedShort : GltfComponentType::UnsignedInt));
        }
    }
    {
        Model::ImportedScene scene;
        Model::ImportedNode& node = scene.Nodes.emplace_back();
        node.Name = "lamps";
        node.Rotation = glm::angleAxis(0.5f, glm::vec3(0, 1, 0));
        Model::ImportedLight& spot = node.Lights.emplace_back();
        spot.Name = "spot";
        spot.Type = Model::LightType::Spot;
        spot.Position = { 1, 2, 3 };
        spot.Direction = { 0, -1, 0 };
        spot.Color = { 4, 2, 0 }; // Assimp gộp cường độ vào màu
        spot.Range = 1000;        // của engine: không giới hạn
        spot.InnerConeAngle = spot.OuterConeAngle = 0.5f;
        Model::ImportedLight& wide = node.Lights.emplace_back(spot);
        wide.Name = "wide";
        wide.Range = 20;
        wide.InnerConeAngle = -1;
        wide.OuterConeAngle = 3;
        const GltfDocument document = exportScene(scene);
        assert(document.Nodes.size() == 3 && document.Nodes[0].Light == -1 && document.Lights.size() == 2 && document.Buffers.empty());
        assert(!document.Lights[0].Range && document.Lights[0].Color == glm::vec3(1, 0.5f, 0) && document.Lights[0].Intensity == 4);
        assert(document.Lights[0].InnerConeAngle < document.Lights[0].OuterConeAngle && document.Lights[0].OuterConeAngle == 0.5f);
        assert(document.Lights[1].Range == 20.0f && document.Lights[1].InnerConeAngle == 0);
        assert(static_cast<double>(document.Lights[1].OuterConeAngle) <= 1.5707963267948966 && document.Lights[1].OuterConeAngle > 1.57f);
        const auto again = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        const Model::ImportedNode& lamp = again->Nodes.at(1);
        assert(lamp.Name == "spot" && lamp.Parent == 0 && Vec3Equal(lamp.Position, { 1, 2, 3 }) && Vec3Equal(lamp.Rotation * glm::vec3(0, 0, -1), { 0, -1, 0 }, 1e-6f));
    }
    // Hai vật dùng cùng vật liệu thì file chỉ có một vật liệu.
    {
        Model::ImportedScene scene = MakeTriangleScene();
        scene.Nodes.push_back(scene.Nodes[0]);
        assert(exportScene(scene).Materials.size() == 1);
        scene.Nodes[1].Meshes[0].Material.BaseColor = { 1.5f, -1, 0, 1 };
        const GltfDocument document = exportScene(scene);
        assert(document.Materials.size() == 2 && document.Materials[1].BaseColorFactor == glm::vec4(1, 0, 0, 1) && document.Scenes[0].Nodes == (std::vector<int>{ 0, 1 }));
    }
    std::filesystem::remove_all(root);

    // Số không hữu hạn ở bất cứ đâu: không ghi gì.
    const auto empty = WriteModelFiles("ip_gltf_export", {});
    const float nan = std::numeric_limits<float>::quiet_NaN(), infinity = std::numeric_limits<float>::infinity();
    const std::vector<std::function<void(Model::ImportedNode&)>> breaks{
        [&](Model::ImportedNode& node) { node.Meshes[0].Data.Positions[1].y = nan; },
        [&](Model::ImportedNode& node) { node.Meshes[0].Data.Normals[2].x = infinity; },
        [&](Model::ImportedNode& node) { node.Meshes[0].Data.TextureCoordinates[0].x = nan; },
        [&](Model::ImportedNode& node) { node.Meshes[0].Data.Indices[0] = 3; },
        [&](Model::ImportedNode& node) { node.Meshes[0].Material.BaseColor.g = nan; },
        [&](Model::ImportedNode& node) {
            std::get<Model::ImportedPhong>(node.Meshes[0].Material.Shading).Shininess = infinity;
        },
        [&](Model::ImportedNode& node) { node.Position.x = infinity; },
        [&](Model::ImportedNode& node) { node.Rotation = glm::quat(0, 0, 0, 0); },
        [&](Model::ImportedNode& node) { node.Lights.emplace_back().Intensity = nan; },
        [&](Model::ImportedNode& node) { node.Parent = 0; }, // cha của chính nó
        [&](Model::ImportedNode& node) { node.Parent = 5; },
    };
    for (const auto& breakNode : breaks) {
        Model::ImportedScene scene = MakeTriangleScene();
        breakNode(scene.Nodes[0]);
        assert(!Model::GltfSceneExporter().ExportScene(scene, (empty / "broken.gltf").string().c_str()));
        assert(!Model::GltfSceneExporter().ExportScene(scene, (empty / "broken.glb").string().c_str()));
        assert(std::filesystem::is_empty(empty));
    }
    std::filesystem::remove_all(empty);
    std::cout << "  -> Exported glTF values PASS!\n";
}

// Dữ liệu dùng chung chỉ được ghi một lần, và mỗi node vẫn đọc lại đúng dữ liệu của nó.
void TestGltfExportSharedData()
{
    std::cout << "[RUN] Exporting data that several nodes share...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = (root / "scene.gltf").string();
    const auto exportScene = [&](const Model::ImportedScene& scene) {
        assert(Model::GltfSceneExporter().ExportScene(scene, file.c_str()));
        return GltfReader::ReadFile(root / "scene.gltf");
    };
    const auto attribute = [](const GltfDocument& document, size_t node, const char* name) {
        const int mesh = document.Nodes[node].Mesh;
        return document.Meshes[static_cast<size_t>(mesh)].Primitives[0].Attributes.at(name);
    };
    const GltfDocument single = exportScene(MakeTriangleScene());

    // Cùng hình học, khác vật liệu: hai mesh, một bộ accessor.
    Model::ImportedScene scene = MakeTriangleScene();
    scene.Nodes.push_back(scene.Nodes[0]);
    scene.Nodes[1].Name = "red";
    scene.Nodes[1].Parent = 0; // nhiều node gốc thì importer thêm node ROOT
    scene.Nodes[1].Meshes[0].Material.BaseColor = {1, 0, 0, 1};
    const GltfDocument recolored = exportScene(scene);
    assert(recolored.Meshes.size() == 2 && recolored.Materials.size() == 2);
    assert(recolored.Accessors == single.Accessors && recolored.BufferViews == single.BufferViews);
    assert(recolored.Buffers[0].Data == single.Buffers[0].Data);

    // Cùng cả vật liệu: một mesh. Tên node và việc đổ bóng là của từng node.
    scene.Nodes[1].Meshes[0].Material = scene.Nodes[0].Meshes[0].Material;
    scene.Nodes[1].Meshes[0].CastShadows = false;
    const GltfDocument repeated = exportScene(scene);
    assert(repeated.Meshes == single.Meshes && repeated.Nodes[0].Mesh == 0 && repeated.Nodes[1].Mesh == 0);
    const auto again = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(again && again->Nodes.size() == 2 && again->Nodes[1].Name == "red");
    assert(again->Nodes[0].Meshes[0].CastShadows && !again->Nodes[1].Meshes[0].CastShadows);
    for (const Model::ImportedNode& node : again->Nodes)
    {
        assert(node.Meshes[0].Data.Positions == scene.Nodes[0].Meshes[0].Data.Positions);
    }

    // Mesh khác tên thì giữ cả hai tên, dữ liệu vẫn chỉ ghi một lần.
    scene.Nodes[1].Meshes[0].Name = "copy";
    const GltfDocument renamed = exportScene(scene);
    assert(renamed.Meshes.size() == 2 && renamed.Meshes[0].Name == "shape" && renamed.Meshes[1].Name == "copy");
    assert(renamed.Meshes[0].Primitives == renamed.Meshes[1].Primitives && renamed.Accessors == single.Accessors);

    // Vật thứ hai khác một đỉnh, vật thứ ba lại giống vật đầu: min và max không được lẫn giữa hai accessor vị trí.
    scene.Nodes.push_back(scene.Nodes[0]);
    scene.Nodes[1].Meshes[0].Data.Positions[1].x = 5;
    const GltfDocument mixed = exportScene(scene);
    const int first = attribute(mixed, 0, "POSITION"), moved = attribute(mixed, 1, "POSITION");
    assert(first != moved && attribute(mixed, 2, "POSITION") == first && mixed.Meshes.size() == 2);
    assert(attribute(mixed, 1, "NORMAL") == attribute(mixed, 0, "NORMAL"));
    assert(mixed.Accessors[static_cast<size_t>(first)] == single.Accessors[static_cast<size_t>(first)]);
    assert(mixed.Accessors[static_cast<size_t>(moved)].Max == (std::vector<double>{5, 2, static_cast<double>(0.1f)}));

    // Vị trí trùng từng byte với normal (như quả cầu bán kính 1) vẫn là hai accessor: chỉ vị trí có min và max.
    scene = MakeTriangleScene();
    MeshData& data = scene.Nodes[0].Meshes[0].Data;
    data.Positions = data.Normals = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const GltfDocument sphere = exportScene(scene);
    const int normals = attribute(sphere, 0, "NORMAL");
    assert(attribute(sphere, 0, "POSITION") != normals && sphere.Accessors[static_cast<size_t>(normals)].Min.empty());

    std::filesystem::remove_all(root);
    std::cout << "  -> Shared glTF data PASS!\n";
}

// Mọi giá trị của một vật liệu PBR, mỗi giá trị khác mặc định và khác nhau.
void AssertPbrMaterial(
    const Node& node,
    const std::function<bool(const CoreEngine::ITexture*, const std::string&, CoreEngine::TextureColorSpace)>& isImage
)
{
    using CoreEngine::TextureColorSpace;
    const auto* component = node.GetComponent<MeshMaterialComponent>();
    const auto* material = component ? component->GetMaterialDataAs<PbrMaterialData>() : nullptr;
    assert(material && !component->GetShader());
    const auto isColor = [](const ColorRGBA& color, const glm::vec4& expected) {
        return glm::vec4(color.Red, color.Green, color.Blue, color.Alpha) == expected;
    };
    assert(isColor(material->BaseColor, {0.5f, 0.25f, 0.125f, 0.75f}));
    assert(material->Metallic == 0.25f && material->Roughness == 0.75f);
    assert(isColor(material->Emissive, {0.5f, 0.25f, 0, 1}) && material->EmissiveStrength == 4);
    assert(material->NormalScale == 0.5f && material->OcclusionStrength == 0.625f);
    assert(material->AlphaCutoff == 0.375f && material->DoubleSided && !material->UseVertexColor);
    assert(isImage(material->BaseColorTexture, "color.png", TextureColorSpace::Srgb));
    assert(isImage(material->EmissiveTexture, "color.png", TextureColorSpace::Srgb));
    assert(isImage(material->MetallicRoughnessTexture, "data.png", TextureColorSpace::Linear));
    assert(isImage(material->OcclusionTexture, "data.png", TextureColorSpace::Linear));
    assert(isImage(material->NormalTexture, "color.png", TextureColorSpace::Linear)); // ảnh màu mang thêm vai trò số đo
}

// Vật liệu metallic-roughness mở thành PBR với mọi hệ số và texture, mỗi ảnh được nạp theo vai trò: màu là sRGB, số đo là
// tuyến tính. Xuất rồi mở lại thì vẫn đủ, và ảnh mang hai vai trò chỉ được ghi một lần.
void TestGltfPbrMaterial()
{
    std::cout << "[RUN] Importing and exporting a metallic-roughness material...\n";
    const std::filesystem::path images = std::filesystem::path(TEST_ASSET_DIR) / "features/textures";
    const auto root = WriteModelFiles("ip_gltf_pbr", {});
    std::filesystem::copy_file(images / "texture.png", root / "color.png");
    std::filesystem::copy_file(images / "normal_tilt.png", root / "data.png");
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const std::string bytes = file.Write(
        std::format(
            R"("nodes":[{{"name":"model","mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":{}}},"material":0}}]}}],)",
            positions
        ) +
        R"("materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,0.125,0.75],"baseColorTexture":{"index":0},)"
        R"("metallicFactor":0.25,"roughnessFactor":0.75,"metallicRoughnessTexture":{"index":1}},)"
        R"("normalTexture":{"index":0,"scale":0.5},"occlusionTexture":{"index":1,"strength":0.625},)"
        R"("emissiveTexture":{"index":0},"emissiveFactor":[0.5,0.25,0],"alphaMode":"MASK","alphaCutoff":0.375,"doubleSided":true,)"
        R"("extensions":{"KHR_materials_emissive_strength":{"emissiveStrength":4}}}],)"
        R"("extensionsUsed":["KHR_materials_emissive_strength"],"extensionsRequired":["KHR_materials_emissive_strength"],)"
        R"("textures":[{"source":0},{"source":1}],"images":[{"uri":"color.png"},{"uri":"data.png"}])"
    );
    const auto build = [](const Model::ImportedScene& scene) {
        Unique<Node> tree = Node::Create("Scene");
        assert(Model::ModelNodeBuilder::Build(scene, *tree));
        return tree;
    };
    const auto check = [&](const Node& tree, const Model::ImportedScene& scene) {
        const Node* node = tree.FindChild("model", true);
        assert(node && scene.Warnings.empty() && scene.Textures.size() == 3); // color.png hai lần
        AssertPbrMaterial(
            *node, [&](const auto* texture, const std::string& name, CoreEngine::TextureColorSpace space) {
                return ImageBytesOf(scene, texture) == ReadFileBytes(root / name) &&
                    static_cast<const ConfiguredTexture*>(texture)->ColorSpace == space;
            }
        );
    };
    {
        ExportResources resources;
        const auto scene = ImportGltf(bytes, &resources, root);
        assert(scene && resources.Created.size() == 3);
        const Unique<Node> tree = build(*scene);
        check(*tree, *scene);

        const Model::ImportedScene read = Model::NodeTreeReader::Read(*tree, [&](CoreEngine::ITexture* wanted) {
            for (const Model::ImportedTexture& known : scene->Textures)
            {
                if (known.Texture == wanted) return known;
            }
            return Model::ImportedTexture();
        });
        assert(read.Warnings.empty() && read.Textures.size() == 3);
        for (const char* name : {"again.gltf", "again.glb"})
        {
            const std::string target = (root / name).string();
            assert(Model::GltfSceneExporter().ExportScene(read, target.c_str()));
            const GltfDocument document = GltfReader::ReadFile(root / name);
            assert(document.Images.size() == 2 && document.Textures.size() == 2 && document.Materials.size() == 1);
            const Model::GltfMaterial& written = document.Materials[0];
            assert(
                !written.Phong && written.EmissiveFactor == glm::vec3(0.5f, 0.25f, 0) && written.EmissiveStrength == 4
            );
            const auto again = Model::GltfSceneImporter(&resources).ImportScene(target.c_str(), 1000);
            assert(again);
            check(*build(*again), *again);
        }
    }
    ECS::Shutdown();
    std::filesystem::remove_all(root);
    std::cout << "  -> PBR material PASS!\n";
}

// Vật liệu nào của file mở thành PBR, và vật liệu nào vẫn là Phong.
void TestGltfImportShadingModel()
{
    std::cout << "[RUN] Choosing between PBR and Phong...\n";
    using Model::ImportedPbr, Model::ImportedPhong;
    const std::filesystem::path images = std::filesystem::path(TEST_ASSET_DIR) / "features/textures";
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const auto import = [&](const std::string& material, ExportResources& resources) {
        const std::string mesh = std::format(
            R"("nodes":[{{"mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":{}}}{}}}]}}],)",
            positions,
            material.empty() ? "" : R"(,"material":0)"
        );
        const auto scene = ImportGltf(
            file.Write(
                mesh + (material.empty() ? "" : "\"materials\":[" + material + "],") +
                R"("textures":[{"source":0}],"images":[{"uri":"texture.png"}])"
            ),
            &resources,
            images
        );
        assert(scene && scene->Warnings.empty());
        return scene->Nodes[0].Meshes[0].Material;
    };
    ExportResources none;

    // Đặc tả: không có vật liệu, hay vật liệu không nêu gì, là kim loại trắng nhám.
    for (const char* material : {"", "{}"})
    {
        const Model::ImportedMaterial read = import(material, none);
        const auto& pbr = std::get<ImportedPbr>(read.Shading);
        assert(read.BaseColor == glm::vec4(1));
        assert(pbr.Metallic == 1 && pbr.Roughness == 1 && pbr.Emissive == glm::vec3(0));
    }

    const std::string gloss =
        R"("extensions":{"KHR_materials_pbrSpecularGlossiness":{"diffuseFactor":[1,0.5,0,1],"diffuseTexture":{"index":0},"specularGlossinessTexture":{"index":0}}})";
    ExportResources glossOnly;
    const Model::ImportedMaterial phong = import("{" + gloss + "}", glossOnly);
    const CoreEngine::ITexture* specular = std::get<ImportedPhong>(phong.Shading).SpecularTexture;
    assert(phong.BaseColor.g == 0.5f);
    assert(phong.BaseColorTexture && specular == phong.BaseColorTexture && glossOnly.Created.size() == 1);
    assert(glossOnly.Created[0]->ColorSpace == CoreEngine::TextureColorSpace::Linear); // Phong tính trên màu đã mã hóa

    // Có cả hai khối: metallic-roughness là khối đầy đủ, khối kia không được nạp.
    ExportResources both;
    const Model::ImportedMaterial pbr =
        import(R"({"pbrMetallicRoughness":{"metallicFactor":0.5},)" + gloss + "}", both);
    assert(std::get<ImportedPbr>(pbr.Shading).Metallic == 0.5f && pbr.BaseColor == glm::vec4(1));
    assert(!pbr.BaseColorTexture && both.Created.empty());

    // extras.InputProcessor là dấu của vật liệu Phong do engine xuất, dù rỗng.
    ExportResources own;
    const Model::ImportedMaterial marked =
        import(R"({"pbrMetallicRoughness":{"baseColorTexture":{"index":0}},"extras":{"InputProcessor":{}}})", own);
    assert(std::holds_alternative<ImportedPhong>(marked.Shading) && marked.BaseColorTexture && own.Created.size() == 1);
    assert(own.Created[0]->ColorSpace == CoreEngine::TextureColorSpace::Linear);
    std::cout << "  -> Shading model PASS!\n";
}

// Vật liệu Phong toàn giá trị mặc định vẫn mở lại thành Phong.
void TestGltfExportDefaultPhong()
{
    std::cout << "[RUN] Exporting a Phong material with the default values...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = (root / "scene.gltf").string();
    {
        const Unique<Node> scene = Node::Create("Scene");
        Node* node = scene->CreateChild("plain");
        node->AddComponent<TransformComponent>();
        node->AddComponent<MeshComponent>(MakeTriangleScene().Nodes[0].Meshes[0].Data);
        node->AddComponent<MeshMaterialComponent>();
        const Model::ImportedScene read = Model::NodeTreeReader::Read(*scene, [](CoreEngine::ITexture*) {
            return Model::ImportedTexture();
        });
        assert(Model::GltfSceneExporter().ExportScene(read, file.c_str()));
        const auto again = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        assert(again);
        const Unique<Node> opened = Node::Create("Again");
        assert(Model::ModelNodeBuilder::Build(*again, *opened));
        const auto* material = opened->FindChild("plain", true)->GetComponent<MeshMaterialComponent>();
        assert(material && material->GetMaterialDataAs<PhongMaterialData>());
    }
    ECS::Shutdown();
    std::filesystem::remove_all(root);
    std::cout << "  -> Default Phong material PASS!\n";
}

// Số của vật liệu PBR mà glTF không ghi được: ngoài khoảng thì về biên, không hữu hạn thì không ghi file.
void TestGltfExportPbrValues()
{
    std::cout << "[RUN] Exporting PBR values glTF has limits for...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    Model::ImportedScene scene = MakeTriangleScene();
    Model::ImportedMaterial& material = scene.Nodes[0].Meshes[0].Material;
    auto& pbr = material.Shading.emplace<Model::ImportedPbr>();
    const auto save = [&] {
        return Model::GltfSceneExporter().ExportScene(scene, (root / "scene.gltf").string().c_str());
    };
    const Model::ImportedMaterial good = material;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<std::function<void()>> breaks{
        [&] { pbr.Metallic = nan; },
        [&] { pbr.Roughness = nan; },
        [&] { pbr.Emissive.g = nan; },
        [&] { pbr.OcclusionStrength = nan; },
        [&] { pbr.EmissiveStrength = nan; },
        [&] {
            pbr.Emissive.r = 10;
            pbr.EmissiveStrength = std::numeric_limits<float>::max();
        },
    };
    for (const auto& breakMaterial : breaks)
    {
        breakMaterial();
        assert(!save() && std::filesystem::is_empty(root));
        material = good;
    }

    material.BaseColor = {2, 0.5f, -1, 1};
    pbr.Metallic = 1.5f;
    pbr.Roughness = -0.5f;
    pbr.Emissive = {0.5f, -1, 0};
    assert(save());
    const Model::GltfMaterial written = GltfReader::ReadFile(root / "scene.gltf").Materials.at(0);
    assert(written.BaseColorFactor == glm::vec4(1, 0.5f, 0, 1));
    assert(written.MetallicFactor == 1 && written.RoughnessFactor == 0);
    assert(written.EmissiveFactor == glm::vec3(0.5f, 0, 0) && written.EmissiveStrength == 1);
    assert(ReadFileBytes(root / "scene.gltf").find("extensions") == std::string::npos);

    // emissiveFactor không được quá 1: phần hơn chuyển sang độ mạnh, tích của hai số giữ nguyên.
    pbr.Emissive = {4, 2, 0};
    pbr.EmissiveStrength = 0.75f;
    assert(save());
    const Model::GltfMaterial bright = GltfReader::ReadFile(root / "scene.gltf").Materials.at(0);
    assert(bright.EmissiveFactor == glm::vec3(1, 0.5f, 0) && bright.EmissiveStrength == 3);
    std::filesystem::remove_all(root);
    std::cout << "  -> PBR values PASS!\n";
}

// Nhiều extension trên một vật liệu nằm chung một khối "extensions": khóa trùng nhau thì trình đọc chỉ thấy một.
void TestGltfMaterialExtensions()
{
    std::cout << "[RUN] Writing several extensions on one material...\n";
    GltfDocument document;
    Model::GltfMaterial& material = document.Materials.emplace_back();
    material.EmissiveFactor = {1, 1, 1};
    material.EmissiveStrength = 2.5f;
    material.SpecularGlossiness.emplace().GlossinessFactor = 0.5f;
    document.ExtensionsUsed = {"KHR_materials_emissive_strength", "KHR_materials_pbrSpecularGlossiness"};
    const std::string json = GltfWriter::WriteJson(document);
    assert(GltfReader::Read(AsBytes(json), {}) == document);
    const size_t first = json.find("\"extensions\"");
    assert(first != std::string::npos && json.find("\"extensions\"", first + 1) == std::string::npos);
    std::cout << "  -> Material extensions PASS!\n";
}

// KHR_materials_unlit: vật liệu PBR không nhận sáng. Các hệ số còn lại chỉ dành cho trình xem không biết extension này, nên
// vẫn phải giữ khi xuất lại.
void TestGltfUnlitMaterial()
{
    std::cout << "[RUN] Importing and exporting an unlit material...\n";
    const auto root = WriteModelFiles("ip_gltf_unlit", {});
    GlbBuilder file;
    const int positions = file.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const auto import = [&](const std::string& material) {
        const std::string mesh = std::format(
            R"("nodes":[{{"name":"model","mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":{}}},"material":0}}]}}],)",
            positions
        );
        auto scene = ImportGltf(file.Write(mesh + "\"materials\":[" + material + "]"));
        assert(scene && scene->Warnings.empty());
        return scene;
    };
    const auto materialOf = [](const Node& tree) {
        const auto* material =
            tree.FindChild("model", true)->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PbrMaterialData>();
        assert(material);
        return *material;
    };
    const std::string factors =
        R"("pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,1,1],"metallicFactor":0,"roughnessFactor":0.875})";
    {
        const auto lit = import("{" + factors + "}");
        const auto unlit = import("{" + factors + R"(,"extensions":{"KHR_materials_unlit":{}}})");
        const Unique<Node> litTree = Node::Create("Lit"), tree = Node::Create("Unlit");
        assert(Model::ModelNodeBuilder::Build(*lit, *litTree) && Model::ModelNodeBuilder::Build(*unlit, *tree));
        assert(!materialOf(*litTree).Unlit && materialOf(*tree).Unlit && materialOf(*tree).BaseColor.Green == 0.25f);

        const Model::ImportedScene read = Model::NodeTreeReader::Read(*tree, [](CoreEngine::ITexture*) {
            return Model::ImportedTexture();
        });
        assert(read.Warnings.empty());
        assert(Model::GltfSceneExporter().ExportScene(read, (root / "unlit.gltf").string().c_str()));
        const GltfDocument document = GltfReader::ReadFile(root / "unlit.gltf");
        assert(document.ExtensionsUsed == std::vector<std::string>{"KHR_materials_unlit"});
        assert(document.ExtensionsRequired.empty()); // trình xem khác vẽ được bằng các hệ số còn lại
        const Model::GltfMaterial& written = document.Materials.at(0);
        assert(written.IsUnlit && written.MetallicFactor == 0 && written.RoughnessFactor == 0.875f);

        const auto again = Model::GltfSceneImporter(nullptr).ImportDocument(document, root, 1000);
        const Unique<Node> reopened = Node::Create("Again");
        assert(Model::ModelNodeBuilder::Build(*again, *reopened));
        assert(materialOf(*reopened).Unlit && materialOf(*reopened).Roughness == 0.875f);
    }
    ECS::Shutdown();
    std::filesystem::remove_all(root);
    std::cout << "  -> Unlit material PASS!\n";
}

void TestGltfExportFiles() {
    std::cout << "[RUN] Checking the files of an exported glTF...\n";
    namespace Fs = std::filesystem;
    const Fs::path texture = Fs::path(TEST_ASSET_DIR) / "features/textures/texture.png";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const Fs::path folder = root / u8"mô hình gỗ";
    Fs::create_directories(folder / "a");
    Fs::create_directories(folder / "b");
    const auto count = [](const Fs::path& directory) { return std::distance(Fs::directory_iterator(directory), Fs::directory_iterator()); };
    ExportResources resources;
    // Cảnh có một tam giác cho mỗi file ảnh.
    const auto withImages = [&](const std::vector<Fs::path>& images) {
        Model::ImportedScene scene;
        for (const Fs::path& image : images) {
            Model::ImportedNode& node = scene.Nodes.emplace_back(MakeTriangleScene().Nodes[0]);
            node.Name = ToUtf8(image.filename());
            CoreEngine::ITexture* loaded = resources.CreateTextureFromMemory(nullptr, 0);
            node.Meshes[0].Material.BaseColorTexture = loaded;
            scene.Textures.push_back({ loaded, ToUtf8(image), nullptr, {} });
        }
        return scene;
    };
    const auto save = [&](const Model::ImportedScene& scene, const Fs::path& file) { return Model::GltfSceneExporter().ExportScene(scene, ToUtf8(file).c_str()); };
    const auto open = [&](const Fs::path& file) { return Model::GltfSceneImporter(&resources).ImportScene(ToUtf8(file).c_str(), 1000); };

    // Tên có dấu và dấu cách, ở thư mục, file và ảnh.
    const Fs::path wood = folder / u8"ảnh gỗ.png", target = folder / u8"cảnh 1.gltf";
    Fs::copy_file(texture, wood);
    assert(save(withImages({ wood }), target));
    assert(Fs::exists(folder / u8"cảnh 1.bin") && ReadFileBytes(folder / u8"cảnh 1_textures" / u8"ảnh gỗ.png") == ReadFileBytes(texture));
    auto scene = open(target);
    assert(scene && scene->Warnings.empty() && scene->Nodes[0].Meshes[0].Material.BaseColorTexture);

    // Xuất đè lên chính file vừa mở: ảnh nguồn cũng là ảnh đích.
    assert(save(*scene, target) && count(folder / u8"cảnh 1_textures") == 1);
    scene = open(target);
    assert(
        scene && ImageBytesOf(*scene, scene->Nodes[0].Meshes[0].Material.BaseColorTexture) == ReadFileBytes(texture)
    );

    // Xuất thất bại: file cũ còn nguyên, không để lại file tạm.
    const std::string oldJson = ReadFileBytes(target), oldData = ReadFileBytes(folder / u8"cảnh 1.bin");
    const auto files = count(folder);
    Model::ImportedScene broken = *scene;
    broken.Nodes[0].Position.x = std::numeric_limits<float>::quiet_NaN();
    assert(!save(broken, target) && !save(withImages({ folder / "missing.png" }), target) && !save(*scene, folder / "no such folder" / "x.glb"));
    Fs::create_directory(folder / "taken.gltf"); // một thư mục đã chiếm tên file đích
    assert(!save(MakeTriangleScene(), folder / "taken.gltf"));
    Fs::remove(folder / "taken.gltf");
    assert(ReadFileBytes(target) == oldJson && ReadFileBytes(folder / u8"cảnh 1.bin") == oldData && count(folder) == files);

    // Hai ảnh khác nhau trùng tên (Windows không phân biệt hoa thường), và một ảnh dùng hai lần.
    std::ofstream(folder / "a/wood.png", std::ios::binary) << ReadFileBytes(texture);
    std::ofstream(folder / "b/Wood.png", std::ios::binary) << ReadFileBytes(texture.parent_path() / "alpha_disc.png");
    const auto twins = withImages({ folder / "a/wood.png", folder / "b/Wood.png", folder / "a/wood.png" });
    assert(save(twins, root / "twins.gltf") && count(root / "twins_textures") == 2);
    assert(save(twins, root / "twins.glb"));
    for (const char* name : { "twins.gltf", "twins.glb" }) {
        const auto again = open(root / name);
        assert(again && again->Nodes.size() == 4); // thêm node gốc
        for (size_t i = 0; i < 3; ++i) {
            assert(
                ImageBytesOf(*again, again->Nodes[i + 1].Meshes[0].Material.BaseColorTexture) ==
                ImageBytesOf(twins, twins.Nodes[i].Meshes[0].Material.BaseColorTexture)
            );
        }
        assert(GltfReader::ReadFile(root / name).Images.size() == 2);
    }

    // Ảnh không phải PNG hay JPEG được đổi sang PNG, giữ nguyên hàng và kênh màu. BMP 2x2, hàng dưới đứng trước, thứ tự BGR.
    const std::vector<unsigned char> bmp{ 'B', 'M', 70, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 1, 0, 24, 0, 0, 0, 0, 0, 16, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        255, 0, 0, 255, 255, 255, 0, 0, 0, 0, 255, 0, 255, 0, 0, 0 }; // dưới: xanh dương, trắng; trên: đỏ, lục
    std::ofstream(folder / "paint.bmp", std::ios::binary).write(reinterpret_cast<const char*>(bmp.data()), static_cast<std::streamsize>(bmp.size()));
    assert(save(withImages({ folder / "paint.bmp" }), root / "paint.gltf"));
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
    assert(!save(withImages({ folder / "text.png" }), root / "text.gltf") && !Fs::exists(root / "text.gltf") && !Fs::exists(root / "text_textures"));

    // Chỉ có đèn: không có file .bin.
    Model::ImportedScene lamp;
    lamp.Nodes.emplace_back().Lights.emplace_back();
    assert(save(lamp, root / "lamp.gltf") && !Fs::exists(root / "lamp.bin") && open(root / "lamp.gltf")->Nodes[0].Lights.size() == 1);
    assert(!save({}, root / "empty.gltf") && !Fs::exists(root / "empty.gltf"));
    assert(!Model::GltfSceneExporter().ExportScene(lamp, "") && !Model::GltfSceneExporter().ExportScene(lamp, nullptr));
    assert(save(lamp, root / "UPPER.GLB") && ReadFileBytes(root / "UPPER.GLB").substr(0, 4) == "glTF");
    Fs::remove_all(root);
    std::cout << "  -> Exported glTF files PASS!\n";
}

void TestNodeTreeRoundTrip() {
    std::cout << "[RUN] Exporting a Node tree and building it again...\n";
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const std::string file = (root / "scene.glb").string();
    const MeshData triangle = MakeTriangleScene().Nodes[0].Meshes[0].Data;
    {
        ExportResources resources;
        CoreEngine::ITexture* texture = resources.CreateTextureFromMemory(nullptr, 0);
        const Unique<Node> scene = Node::Create("Scene");
        Node* box = scene->CreateChild("box");
        box->AddComponent<TransformComponent>(glm::vec3(1, 2, 3), glm::angleAxis(0.7f, glm::normalize(glm::vec3(1, 1, 0))), glm::vec3(1, 2, 0.5f));
        box->AddComponent<MeshComponent>(triangle);
        auto& phong = box->AddComponent<MeshMaterialComponent>()->EmplaceMaterialData<PhongMaterialData>();
        phong.Diffuse = ColorRGBA(0.2f, 0.4f, 0.6f, 1.0f);
        phong.Specular = ColorRGBA(0.5f, 0.5f, 0.5f);
        phong.Shininess = 64;
        phong.DiffuseTexture = texture;
        Node* group = box->CreateChild("group"); // không có transform: con của nó theo box
        Node* mirrored = group->CreateChild("mirrored");
        mirrored->AddComponent<TransformComponent>(glm::vec3(0, 1, 0), glm::quat(1, 0, 0, 0), glm::vec3(-1, 1, 1));
        mirrored->AddComponent<MeshComponent>(triangle);
        mirrored->AddComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>()->Diffuse.Alpha = 0.5f;
        auto* blending = mirrored->AddComponent<MeshConfigComponent>();
        blending->DepthOptions.Enabled = true;
        blending->BlendOptions.Enabled = true;
        blending->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
        blending->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
        blending->CullFaceOptions.Enabled = true;
        Node* quiet = scene->CreateChild("quiet"); // không có material: vẽ bằng màu đỉnh
        quiet->AddComponent<TransformComponent>();
        MeshData colored = triangle;
        colored.Colors.assign(3, ColorRGBA(1, 0, 0));
        quiet->AddComponent<MeshComponent>(colored);
        auto* opaque = quiet->AddComponent<MeshConfigComponent>();
        opaque->DepthOptions.Enabled = true;
        opaque->DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        opaque->CastShadows = false;
        Node* origin = box->CreateChild("origin"); // mesh không có transform được vẽ ở gốc toạ độ, không theo box
        origin->AddComponent<MeshComponent>(triangle);
        Node* sun = scene->CreateChild("sun");
        sun->AddComponent<TransformComponent>()->SetForward({ 1, -2, 0.5f });
        sun->AddComponent<DirectionalLightComponent>(ColorRGBA(1, 0.96f, 0.9f), 0.8f)->CastShadows = true;
        Node* lamps = box->CreateChild("lamps");
        lamps->AddComponent<TransformComponent>(glm::vec3(0, 3, 0), glm::angleAxis(1.2f, glm::vec3(1, 0, 0)));
        lamps->AddComponent<SpotLightComponent>(0.2f, 0.4f, ColorRGBA(0, 1, 0), 7.0f, 1000.0f);
        Node* bulb = scene->CreateChild("bulb");
        bulb->AddComponent<TransformComponent>(glm::vec3(5, 0, 0));
        bulb->AddComponent<PointLightComponent>(ColorRGBA(1, 1, 1), 3.0f, 12.0f);

        const Model::ImportedScene read = Model::NodeTreeReader::Read(*scene, [&](CoreEngine::ITexture* wanted) {
            assert(wanted == texture);
            return Model::ImportedTexture{ wanted, (std::filesystem::path(TEST_ASSET_DIR) / "features/textures/texture.png").string(), nullptr, {} };
        });
        assert(read.Warnings.empty() && read.Textures.size() == 1 && read.Nodes[0].Name == "box" && read.Nodes[0].Parent == -1);
        assert(Model::GltfSceneExporter().ExportScene(read, file.c_str()));
        const auto imported = Model::GltfSceneImporter(&resources).ImportScene(file.c_str(), 1000);
        assert(imported && imported->Warnings.empty());
        Unique<Node> again = Node::Create("Again");
        assert(Model::ModelNodeBuilder::Build(*imported, *again, "opened"));

        const auto find = [&](const char* name) { Node* node = again->FindChild(name, true); assert(node); return node; };
        const auto sameWorld = [&](const Node* node) {
            const glm::mat4 a = node->GetComponent<TransformComponent>()->GetModelMatrix(), b = find(node->GetName().c_str())->GetComponent<TransformComponent>()->GetModelMatrix();
            for (int i = 0; i < 16; ++i) if (!FloatEqual(a[i / 4][i % 4], b[i / 4][i % 4], 1e-5f)) return false;
            return true;
        };
        for (const Node* node : { box, mirrored, quiet, sun, lamps, bulb }) assert(sameWorld(node));
        const auto materialOf = [&](const char* name) { return find(name)->GetComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>(); };
        const auto configOf = [&](const char* name) { return find(name)->GetComponent<MeshConfigComponent>(); };
        const PhongMaterialData* boxMaterial = materialOf("box");
        assert(boxMaterial->Specular.Red == 0.5f && boxMaterial->Shininess == 64 && boxMaterial->Diffuse.Green == 0.4f && boxMaterial->DiffuseTexture && boxMaterial->DoubleSided && !configOf("box"));
        assert(find("box")->GetComponent<MeshComponent>()->GetMeshData().Positions == triangle.Positions);
        assert(configOf("mirrored") && configOf("mirrored")->BlendOptions.Enabled && configOf("mirrored")->CullFaceOptions.Enabled && materialOf("mirrored")->Diffuse.Alpha == 0.5f);
        assert(configOf("quiet") && !configOf("quiet")->CastShadows && !configOf("quiet")->BlendOptions.Enabled && materialOf("quiet")->UseVertexColor);
        // "origin" có hai node: node rỗng ở chỗ cũ và node mang mesh ở gốc toạ độ thế giới.
        size_t meshesAtOrigin = 0;
        static_cast<const Node&>(*again).Traverse([&](const Node& node) {
            if (node.GetName() == "origin" && node.HasComponent<MeshComponent>() && node.GetComponent<TransformComponent>()->GetModelMatrix() == glm::mat4(1)) ++meshesAtOrigin;
        });
        assert(meshesAtOrigin == 1);
        const auto* sunLight = find("sun")->GetComponent<DirectionalLightComponent>();
        assert(sunLight && sunLight->Intensity == 0.8f && sunLight->Color.Green == 0.96f && sunLight->Color.Blue == 0.9f && sunLight->CastShadows);
        const auto* spotLight = find("lamps")->GetComponent<SpotLightComponent>();
        assert(spotLight && spotLight->Range == 1000 && spotLight->Intensity == 7 && spotLight->InnerConeAngle == 0.2f && spotLight->OuterConeAngle == 0.4f && !spotLight->CastShadows);
        const auto* pointLight = find("bulb")->GetComponent<PointLightComponent>();
        assert(pointLight && pointLight->Range == 12 && pointLight->Intensity == 3);
    }
    std::filesystem::remove_all(root);
    std::cout << "  -> Node tree round trip PASS!\n";
}

void TestNodeTreeReaderWarnings() {
    std::cout << "[RUN] Reporting what a Node tree export leaves out...\n";
    ConfiguredTexture unknown;
    const Unique<Node> scene = Node::Create("Scene");
    Node* eye = scene->CreateChild("eye");
    eye->AddComponent<CameraComponent>();
    eye->GetActor().DisableComponent<CameraComponent>();
    scene->CreateChild("sky")->AddComponent<SkyboxComponent>();
    scene->CreateChild("logic")->AddComponent<ScriptComponent>();
    scene->CreateChild("actor")->AddComponent<AnimatorComponent>();
    Node* hidden = scene->CreateChild("hidden");
    hidden->AddComponent<MeshComponent>(MakeTriangleScene().Nodes[0].Meshes[0].Data);
    hidden->GetActor().DisableComponent<MeshComponent>();
    Node* dark = scene->CreateChild("dark");
    dark->AddComponent<PointLightComponent>();
    dark->GetActor().DisableComponent<PointLightComponent>();
    Node* painted = scene->CreateChild("painted");
    painted->AddComponent<MeshComponent>(MakeTriangleScene().Nodes[0].Meshes[0].Data);
    painted->AddComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>()->DiffuseTexture = &unknown;

    const Model::ImportedScene read = Model::NodeTreeReader::Read(*scene, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    assert(read.Nodes.size() == 7 && read.CountMeshes() == 2 && read.Warnings.size() == 5);
    for (const char* name : {"'eye'", "'sky'", "'logic'", "'actor'", "'painted'"}) assert(HasWarning(read, name));
    assert(
        !read.Nodes[4].IsVisible && !read.Nodes[5].IsVisible && read.Nodes[6].IsVisible
    ); // hidden, dark: ghi là node ẩn
    assert(
        !read.Nodes[0].Camera && read.Nodes[5].Lights.size() == 1 && read.Textures.empty() &&
        !read.Nodes[6].Meshes[0].Material.BaseColorTexture
    );
    std::cout << "  -> Node tree warnings PASS!\n";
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

void TestNodeTreeCameras()
{
    std::cout << "[RUN] Exporting cameras and opening them again...\n";
    const auto folder = WriteModelFiles("ip_gltf_export", {});
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    const Unique<Node> scene = Node::Create("Scene");
    Node* rig = scene->CreateChild("rig");
    rig->AddComponent<TransformComponent>(glm::vec3(0, 5, 0), glm::angleAxis(0.5f, glm::vec3(0, 1, 0)));
    const auto add = [&](const char* name) {
        Node* node = rig->CreateChild(name);
        node->AddComponent<TransformComponent>(glm::vec3(1, 2, 3), glm::angleAxis(0.3f, glm::vec3(1, 0, 0)));
        return node->AddComponent<CameraComponent>();
    };
    add("perspective")->SetPerspective(0.9f, 0.25f, 300.0f);
    add("orthographic")->SetOrthographic(7.0f, 0.0f, 40.0f);
    CameraComponent* fixed = add("fixed");
    fixed->SetPerspective(1.2f, 0.1f, Model::UnlimitedFarClip);
    fixed->SetAspectRatio(1.25f);
    fixed->SetAspectRatioFromViewport(false);
    fixed->SetExposure(2.5f);
    add("deep")->SetOrthographic(2.0f, 0.1f, Model::UnlimitedFarClip); // camera trực giao bắt buộc có zfar
    rig->CreateChild("origin")
        ->AddComponent<CameraComponent>(); // không có transform: nhìn từ gốc toạ độ, không theo rig

    const Model::ImportedScene source = read(*scene);
    assert(source.Warnings.empty() && source.Nodes.size() == 7);
    for (const char* name : {"cameras.glb", "cameras.gltf"})
    {
        const std::string file = (folder / name).string();
        assert(Model::GltfSceneExporter().ExportScene(source, file.c_str()));
        const auto opened = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        assert(opened && opened->Warnings.empty());
        const Unique<Node> copyRoot = Node::Create("Copy");
        const Node* copy = Model::ModelNodeBuilder::Build(*opened, *copyRoot);
        const Node* copiedRig = copy->FindChild("rig");
        for (const char* camera : {"perspective", "orthographic", "fixed", "deep", "origin"})
        {
            const auto* expected = rig->FindChild(camera)->GetComponent<CameraComponent>();
            const Node* node = camera == std::string("origin") ? copy->FindChild(camera) : copiedRig->FindChild(camera);
            const auto* actual = node->GetComponent<CameraComponent>();
            assert(actual && actual->GetProjection() == expected->GetProjection());
            assert(actual->GetNearClip() == expected->GetNearClip() && actual->GetFarClip() == expected->GetFarClip());
            assert(actual->GetExposure() == expected->GetExposure());
            assert(actual->IsAspectRatioFromViewport() == expected->IsAspectRatioFromViewport());
            const glm::mat4 before = expected->GetProjectionMatrix() * expected->GetViewMatrix();
            const glm::mat4 after = actual->GetProjectionMatrix() * actual->GetViewMatrix();
            for (int column = 0; column < 4; ++column) assert(glm::length(before[column] - after[column]) < 1e-4f);
        }
    }

    // Tỉ lệ: camera theo khung nhìn và chưa có tỉ lệ riêng thì file không nêu, camera khác thì giữ số của nó.
    const Unique<Node> ratioScene = Node::Create("Scene");
    const auto addRatio = [&](const char* name) {
        return ratioScene->CreateChild(name)->AddComponent<CameraComponent>();
    };
    addRatio("follows");
    addRatio("stated")->SetAspectRatio(1.5f);
    addRatio("square")->SetAspectRatioFromViewport(false);
    addRatio("flat")->SetOrthographic(2.0f, 0.1f, 10.0f);
    const std::string ratioFile = (folder / "ratios.gltf").string();
    assert(Model::GltfSceneExporter().ExportScene(read(*ratioScene), ratioFile.c_str()));
    const auto ratioCopy = Model::GltfSceneImporter(nullptr).ImportScene(ratioFile.c_str(), 1000);
    assert(ratioCopy && ratioCopy->Warnings.empty());
    std::map<std::string, float> ratios;
    for (const Model::ImportedNode& node : ratioCopy->Nodes)
    {
        if (node.Camera) ratios[node.Name] = node.Camera->AspectRatio;
    }
    assert(ratios.size() == 4 && ratios["follows"] == 0 && ratios["stated"] == 1.5f);
    assert(ratios["square"] == 1 && ratios["flat"] == 1);

    // Camera mà glTF không ghi được: cảnh báo, còn node của nó vẫn được xuất.
    const std::vector<std::function<void(CameraComponent&)>> changes{
        [](CameraComponent& camera) { camera.SetPerspective(0.9f, 0.0f, 10.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(0.9f, 10.0f, 1.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(0.9f, 0.1f, 0.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(0.0f, 0.1f, 10.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(4.0f, 0.1f, 10.0f); },
        [](CameraComponent& camera) { camera.SetPerspective(NAN, 0.1f, 10.0f); },
        [](CameraComponent& camera) { camera.SetOrthographic(2.0f, -1.0f, 10.0f); },
        [](CameraComponent& camera) { camera.SetOrthographic(0.0f, 0.1f, 10.0f); },
        [](CameraComponent& camera) { camera.SetExposure(INFINITY); },
    };
    for (const auto& change : changes)
    {
        const Unique<Node> other = Node::Create("Scene");
        CameraComponent* camera = other->CreateChild("eye")->AddComponent<CameraComponent>();
        change(*camera);
        const Model::ImportedScene result = read(*other);
        assert(result.Nodes.size() == 1 && !result.Nodes[0].Camera);
        assert(result.Warnings.size() == 1 && HasWarning(result, "'eye'"));
    }
    Model::ImportedScene broken = MakeTriangleScene(); // cảnh không đến từ cây Node: file không được ghi
    Model::ImportedCamera camera;
    broken.Nodes[0].Camera = camera;
    const std::string file = (folder / "broken.glb").string();
    assert(Model::GltfSceneExporter().ExportScene(broken, file.c_str()));
    std::filesystem::remove(file);
    camera.NearClip = -1;
    broken.Nodes[0].Camera = camera;
    assert(!Model::GltfSceneExporter().ExportScene(broken, file.c_str()) && !std::filesystem::exists(file));
    ECS::Shutdown();
    std::cout << "  -> Cameras of a Node tree PASS!\n";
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

// Component bị tắt được ghi là ẩn. glTF ẩn cả node con còn engine thì không, nên có khi nó phải ra một node riêng.
void TestNodeTreeVisibility()
{
    std::cout << "[RUN] Exporting disabled components as hidden nodes...\n";
    const auto folder = WriteModelFiles("ip_gltf_export", {});
    const MeshData triangle = MakeTriangleScene().Nodes[0].Meshes[0].Data;
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    const auto addMesh = [&](Node& parent, const char* name, bool isEnabled) {
        Node* node = parent.CreateChild(name);
        node->AddComponent<TransformComponent>(glm::vec3(1, 2, 3));
        node->AddComponent<MeshComponent>(triangle);
        if (!isEnabled) node->GetActor().DisableComponent<MeshComponent>();
        return node;
    };
    const auto addLamp = [&](Node* node) { // một đèn bị tắt
        node->AddComponent<PointLightComponent>();
        node->GetActor().DisableComponent<PointLightComponent>();
    };
    const Unique<Node> scene = Node::Create("Scene");
    addMesh(*addMesh(*scene, "gone", false), "goneChild", false);  // cả cây con bị ẩn: cờ nằm ở node trên cùng
    addMesh(*addMesh(*scene, "mixed", false), "mixedChild", true); // node con còn hiện
    addLamp(addMesh(*scene, "lit", true));                         // mesh còn hiện, đèn bị tắt
    Node* both = addMesh(*scene, "both", false);
    addLamp(both);
    Node* origin = both->CreateChild("origin"); // không có transform: nằm ở gốc toạ độ, không theo "both"
    origin->AddComponent<MeshComponent>(triangle);
    origin->GetActor().DisableComponent<MeshComponent>();

    const Model::ImportedScene source = read(*scene);
    assert(source.Warnings.empty() && source.CountMeshes() == 7 && source.Nodes.size() == 10);
    const auto isHidden = [&](size_t index) { // của node hoặc của một node cha
        for (int i = static_cast<int>(index); i >= 0; i = source.Nodes[static_cast<size_t>(i)].Parent)
            if (!source.Nodes[static_cast<size_t>(i)].IsVisible) return true;
        return false;
    };
    size_t shown = 0, flags = 0;
    for (size_t i = 0; i < source.Nodes.size(); ++i)
    {
        if (!isHidden(i)) shown += source.Nodes[i].Meshes.size() + source.Nodes[i].Lights.size();
        flags += source.Nodes[i].IsVisible ? 0 : 1;
    }
    assert(shown == 2 && flags == 5); // gone, phần ẩn của mixed và của lit, both, origin

    const std::string file = (folder / "hidden.glb").string();
    assert(Model::GltfSceneExporter().ExportScene(source, file.c_str()));
    const GltfDocument document = GltfReader::ReadFile(file);
    assert(document.ExtensionsRequired.empty());
    const std::vector<std::string>& used = document.ExtensionsUsed;
    assert(std::find(used.begin(), used.end(), "KHR_node_visibility") != used.end());
    assert(std::find(used.begin(), used.end(), "KHR_lights_punctual") != used.end());
    const auto opened = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
    assert(opened && opened->Warnings.empty());
    const Unique<Node> copyRoot = Node::Create("Copy");
    const Node* copy = Model::ModelNodeBuilder::Build(*opened, *copyRoot);
    std::vector<std::pair<bool, glm::vec3>> before, after; // mỗi mesh và đèn: bật hay tắt, và chỗ của nó
    const auto collect = [](const Node& tree, std::vector<std::pair<bool, glm::vec3>>& result) {
        tree.Traverse([&](const Node& node) {
            const auto* transform = node.GetComponent<TransformComponent>();
            const glm::vec3 position = transform ? transform->GetWorldPosition() : glm::vec3(0);
            if (const auto* mesh = node.GetComponent<MeshComponent>()) result.emplace_back(mesh->IsEnabled(), position);
            if (const auto* lamp = node.GetComponent<PointLightComponent>())
                result.emplace_back(lamp->IsEnabled(), position);
        });
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
            return a.first != b.first ? a.first < b.first : a.second.x < b.second.x;
        });
    };
    collect(*scene, before);
    collect(*copy, after);
    assert(before.size() == 9 && before == after);
    const Model::ImportedScene again = read(*copyRoot); // xuất lại không thêm node nào nữa ("ROOT" là của importer)
    assert(again.Warnings.empty() && again.Nodes.size() == source.Nodes.size() + 1);
    ECS::Shutdown();
    std::cout << "  -> Disabled components PASS!\n";
}

// Clip của animator đi một vòng qua file glTF rồi phải cho cùng chuyển động.
void TestNodeTreeAnimations()
{
    std::cout << "[RUN] Exporting the clips of an animator and opening them again...\n";
    using Key = CoreEngine::KeyInterpolationSpec;
    const auto root = WriteModelFiles("ip_gltf_export", {});
    const Unique<Node> scene = Node::Create("Scene");
    Node* robot = scene->CreateChild("robot");
    robot->AddComponent<TransformComponent>(glm::vec3(1, 0, 0));
    Node* arm = robot->CreateChild("arm");
    arm->AddComponent<TransformComponent>();
    Node* hand = arm->CreateChild("hand");
    hand->AddComponent<TransformComponent>(glm::vec3(0, 1, 0));

    const auto controller = std::make_shared<AnimatorController>("robot");
    const auto wave = controller->CreateClip("wave", AnimationWrapMode::PingPong);
    auto* moves = wave->AddTrack<glm::vec3>("arm/hand", "Transform.Position"); // mỗi key một kiểu nội suy
    moves->AddKey(0.0f, {0, 1, 0}, Key::Linear);
    moves->AddKey(0.5f, {0, 2, 0}, Key::Step);
    moves->AddKey(1.0f, {3, 2, 0}, Key::EaseIn);
    moves->AddKey(1.5f, {3, 0, 1}, Key::EaseOut);
    moves->AddKey(2.0f, {0, 0, 0}, Key::EaseInOut);
    moves->AddKey(3.0f, {0, 5, 0}, Key::Linear);
    auto* spins =
        wave->AddTrack<glm::vec3>("", "Transform.RotationEuler"); // hai vòng rưỡi: quaternion chỉ biết đường ngắn nhất
    spins->AddKey(0.0f, {0, 0, 0});
    spins->AddKey(3.0f, {0.4f, glm::radians(900.0f), 0});
    auto* turns = wave->AddTrack<glm::quat>("arm", "Transform.Rotation");
    turns->AddKey(0.25f, glm::angleAxis(0.3f, glm::vec3(1, 0, 0)));
    turns->AddKey(2.5f, glm::angleAxis(2.0f, glm::vec3(0, 0, 1)));
    const auto blink = controller->CreateClip("blink", AnimationWrapMode::Once);
    auto* sizes = blink->AddTrack<glm::vec3>("arm", "Transform.Scale");
    sizes->AddKey(0.0f, glm::vec3(1), Key::Step);
    sizes->AddKey(0.5f, glm::vec3(2), Key::Step);
    blink->SetLength(4.0f); // dài hơn key cuối
    const auto cut = controller->CreateClip("cut");
    auto* longer = cut->AddTrack<glm::vec3>("arm", "Transform.Position");
    longer->AddKey(0.0f, {0, 0, 0});
    longer->AddKey(10.0f, {10, 0, 0});
    cut->SetLength(2.5f); // ngắn hơn key cuối
    for (const auto& clip : controller->GetClips()) controller->AddState(clip->GetName(), clip);
    robot->AddComponent<AnimatorComponent>(controller)->SetPlayOnStart(false);

    const Model::ImportedScene read = Model::NodeTreeReader::Read(*scene, [](CoreEngine::ITexture*) {
        return Model::ImportedTexture();
    });
    assert(read.Animations.size() == 3 && read.Warnings.empty());
    for (const char* name : {"robot.glb", "robot.gltf"})
    {
        const std::string file = (root / name).string();
        assert(Model::GltfSceneExporter().ExportScene(read, file.c_str()));
        const auto opened = Model::GltfSceneImporter(nullptr).ImportScene(file.c_str(), 1000);
        assert(opened && opened->Warnings.empty());
        const Unique<Node> copyRoot = Node::Create("Copy");
        Node* copy = Model::ModelNodeBuilder::Build(*opened, *copyRoot);
        for (Node* model : {robot, copy}) // bỏ tư thế của vòng trước
        {
            auto* arm = AnimationClip::ResolveTarget(*model, "arm")->GetComponent<TransformComponent>();
            arm->SetPosition(glm::vec3(0));
            arm->SetRotation(glm::quat(1, 0, 0, 0));
            arm->SetScale(glm::vec3(1));
        }
        const auto& states = copy->GetComponent<AnimatorComponent>()->GetController()->GetStates();
        assert(states.size() == 3);
        for (size_t i = 0; i < states.size(); ++i)
        {
            const auto& clip = controller->GetClips()[i];
            assert(states[i].Name == clip->GetName() && states[i].Clip->GetWrapMode() == clip->GetWrapMode());
            assert(FloatEqual(states[i].Clip->GetDuration(), clip->GetDuration(), 1e-4f));
            for (int step = 0; step <= 200; ++step)
            {
                const float time = std::min(
                    clip->GetDuration() * static_cast<float>(step) / 200.0f + 0.002f, clip->GetDuration()
                ); // sau bước nhảy, nếu có
                PoseModel(*robot, clip->GetName(), time);
                PoseModel(*copy, clip->GetName(), time);
                for (const char* node : {"", "arm", "arm/hand"})
                {
                    const auto* expected =
                        AnimationClip::ResolveTarget(*robot, node)->GetComponent<TransformComponent>();
                    const auto* actual = AnimationClip::ResolveTarget(*copy, node)->GetComponent<TransformComponent>();
                    assert(
                        glm::length(expected->GetPosition() - actual->GetPosition()) < 3e-3f &&
                        glm::length(expected->GetScale() - actual->GetScale()) < 1e-4f
                    );
                    assert(std::fabs(glm::dot(expected->GetRotation(), actual->GetRotation())) > 0.99999f);
                }
            }
        }
    }
    ECS::Shutdown();
    std::cout << "  -> Clips of an animator PASS!\n";
}

void TestNodeTreeAnimationWarnings()
{
    std::cout << "[RUN] Reporting the parts of an animator a file can't hold...\n";
    const auto read = [](const Node& root) {
        return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    const Unique<Node> scene = Node::Create("Scene");
    Node* lamp = scene->CreateChild("lamp");
    lamp->AddComponent<TransformComponent>();
    lamp->AddComponent<PointLightComponent>();
    const auto controller = std::make_shared<AnimatorController>("lamp");
    const auto clip = controller->CreateClip("swing");
    clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.0f, {1, 2, 3});
    controller->AddState("swing", clip);
    auto* animator = lamp->AddComponent<AnimatorComponent>(controller);
    animator->SetPlayOnStart(false);
    assert(read(*scene).Warnings.empty() && read(*scene).Animations.size() == 1);

    // Mỗi lần thêm một thứ mà file không giữ được thì có thêm đúng một cảnh báo nêu tên node.
    size_t warnings = 0;
    const auto isReported = [&](const char* text) {
        const Model::ImportedScene result = read(*scene);
        return result.Warnings.size() == ++warnings && HasWarning(result, text) && result.Animations.size() == 1;
    };
    clip->AddTrack<float>("", "PointLight.Intensity")->AddKey(0.0f, 5.0f);
    assert(isReported("PointLight.Intensity"));
    clip->AddTrack<glm::vec3>("missing", "Transform.Position")->AddKey(0.0f, {1, 2, 3});
    assert(isReported("missing"));
    clip->AddTrack<glm::quat>("", "Transform.Rotation")->AddKey(0.0f, glm::quat(1, 0, 0, 0));
    clip->AddTrack<glm::vec3>("", "Transform.RotationEuler")->AddKey(0.0f, {1, 0, 0}); // track sau đè track trước
    assert(isReported("Transform.Rotation"));
    const auto overridden = read(*scene).Animations[0].Channels;
    assert(overridden.size() == 2 && FloatEqual(overridden[1].Values[0].x, std::sin(0.5f)));
    controller->CreateClip("empty");
    assert(isReported("empty"));
    controller->AddParameter("speed", AnimatorParameterSpec::Float);
    assert(isReported("state machine"));

    // Tự phát, tốc độ, transition... thuộc máy trạng thái; animator bị tắt hoặc không có clip nào thì không xuất.
    const auto simple = [&](const std::function<void(AnimatorController&, AnimatorComponent&)>& change) {
        const Unique<Node> other = Node::Create("Scene");
        Node* node = other->CreateChild("node");
        node->AddComponent<TransformComponent>();
        const auto machine = std::make_shared<AnimatorController>("node");
        for (const char* name : {"a", "b"})
        {
            const auto made = machine->CreateClip(name);
            made->AddTrack<glm::vec3>("", "Transform.Scale")->AddKey(0.0f, glm::vec3(1));
            machine->AddState(name, made);
        }
        auto* component = node->AddComponent<AnimatorComponent>(machine);
        component->SetPlayOnStart(false);
        change(*machine, *component);
        return read(*other);
    };
    assert(simple([](auto&, auto&) { }).Warnings.empty());
    const std::vector<std::function<void(AnimatorController&, AnimatorComponent&)>> changes{
        [](auto&, auto& component) { component.SetPlayOnStart(true); },
        [](auto&, auto& component) { component.SetSpeed(2.0f); },
        [](auto& machine, auto&) { machine.AddTransition(0, 1); },
        [](auto& machine, auto&) { machine.AddAnyStateTransition(1); },
        [](auto& machine, auto&) { machine.SetDefaultState(1); },
        [](auto& machine, auto&) { machine.GetStates()[0].Speed = 0.5f; },
        [](auto& machine, auto&) { machine.RemoveState(1); },
        [](auto& machine, auto&) { machine.GetStates()[0].Name = "other"; }};
    for (const auto& change : changes)
    {
        const auto result = simple(change);
        assert(
            result.Animations.size() == 2 && result.Warnings.size() == 1 && HasWarning(result, "state machine") &&
            HasWarning(result, "'node'")
        );
    }
    lamp->GetActor().DisableComponent<AnimatorComponent>();
    assert(read(*scene).Animations.empty() && read(*scene).Warnings.size() == 1 && HasWarning(read(*scene), "'lamp'"));

    // Hai animator: khi mở lại chỉ còn một, trên node gốc.
    const Unique<Node> crowd = Node::Create("Scene");
    for (const char* name : {"first", "second"})
    {
        Node* node = crowd->CreateChild(name);
        node->AddComponent<TransformComponent>();
        const auto machine = std::make_shared<AnimatorController>(name);
        const auto made = machine->CreateClip("walk");
        made->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.0f, {1, 2, 3});
        machine->AddState("walk", made);
        node->AddComponent<AnimatorComponent>(machine)->SetPlayOnStart(false);
    }
    const auto both = read(*crowd);
    assert(
        both.Animations.size() == 2 && both.Animations[0].Channels[0].Node == 0 &&
        both.Animations[1].Channels[0].Node == 1
    );
    assert(both.Warnings.size() == 1 && HasWarning(both, "'second'"));
    ECS::Shutdown();
    std::cout << "  -> Animator warnings PASS!\n";
}

// Animation sai thì cả file không được ghi.
void TestGltfExportAnimationProblems()
{
    std::cout << "[RUN] Refusing to export broken animations...\n";
    const std::string file = (WriteModelFiles("ip_gltf_export", {}) / "broken.glb").string();
    const auto isWritten = [&](const std::function<void(Model::ImportedAnimation&)>& change) {
        Model::ImportedScene scene = MakeTriangleScene();
        Model::ImportedAnimation& animation = scene.Animations.emplace_back();
        animation.Name = "walk";
        Model::ImportedAnimationChannel& channel = animation.Channels.emplace_back();
        channel.Times = {0, 1};
        channel.Values = {glm::vec4(0), glm::vec4(1, 2, 3, 0)};
        change(animation);
        const bool written = Model::GltfSceneExporter().ExportScene(scene, file.c_str());
        assert(written == std::filesystem::exists(file));
        std::filesystem::remove(file);
        return written;
    };
    const bool isFineWritten = isWritten([](Model::ImportedAnimation&) { });
    assert(isFineWritten);
    const std::vector<std::function<void(Model::ImportedAnimation&)>> changes{
        [](auto& animation) { animation.Channels[0].Node = 99; },
        [](auto& animation) { animation.Channels[0].Node = -1; },
        [](auto& animation) { animation.Channels[0].Times = {1, 1}; },
        [](auto& animation) { animation.Channels[0].Times = {-1, 1}; },
        [](auto& animation) { animation.Channels[0].Times = {0, NAN}; },
        [](auto& animation) { animation.Channels[0].Times = {0}; },
        [](auto& animation) { animation.Channels[0].Times.clear(), animation.Channels[0].Values.clear(); },
        [](auto& animation) { animation.Channels[0].Values[1].y = INFINITY; },
        [](auto& animation) { animation.Channels[0].Property = Model::AnimatedProperty::Rotation; }, // quaternion dài 0
        [](auto& animation) { animation.Channels.push_back(animation.Channels[0]); }, // hai channel trên một thuộc tính
        [](auto& animation) { animation.Channels.clear(); },
    };
    for (const auto& change : changes)
    {
        const bool isBrokenWritten = isWritten(change);
        assert(!isBrokenWritten);
    }
    std::cout << "  -> Broken animations PASS!\n";
}

// Node gốc thường rỗng và không được xuất. Có thứ gì trên nó thì không được mất trong im lặng.
void TestNodeTreeReaderRoot() {
    std::cout << "[RUN] Reading what the root Node itself carries...\n";
    const auto read = [](const Node& root) { return Model::NodeTreeReader::Read(root, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); }); };
    const Unique<Node> scene = Node::Create("Scene");
    scene->CreateChild("child")->AddComponent<TransformComponent>(glm::vec3(1, 0, 0));
    assert(read(*scene).Nodes.size() == 1 && read(*scene).Warnings.empty());

    scene->AddComponent<SkyboxComponent>();
    assert(read(*scene).Nodes.size() == 1 && read(*scene).Warnings.size() == 1 && HasWarning(read(*scene), "'Scene'"));

    // Transform của gốc dời mọi node con, nên gốc phải thành một node của file.
    scene->AddComponent<TransformComponent>(glm::vec3(0, 5, 0));
    scene->AddComponent<PointLightComponent>();
    const Model::ImportedScene moved = read(*scene);
    assert(moved.Nodes.size() == 2 && moved.Nodes[0].Name == "Scene" && moved.Nodes[0].Position.y == 5 && moved.Nodes[0].Lights.size() == 1);
    assert(moved.Nodes[1].Name == "child" && moved.Nodes[1].Parent == 0 && moved.Warnings.size() == 1);
    std::cout << "  -> Root Node PASS!\n";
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

// Trạng thái vẽ mà glTF không ghi được phải được báo.
void TestNodeTreeReaderRenderStates() {
    std::cout << "[RUN] Reporting the render states a Node tree export leaves out...\n";
    const auto countWarnings = [](const std::function<void(MeshConfigComponent&, PhongMaterialData&)>& change) {
        const Unique<Node> scene = Node::Create("Scene");
        Node* node = scene->CreateChild("glass");
        node->AddComponent<MeshComponent>(MakeTriangleScene().Nodes[0].Meshes[0].Data);
        auto* config = node->AddComponent<MeshConfigComponent>();
        config->DepthOptions.Enabled = true;
        config->DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        change(*config, *node->AddComponent<MeshMaterialComponent>()->GetMaterialDataAs<PhongMaterialData>());
        const Model::ImportedScene read = Model::NodeTreeReader::Read(*scene, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
        assert(read.Warnings.empty() || HasWarning(read, "'glass'"));
        return read.Warnings.size();
    };
    const auto blend = [](MeshConfigComponent& config) {
        config.BlendOptions.Enabled = true;
        config.BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
        config.BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
        config.DepthOptions.Operation = CoreEngine::DepthOperation::ReadOnly;
    };
    // Đúng những trạng thái ModelNodeBuilder đặt khi mở lại file.
    const size_t asOpened = countWarnings([](auto&, auto&) {});
    const size_t transparent = countWarnings([&](auto& config, auto&) { blend(config); });
    const size_t culled = countWarnings([](auto& config, auto& material) { config.CullFaceOptions.Enabled = true; config.CastShadows = false; material.AlphaCutoff = 0.5f; });

    const size_t noDepthTest = countWarnings([](auto& config, auto&) { config.DepthOptions.Enabled = false; });
    const size_t noDepthWrite = countWarnings([](auto& config, auto&) { config.DepthOptions.Operation = CoreEngine::DepthOperation::ReadOnly; });
    const size_t otherDepthFunction = countWarnings([](auto& config, auto&) { config.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Always; });
    const size_t stencil = countWarnings([](auto& config, auto&) { config.StencilOptions.Enabled = true; });
    const size_t drawOrder = countWarnings([](auto& config, auto&) { config.RenderOrder = 2; });
    const size_t frontCulled = countWarnings([](auto& config, auto&) { config.CullFaceOptions.Enabled = true; config.CullFaceOptions.CullFaceMode = CoreEngine::CullFaceMode::Front; });
    const size_t additive = countWarnings([&](auto& config, auto&) { blend(config); config.BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::One; });
    const size_t cutoffAndBlend = countWarnings([&](auto& config, auto& material) { blend(config); material.AlphaCutoff = 0.5f; });

    assert(asOpened == 0);
    assert(transparent == 0);
    assert(culled == 0);
    assert(noDepthTest == 1);
    assert(noDepthWrite == 1);
    assert(otherDepthFunction == 1);
    assert(stencil == 1);
    assert(drawOrder == 1);
    assert(frontCulled == 1);
    assert(additive == 1);
    assert(cutoffAndBlend == 1);
    std::cout << "  -> Render states PASS!\n";
}

struct TestCase {
    const char* Name;
    void (*Run)();
};

// Chỉ một node: nó giữ đúng chỗ trong cảnh, còn node anh em và nội dung của node cha không được xuất.
void TestNodeTreeSingleNode()
{
    std::cout << "[RUN] Reading a single node of a Node tree...\n";
    const auto readNode = [](const Node& node) {
        return Model::NodeTreeReader::Read(node, [](CoreEngine::ITexture*) { return Model::ImportedTexture(); });
    };
    const MeshData triangle = MakeTriangleScene().Nodes[0].Meshes[0].Data;
    const auto addMesh = [&](Node& parent, const char* name) {
        Node* node = parent.CreateChild(name);
        node->AddComponent<TransformComponent>(glm::vec3(1, 2, 3), glm::angleAxis(0.4f, glm::vec3(0, 0, 1)));
        node->AddComponent<MeshComponent>(triangle);
        return node;
    };
    const Unique<Node> scene = Node::Create("Scene");
    Node* model = scene->CreateChild("model"); // transform đơn vị: không cần có trong file
    model->AddComponent<TransformComponent>();
    Node* rig = addMesh(*model, "rig");
    rig->GetComponent<TransformComponent>()->SetScale(glm::vec3(1, 3, 1)); // làm xiên các node con đã xoay
    Node* group = rig->CreateChild("group");                               // không có transform
    Node* arm = addMesh(*group, "arm");
    addMesh(*arm, "hand");
    addMesh(*group, "sibling");
    const auto controller = std::make_shared<AnimatorController>("arm");
    const auto clip = controller->CreateClip("wave");
    clip->AddTrack<glm::vec3>("", "Transform.Position")->AddKey(0.0f, {4, 5, 6}); // so với rig, không phải với cảnh
    controller->AddState("wave", clip);
    arm->AddComponent<AnimatorComponent>(controller)->SetPlayOnStart(false);

    const Model::ImportedScene read = readNode(*arm);
    assert(read.Warnings.empty() && read.Nodes.size() == 3 && read.CountMeshes() == 2);
    assert(read.Nodes[0].Name == "rig" && read.Nodes[0].Parent == -1 && read.Nodes[0].Meshes.empty());
    assert(read.Nodes[1].Name == "arm" && read.Nodes[1].Parent == 0 && read.Nodes[2].Parent == 1);
    assert(read.Animations.size() == 1 && read.Animations[0].Channels[0].Node == 1);
    const Unique<Node> copyRoot = Node::Create("Copy");
    const Node* copy = Model::ModelNodeBuilder::Build(read, *copyRoot);
    const auto sameWorld = [&](const char* name) {
        const glm::mat4 a = scene->FindChild(name, true)->GetComponent<TransformComponent>()->GetModelMatrix();
        const glm::mat4 b = copyRoot->FindChild(name, true)->GetComponent<TransformComponent>()->GetModelMatrix();
        for (int column = 0; column < 4; ++column)
        {
            if (glm::length(a[column] - b[column]) > 1e-5f) return false;
        }
        return true;
    };
    assert(sameWorld("arm") && sameWorld("hand"));
    PoseModel(*arm, "wave", 0);
    PoseModel(*copy, "wave", 0);
    assert(sameWorld("arm") && sameWorld("hand"));

    // Clip của node cha cũng làm node này chuyển động, nhưng không được xuất cùng.
    const auto parentController = std::make_shared<AnimatorController>("rig");
    rig->AddComponent<AnimatorComponent>(parentController);
    const Model::ImportedScene moved = readNode(*arm);
    assert(moved.Nodes.size() == 3 && moved.Warnings.size() == 1 && HasWarning(moved, "'rig'"));

    // Node không có transform: con của nó theo rig, còn mesh của chính nó ở gốc toạ độ.
    group->AddComponent<MeshComponent>(triangle);
    const Model::ImportedScene grouped = readNode(*group);
    assert(grouped.Nodes.size() == 6 && grouped.CountMeshes() == 4 && grouped.Nodes[2].Parent == -1);
    assert(grouped.Nodes[1].Meshes.empty() && grouped.Nodes[2].Meshes.size() == 1);

    assert(readNode(*scene).Nodes.size() == 7 && readNode(*scene).Nodes[0].Name == "model");
    ECS::Shutdown();
    std::cout << "  -> Single node PASS!\n";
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

int main(int argc, char** argv) {
    ExitOnFailure();
    // Temporary tests (see CLAUDE.md) are added here with the suffix _temporary and removed once the change is confirmed.
    const TestCase tests[] = {
        {"OrbitCamera", TestOrbitCamera},
        {"OrbitCameraController", TestOrbitCameraController},
        {"WxInputStateMachine", TestWxInputStateMachine},
        {"WxInputTapWithinOneFrame", TestWxInputTapWithinOneFrame},
        {"RealGltfImports", TestRealGltfImports},
        {"SceneImportKeepsGeometry", TestSceneImportKeepsGeometry},
        {"SceneImportTextureCoordinates", TestSceneImportTextureCoordinates},
        {"SceneImportTextureFallback", TestSceneImportTextureFallback},
        {"SceneImportAlphaMode", TestSceneImportAlphaMode},
        {"SceneImportAlphaBlending", TestSceneImportAlphaBlending},
        {"SceneImportTextureWrap", TestSceneImportTextureWrap},
        {"SceneImportDoubleSided", TestSceneImportDoubleSided},
        {"SceneImportFlattenMirroredWinding", TestSceneImportFlattenMirroredWinding},
        {"SceneImportMixedPrimitives", TestSceneImportMixedPrimitives},
        {"SceneImportWithoutTriangles", TestSceneImportWithoutTriangles},
        {"SceneImportColladaDiffuseAlpha", TestSceneImportColladaDiffuseAlpha},
        {"SceneImportWarnings", TestSceneImportWarnings},
        {"MaterialUniforms", TestMaterialUniforms},
        {"MeshTangentsFollowTextureCoordinates", TestMeshTangentsFollowTextureCoordinates},
        {"MeshTangentsSplitMirroredSeam", TestMeshTangentsSplitMirroredSeam},
        {"MeshTangentsNeedTheirInputs", TestMeshTangentsNeedTheirInputs},
        {"SceneImportNormalMap", TestSceneImportNormalMap},
        {"SceneImportTangentsOfModels", TestSceneImportTangentsOfModels},
        {"SceneImportLightRange", TestSceneImportLightRange},
        {"SceneImportFbxSpotCone", TestSceneImportFbxSpotCone},
        {"SceneImportLengthsInMeters", TestSceneImportLengthsInMeters},
        {"SceneImportBuildsNodeTree", TestSceneImportBuildsNodeTree},
        {"GltfUri", TestGltfUri},
        {"GltfReaderReadsFixtures", TestGltfReaderReadsFixtures},
        {"GltfReaderValues", TestGltfReaderValues},
        {"GltfReaderRejects", TestGltfReaderRejects},
        {"GltfAccessorValues", TestGltfAccessorValues},
        {"GltfAccessorBounds", TestGltfAccessorBounds},
        {"SceneImportTextureOrigins", TestSceneImportTextureOrigins},
        {"SceneImporterFactorySpec", TestSceneImporterFactorySpec},
        {"ModelNodeBuilderLightAndShadow", TestModelNodeBuilderLightAndShadow},
        {"GltfImportGeometry", TestGltfImportGeometry},
        {"GltfImportNodes", TestGltfImportNodes},
        {"GltfImportAnimations", TestGltfImportAnimations},
        {"GltfImportAnimationNames", TestGltfImportAnimationNames},
        {"GltfImportAnimationProblems", TestGltfImportAnimationProblems},
        {"GltfImportExtensions", TestGltfImportExtensions},
        {"GltfImportTextures", TestGltfImportTextures},
        {"GltfImportDamagedFiles", TestGltfImportDamagedFiles},
        {"GltfWriterRoundTrip", TestGltfWriterRoundTrip},
        {"GltfExportRoundTrip", TestGltfExportRoundTrip},
        {"GltfExportValues", TestGltfExportValues},
        {"GltfExportSharedData", TestGltfExportSharedData},
        {"GltfPbrMaterial", TestGltfPbrMaterial},
        {"GltfImportShadingModel", TestGltfImportShadingModel},
        {"GltfExportDefaultPhong", TestGltfExportDefaultPhong},
        {"GltfExportPbrValues", TestGltfExportPbrValues},
        {"GltfMaterialExtensions", TestGltfMaterialExtensions},
        {"GltfUnlitMaterial", TestGltfUnlitMaterial},
        {"GltfExportFiles", TestGltfExportFiles},
        {"NodeTreeRoundTrip", TestNodeTreeRoundTrip},
        {"NodeTreeReaderWarnings", TestNodeTreeReaderWarnings},
        {"NodeTreeReaderRoot", TestNodeTreeReaderRoot},
        {"GltfImportCameras", TestGltfImportCameras},
        {"NodeTreeCameras", TestNodeTreeCameras},
        {"GltfImportNodeVisibility", TestGltfImportNodeVisibility},
        {"NodeTreeVisibility", TestNodeTreeVisibility},
        {"NodeTreeSingleNode", TestNodeTreeSingleNode},
        {"GltfImportChooseScene", TestGltfImportChooseScene},
        {"NodeTreeAnimations", TestNodeTreeAnimations},
        {"NodeTreeAnimationWarnings", TestNodeTreeAnimationWarnings},
        {"GltfExportAnimationProblems", TestGltfExportAnimationProblems},
        {"GltfExportKeepsSourceImages", TestGltfExportKeepsSourceImages},
        {"GltfExportRestoresFiles", TestGltfExportRestoresFiles},
        {"NodeTreeReaderRenderStates", TestNodeTreeReaderRenderStates},
        {"CameraBoundariesAndKeyboard", TestCameraBoundariesAndKeyboard},
        {"CameraBindingsAndGestures", TestCameraBindingsAndGestures},
    };

    // Optional name filter (substring), like test_core and test_editor: test_engine_logic Geometry
    const std::string_view filter = argc > 1 ? argv[1] : "";
    std::cout << "========================================\n";
    std::cout << "   RUNNING UNIT TESTS FOR TASKS LOGIC   \n";
    std::cout << "========================================\n";

    int ran = 0;
    for (const TestCase& test : tests) {
        if (!filter.empty() && std::string_view(test.Name).find(filter) == std::string_view::npos) continue;
        test.Run();
        ++ran;
    }
    if (ran == 0) {
        std::cerr << "No test matches the filter '" << filter << "'\n";
        return 1;
    }

    std::cout << "========================================\n";
    std::cout << "   " << ran << " LOGIC TEST(S) PASSED SUCCESSFULLY!\n";
    std::cout << "========================================\n";
    return 0;
}
