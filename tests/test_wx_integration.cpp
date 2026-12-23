// Force `assert()` to remain active even when the build system defines
// NDEBUG (Release presets, third-party toolchains). Without this guard the
// entire test suite silently degrades to a no-op because every check is an
// `assert(...)` call.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "ExitOnFailure.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <ECS/ECS.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpModelImporter.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSceneImporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Scene/Node.hpp>
#include <Camera/OrbitCamera/OrbitCameraController.hpp>
#include <wx/wx.h>
#include <wx/glcanvas.h>
#include <Window/Wx/WxWindow.hpp>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <vector>

class TrackingWindow : public CoreEngine::WxWindow {
public:
    int closeCalls = 0;
    void Close() override { ++closeCalls; WxWindow::Close(); }
};

class InputApplication : public CoreEngine::Application {
public:
    InputApplication(CoreEngine::ApplicationConfiguration& config, TrackingWindow* window, bool requestClose)
        : Application(config), window(window), requestClose(requestClose) {}
    int frames = 0;
    bool stopped = false;

    // Engine test: the client API doesn't expose the RendererSystem, look it up in the SystemManager.
    static CoreEngine::RendererSystem* GetRenderer() { return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>(); }

    void OnInitClient() override {
        frame = static_cast<wxFrame*>(wxTopLevelWindows.GetFirst()->GetData());
        canvas = dynamic_cast<wxGLCanvas*>(frame->GetChildren().GetFirst()->GetData());
        assert(canvas && GLAD_GL_VERSION_4_1);
        inputState = &GetInput();
        controller = std::make_unique<Domain::Camera::OrbitCamera::OrbitCameraController>(camera, *inputState);

        // Keep the teammate's framebuffer factory usable alongside embedded texture uploads.
        auto* framebuffer = GetRenderer()->GetFrameBufferManager()->CreateColorFrameBuffer(64, 32);
        assert(framebuffer && framebuffer->GetFrameBufferId());
        auto size = framebuffer->GetViewPortSize();
        assert(size.Width == 64 && size.Height == 32);
        float clearColor[4];
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);
        framebuffer->Bind();
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        glClearColor(1, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        unsigned char framebufferPixel[4] = {};
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, framebufferPixel);
        assert(framebufferPixel[0] == 255 && framebufferPixel[1] == 0);
        framebuffer->Unbind();
        glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        assert(framebuffer->GetColorAttachment() != nullptr);
        delete framebuffer;

        // Depth-only framebuffer (shadow maps): complete without a color attachment.
        auto* depthFramebuffer = GetRenderer()->GetFrameBufferManager()->CreateDepthFrameBuffer(64, 64);
        assert(depthFramebuffer && depthFramebuffer->GetFrameBufferId());
        assert(depthFramebuffer->GetDepthAttachment() != nullptr);
        depthFramebuffer->Bind();
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        depthFramebuffer->Unbind();
        delete depthFramebuffer;

        // Optional stencil: the default depth framebuffer has none; with withStencil one depth/stencil texture holds
        // both, complete, and a stencil value and a depth value written to it are read back.
        auto hasStencilAttachment = []() {
            GLint type = 0;
            glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
            return type != GL_NONE;
        };
        auto* noStencilFramebuffer = GetRenderer()->GetFrameBufferManager()->CreateDepthFrameBuffer(64, 64);
        assert(noStencilFramebuffer && !noStencilFramebuffer->HasStencil());
        noStencilFramebuffer->Bind();
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && !hasStencilAttachment());
        noStencilFramebuffer->Unbind();
        delete noStencilFramebuffer;

        auto* stencilFramebuffer = GetRenderer()->GetFrameBufferManager()->CreateDepthFrameBuffer(64, 64, true);
        assert(stencilFramebuffer && stencilFramebuffer->HasStencil() && stencilFramebuffer->GetDepthAttachment() != nullptr);
        assert(stencilFramebuffer->GetViewPortSize().Width == 64 && stencilFramebuffer->GetViewPortSize().Height == 64);
        stencilFramebuffer->Bind();
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && hasStencilAttachment());
        GLint stencilWriteMask = 0, stencilClearValue = 0;
        GLboolean depthWriteMask = GL_TRUE;
        GLdouble depthClearValue = 1.0;
        glGetIntegerv(GL_STENCIL_WRITEMASK, &stencilWriteMask);
        glGetIntegerv(GL_STENCIL_CLEAR_VALUE, &stencilClearValue);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWriteMask);
        glGetDoublev(GL_DEPTH_CLEAR_VALUE, &depthClearValue);
        glStencilMask(0xFF);
        glDepthMask(GL_TRUE);
        glClearStencil(5);
        glClearDepth(0.25);
        glClear(GL_STENCIL_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        unsigned char stencilValue = 0;
        float depthValue = 0.0f;
        glReadPixels(0, 0, 1, 1, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, &stencilValue);
        glReadPixels(0, 0, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depthValue);
        assert(stencilValue == 5 && std::abs(depthValue - 0.25f) < 1e-4f);
        glStencilMask(static_cast<GLuint>(stencilWriteMask));
        glDepthMask(depthWriteMask);
        glClearStencil(stencilClearValue);
        glClearDepth(depthClearValue);
        stencilFramebuffer->Unbind();
        delete stencilFramebuffer;
        assert(glGetError() == GL_NO_ERROR);

        // Uploading an index buffer must preserve the currently selected mesh's VAO state.
        GLuint vao = 0, previousEbo = 0;
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &previousEbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, previousEbo);
        auto* indexBuffer = GetRenderer()->GetResourceManager()->CreateIndexBuffer();
        unsigned int indices[] = {0, 2, 1};
        indexBuffer->SetData(indices, sizeof(indices));
        GLint attachedEbo = 0;
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &attachedEbo);
        assert(static_cast<GLuint>(attachedEbo) == previousEbo);
        glBindBuffer(GL_COPY_READ_BUFFER, indexBuffer->GetIndexBufferId());
        unsigned int uploadedIndices[3] = {};
        glGetBufferSubData(GL_COPY_READ_BUFFER, 0, sizeof(uploadedIndices), uploadedIndices);
        assert(uploadedIndices[0] == 0 && uploadedIndices[1] == 2 && uploadedIndices[2] == 1);
        glBindBuffer(GL_COPY_READ_BUFFER, 0);
        glBindVertexArray(0);
        glDeleteVertexArrays(1, &vao);
        glDeleteBuffers(1, &previousEbo);
        delete indexBuffer;
        assert(glGetError() == GL_NO_ERROR);

        Model::AssimpModelImporter importer(GetRenderer()->GetResourceManager());
        model = importer.Import(TEST_ASSET_DIR "/features/glb/embedded.glb");
        assert(model && glGetError() == GL_NO_ERROR); // Decode and upload the actual embedded PNG.
        shader = GetRenderer()->GetResourceManager()->CreateShaderFromSources(R"(#version 330 core
            layout(location=0) in vec3 position;
            layout(location=2) in vec2 uv;
            out vec2 texCoords;
            void main() { gl_Position = vec4((position.xy - vec2(3,4)) * 0.8, 0, 1); texCoords = uv; }
        )", R"(#version 330 core
            in vec2 texCoords;
            struct Material { sampler2D diffuse[1]; };
            uniform Material material;
            uniform bool uHasDiffuseTexture;
            uniform vec4 uBaseColor;
            out vec4 color;
            void main() { color = uBaseColor; if (uHasDiffuseTexture) color *= texture(material.diffuse[0], texCoords); }
        )");
        assert(shader && shader->GetShaderId());
        assert(GetRenderer()->GetResourceManager()->GetShader(shader->GetShaderId()) == shader);
        GetEventDispatcher()->AddEventListener<CoreEngine::WindowResizeEventContext>([this](const auto& event) {
            width = event.GetWidth();
            height = event.GetHeight();
            return false;
        });
    }

    void OnLoopClient() override {
        assert(inputState == &GetInput());
        auto input = *inputState;
        using CoreEngine::MouseButton;
        using CoreEngine::KeyboardKey;
        if (frames == 0) {
            wxKeyEvent key(wxEVT_KEY_DOWN);
            key.m_keyCode = 'R';
            canvas->GetEventHandler()->ProcessEvent(key);
            wxMouseEvent hover(wxEVT_MOTION);
            hover.SetPosition({10, 10});
            canvas->GetEventHandler()->ProcessEvent(hover);
            for (auto button : {MouseButton::ButtonRight, MouseButton::ButtonMiddle}) {
                wxPoint pressPosition = button == MouseButton::ButtonRight ? wxPoint(15, 17) : wxPoint(25, 29);
                wxMouseEvent move(wxEVT_MOTION);
                move.SetPosition(pressPosition);
                canvas->GetEventHandler()->ProcessEvent(move);
                assert(input.MouseInput->GetDeltaX() != 0 || input.MouseInput->GetDeltaY() != 0);
                wxMouseEvent down(button == MouseButton::ButtonRight ? wxEVT_RIGHT_DOWN : wxEVT_MIDDLE_DOWN);
                down.SetPosition(pressPosition);
                canvas->GetEventHandler()->ProcessEvent(down);
                assert(input.MouseInput->GetDeltaX() == 0 && input.MouseInput->GetDeltaY() == 0);
                wxMouseEvent up(button == MouseButton::ButtonRight ? wxEVT_RIGHT_UP : wxEVT_MIDDLE_UP);
                up.SetPosition(pressPosition);
                canvas->GetEventHandler()->ProcessEvent(up);
                canvas->GetEventHandler()->ProcessEvent(hover);
            }
            wxMouseEvent down(wxEVT_LEFT_DOWN);
            down.SetPosition({10, 10});
            canvas->GetEventHandler()->ProcessEvent(down);
            assert(input.MouseInput->GetDeltaX() == 0 && input.MouseInput->GetDeltaY() == 0);
            wxMouseEvent move(wxEVT_MOTION);
            move.SetPosition({13, 14});
            canvas->GetEventHandler()->ProcessEvent(move);
            move.SetPosition({18, 20});
            canvas->GetEventHandler()->ProcessEvent(move);
            wxMouseEvent wheel(wxEVT_MOUSEWHEEL);
            wheel.m_wheelDelta = 120;
            wheel.m_wheelRotation = 120;
            canvas->GetEventHandler()->ProcessEvent(wheel);
            wheel.m_wheelRotation = 240;
            canvas->GetEventHandler()->ProcessEvent(wheel);
            assert(input.KeyboardInput->CheckIsSinglePressed(KeyboardKey::R));
            assert(input.MouseInput->CheckIsSinglePressed(MouseButton::ButtonLeft));
            assert(input.MouseInput->GetDeltaX() == 8 && input.MouseInput->GetDeltaY() == 10);
            assert(input.MouseInput->GetScrollY() == 3);
            key.m_keyCode = WXK_RIGHT;
            canvas->GetEventHandler()->ProcessEvent(key);
            controller->Update(0);
            controller->Update(0.1f);
            assert(camera.GetAzimuth() != 0);
        } else if (frames == 1) {
            assert(!input.KeyboardInput->CheckIsSinglePressed(KeyboardKey::R));
            assert(input.KeyboardInput->CheckIsHeld(KeyboardKey::R));
            assert(input.MouseInput->CheckIsHeld(MouseButton::ButtonLeft));
            assert(!input.MouseInput->CheckIsSinglePressed(MouseButton::ButtonLeft));
            assert(input.MouseInput->GetDeltaX() == 0 && input.MouseInput->GetScrollY() == 0);
            wxFocusEvent lost(wxEVT_KILL_FOCUS);
            canvas->GetEventHandler()->ProcessEvent(lost);
            assert(!input.KeyboardInput->CheckIsHeld(KeyboardKey::R));
            assert(!input.MouseInput->CheckIsHeld(MouseButton::ButtonLeft));
            auto position = camera.GetPosition();
            controller->Update(0.1f);
            assert(glm::length(camera.GetPosition() - position) < 0.001f);
            wxSizeEvent resize({640, 360});
            canvas->GetEventHandler()->ProcessEvent(resize);
            auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
            assert(width == viewport.Width && height == viewport.Height && width > 0 && height > 0);
        } else {
            wxKeyEvent key(wxEVT_KEY_DOWN);
            key.m_keyCode = WXK_F24;
            canvas->GetEventHandler()->ProcessEvent(key);
            assert(input.KeyboardInput->CheckIsHeld(KeyboardKey::F24));

            // wxGTK có thể gửi lại cùng một key-down (cùng mã phím + timestamp), kể cả sau key-up:
            // canvas phải bỏ bản lặp để cú bấm nhanh được tính đúng một lần và phím không bị kẹt.
            wxKeyEvent tapDown(wxEVT_KEY_DOWN);
            tapDown.m_keyCode = 'Q';
            tapDown.SetTimestamp(123456);
            wxKeyEvent tapUp(wxEVT_KEY_UP);
            tapUp.m_keyCode = 'Q';
            tapUp.SetTimestamp(123460);
            canvas->GetEventHandler()->ProcessEvent(tapDown);
            canvas->GetEventHandler()->ProcessEvent(tapUp);
            canvas->GetEventHandler()->ProcessEvent(tapDown); // bản lặp đến sau key-up
            assert(input.KeyboardInput->CheckIsSinglePressed(KeyboardKey::Q));
            assert(!input.KeyboardInput->CheckIsHeld(KeyboardKey::Q));
            // Lần bấm mới (timestamp khác) vẫn được nhận.
            wxKeyEvent nextDown(wxEVT_KEY_DOWN);
            nextDown.m_keyCode = 'Q';
            nextDown.SetTimestamp(123999);
            canvas->GetEventHandler()->ProcessEvent(nextDown);
            assert(input.KeyboardInput->CheckIsHeld(KeyboardKey::Q));
            if (requestClose) RequestClose();
            else frame->Close(); // Native close event must request shutdown without recursion.
        }
        GetRenderer()->GetRendererCommand()->ClearBuffers(CoreEngine::ClearBufferMasks::Color);
        model->Render(GetRenderer(), shader);
        unsigned char pixel[4] = {};
        auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        glReadPixels(viewport.Width / 4, viewport.Height / 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        assert(pixel[0] + pixel[1] + pixel[2] > 20); // A textured triangle must actually reach the framebuffer.
        assert(glGetError() == GL_NO_ERROR);
        ++frames;
        assert(frames <= 3);
    }

    void OnShutdownClient() override {
        // A programmatic close must leave the window/context alive until GPU cleanup.
        if (requestClose) assert(window->closeCalls == 0);
        assert(glGetString(GL_VERSION));
        controller.reset();
        model.reset();
        stopped = true;
    }

private:
    TrackingWindow* window;
    bool requestClose;
    wxFrame* frame = nullptr;
    wxGLCanvas* canvas = nullptr;
    unsigned int width = 0, height = 0;
    std::unique_ptr<Model::RenderModel> model;
    CoreEngine::IShader* shader = nullptr;
    const CoreEngine::InputState* inputState = nullptr;
    Domain::Camera::OrbitCamera::OrbitCamera camera{glm::vec3(0), 5};
    std::unique_ptr<Domain::Camera::OrbitCamera::OrbitCameraController> controller;
};

// Shadows end to end: a plane, a cube above it and a light shining at 45 degrees, so the cube's shadow falls at
// (2, 0, 0) on the plane, seen from a camera above. The shadowed pixel must be darker than the same pixel with the
// shadows turned off, for a directional and a point light, with PCF and Hard filtering, and after the map sizes change.
// A material with an alpha cutoff (a see-through cube, flat or by texture) casts no shadow where it is below it.
class ShadowApplication : public CoreEngine::Application {
public:
    explicit ShadowApplication(CoreEngine::ApplicationConfiguration& config) : Application(config) {}
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>(); }

    static CoreEngine::MeshData CreatePlane(float halfSize) {
        CoreEngine::MeshData mesh;
        mesh.Positions = {{-halfSize, 0, -halfSize}, {-halfSize, 0, halfSize}, {halfSize, 0, halfSize}, {halfSize, 0, -halfSize}};
        mesh.Normals.assign(4, glm::vec3(0, 1, 0));
        mesh.Indices = {0, 1, 2, 2, 3, 0};
        return mesh;
    }

    static CoreEngine::MeshData CreateCube(float halfSize) {
        CoreEngine::MeshData mesh;
        const glm::vec3 normals[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (const glm::vec3& normal : normals) {
            const glm::vec3 u = std::abs(normal.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
            const glm::vec3 v = glm::cross(normal, u);
            const auto first = static_cast<unsigned int>(mesh.Positions.size());
            for (const glm::vec2 corner : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1)}) {
                mesh.Positions.push_back((normal + corner.x * u + corner.y * v) * halfSize);
                mesh.Normals.push_back(normal);
            }
            for (unsigned int index : {0u, 1u, 2u, 2u, 3u, 0u}) mesh.Indices.push_back(first + index);
        }
        return mesh;
    }

    static CoreEngine::ECS::Actor CreateMeshActor(CoreEngine::MeshData mesh, const glm::vec3& position) {
        CoreEngine::ECS::Actor actor = CoreEngine::ECS::CreateActor();
        actor.AddComponent<CoreEngine::TransformComponent>()->SetPosition(position);
        actor.AddComponent<CoreEngine::MeshComponent>(std::move(mesh));
        actor.AddComponent<CoreEngine::MeshMaterialComponent>();
        return actor;
    }

    void OnInitClient() override {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        auto* cameraTransform = camera.AddComponent<CoreEngine::TransformComponent>();
        cameraTransform->SetPosition(glm::vec3(0, 12, 0));
        cameraTransform->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        camera.AddComponent<CoreEngine::CameraComponent>()->SetPerspective(glm::radians(60.0f), 0.1f, 100.0f);

        CreateMeshActor(CreatePlane(10), glm::vec3(0));
        cube = CreateMeshActor(CreateCube(0.5f), glm::vec3(0, 2, 0));

        // Directional light travelling along (1, -1, 0): the cube at height 2 shadows (2, 0, 0)
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(glm::normalize(glm::vec3(1, -1, 0)), glm::vec3(0, 0, 1));
        directional = sun.AddComponent<CoreEngine::DirectionalLightComponent>();
        directional->CastShadows = true;

        // Point light at (-2, 4, 0): through the cube's center (0, 2, 0) it also shadows (2, 0, 0)
        CoreEngine::ECS::Actor bulb = CoreEngine::ECS::CreateActor();
        bulb.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-2, 4, 0));
        point = bulb.AddComponent<CoreEngine::PointLightComponent>(CoreEngine::ColorRGBA(1, 1, 1), 40.0f, 20.0f);
        point->CastShadows = true;
        point->SetEnabled(false);
    }

    // Draws the scene now and returns the brightness (r + g + b) of the pixel showing world position.
    int RenderAndRead(const glm::vec3& world) {
        GetRenderer()->OnUpdate(0.0f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const CoreEngine::CameraComponent* camera = CoreEngine::CameraManager::GetInstance().GetMainCamera();
        const glm::vec3 screen = glm::project(world, camera->GetViewMatrix(), camera->GetProjectionMatrix(), glm::vec4(0, 0, viewport.Width, viewport.Height));
        unsigned char pixel[4] = {};
        glReadPixels(static_cast<GLint>(screen.x), static_cast<GLint>(screen.y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        assert(glGetError() == GL_NO_ERROR);
        return pixel[0] + pixel[1] + pixel[2];
    }

    // The shadowed point is clearly darker with the shadows on than off.
    void CheckShadowed(const char* what) {
        auto& lights = CoreEngine::LightManager::GetInstance();
        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        const int shadowed = RenderAndRead(shadowPoint);
        settings.Enabled = false;
        lights.SetShadowSettings(settings);
        const int lit = RenderAndRead(shadowPoint);
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        std::cout << "  " << what << ": shadowed " << shadowed << ", lit " << lit << "\n";
        assert(shadowed + 60 < lit);
    }

    // How much brighter the point is with the shadows off than on (leaves them on).
    int ShadowContrast() {
        auto& lights = CoreEngine::LightManager::GetInstance();
        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        const int shadowed = RenderAndRead(shadowPoint);
        settings.Enabled = false;
        lights.SetShadowSettings(settings);
        const int lit = RenderAndRead(shadowPoint);
        settings.Enabled = true;
        lights.SetShadowSettings(settings);
        return lit - shadowed;
    }

    // Gives every vertex of the cube the same texture coordinate.
    void SetCubeTextureCoordinate(const glm::vec2& uv) {
        CoreEngine::MeshComponent* mesh = cube.GetComponent<CoreEngine::MeshComponent>();
        CoreEngine::MeshData data = mesh->GetMeshData();
        data.TextureCoordinates.assign(data.Positions.size(), uv);
        mesh->SetMeshData(std::move(data));
    }

    // Alpha test of the shadow depth shaders, with the light that is on: a cube whose alpha is below its cutoff casts
    // no shadow, one above it does. The alpha is the material's (0.2), or the texture's (alpha_disc.png: opaque in the
    // middle, transparent in the corners).
    void CheckAlphaCutoff(const char* light) {
        CoreEngine::PhongMaterialData* material = cube.GetComponent<CoreEngine::MeshMaterialComponent>()->GetMaterialDataAs<CoreEngine::PhongMaterialData>();
        assert(material != nullptr);

        material->Diffuse.Alpha = 0.2f;
        material->AlphaCutoff = 0.1f;
        int contrast = ShadowContrast();
        std::cout << "  " << light << ", alpha above the cutoff: contrast " << contrast << "\n";
        assert(contrast > 60);
        material->AlphaCutoff = 0.5f;
        contrast = ShadowContrast();
        std::cout << "  " << light << ", alpha below the cutoff: contrast " << contrast << "\n";
        assert(contrast < 10);

        material->Diffuse.Alpha = 1.0f;
        material->DiffuseTexture = GetRenderer()->GetResourceManager()->CreateTexture(TEST_ASSET_DIR "/features/textures/alpha_disc.png");
        assert(material->DiffuseTexture != nullptr);
        SetCubeTextureCoordinate(glm::vec2(0.5f, 0.5f));
        contrast = ShadowContrast();
        std::cout << "  " << light << ", texture alpha above the cutoff: contrast " << contrast << "\n";
        assert(contrast > 60);
        SetCubeTextureCoordinate(glm::vec2(0.02f, 0.02f));
        contrast = ShadowContrast();
        std::cout << "  " << light << ", texture alpha below the cutoff: contrast " << contrast << "\n";
        assert(contrast < 10);

        // Without an alpha cutoff the see-through cube casts a full shadow again
        material->AlphaCutoff = 0.0f;
        contrast = ShadowContrast();
        std::cout << "  " << light << ", no cutoff: contrast " << contrast << "\n";
        assert(contrast > 60);

        material->DiffuseTexture = nullptr;
    }

    void OnLoopClient() override {
        if (checked) return;
        auto& lights = CoreEngine::LightManager::GetInstance();
        assert(GetRenderer() != nullptr);

        CheckShadowed("directional PCF");
        assert(GetRenderer()->GetSoftShadowStrategy() != nullptr);

        CoreEngine::ShadowSettings settings = lights.GetShadowSettings();
        settings.SoftShadow = CoreEngine::SoftShadowSpec::Hard;
        settings.AtlasSize = 1024;
        lights.SetShadowSettings(settings);
        CheckShadowed("directional Hard, 1024 atlas");

        directional->SetEnabled(false);
        point->SetEnabled(true);
        CheckShadowed("point Hard");
        settings = lights.GetShadowSettings();
        settings.SoftShadow = CoreEngine::SoftShadowSpec::PCF;
        settings.PointMapSize = 256;
        lights.SetShadowSettings(settings);
        CheckShadowed("point PCF, 256 cubemap");

        CheckAlphaCutoff("point");
        point->SetEnabled(false);
        directional->SetEnabled(true);
        CheckAlphaCutoff("directional");
        directional->SetEnabled(false);
        point->SetEnabled(true);

        // A light without CastShadows lights the point
        point->CastShadows = false;
        const int unshadowed = RenderAndRead(shadowPoint);
        settings.Enabled = false;
        lights.SetShadowSettings(settings);
        assert(std::abs(unshadowed - RenderAndRead(shadowPoint)) < 10);

        checked = true;
        RequestClose();
    }

private:
    CoreEngine::DirectionalLightComponent* directional = nullptr;
    CoreEngine::PointLightComponent* point = nullptr;
    CoreEngine::ECS::Actor cube;
    const glm::vec3 shadowPoint = glm::vec3(2, 0, 0);
};

// The light a surface gets, against values computed by hand: a white plane seen from straight above, without ambient
// nor specular, so a pixel is the light's color times its attenuation.
class LightApplication : public CoreEngine::Application {
public:
    explicit LightApplication(CoreEngine::ApplicationConfiguration& config) : Application(config) {}
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>(); }

    void OnInitClient() override {
        CoreEngine::ECS::Actor viewer = CoreEngine::ECS::CreateActor();
        auto* viewerTransform = viewer.AddComponent<CoreEngine::TransformComponent>();
        viewerTransform->SetPosition(glm::vec3(0, 12, 0));
        viewerTransform->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        camera = viewer.AddComponent<CoreEngine::CameraComponent>();
        camera->SetOrthographic(4.0f, 0.1f, 100.0f);

        CoreEngine::ECS::Actor plane = ShadowApplication::CreateMeshActor(ShadowApplication::CreatePlane(10), glm::vec3(0));
        auto& material = plane.GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        material.Specular = CoreEngine::ColorRGBA(0, 0, 0);

        CoreEngine::LightManager::GetInstance().SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
    }

    static void Render() { GetRenderer()->OnUpdate(0.0f); }

    // The red of the pixel showing the world position in the last image drawn by Render().
    int Read(const glm::vec3& world) const {
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const glm::vec3 screen = glm::project(world, camera->GetViewMatrix(), camera->GetProjectionMatrix(), glm::vec4(0, 0, viewport.Width, viewport.Height));
        unsigned char pixel[4] = {};
        glReadPixels(static_cast<GLint>(screen.x), static_cast<GLint>(screen.y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        assert(glGetError() == GL_NO_ERROR);
        return pixel[0];
    }

    // A point light straight above the plane at height d gives intensity / d^2 there: with 0.5 * d^2 it is 0.5 at every
    // height, also below 1 m. Its range is far enough for the window to stay 1.
    void CheckInverseSquareFalloff() {
        CoreEngine::ECS::Actor bulb = CoreEngine::ECS::CreateActor();
        auto* transform = bulb.AddComponent<CoreEngine::TransformComponent>();
        auto* light = bulb.AddComponent<CoreEngine::PointLightComponent>(CoreEngine::ColorRGBA(1, 1, 1), 1.0f, 1000.0f);
        for (float height : {0.25f, 0.5f, 1.0f, 2.0f, 4.0f}) {
            transform->SetPosition(glm::vec3(0, height, 0));
            light->Intensity = 0.5f * height * height;
            Render();
            const int red = Read(glm::vec3(0));
            std::cout << "  point light at " << height << " m: " << red << ", expected 128\n";
            assert(std::abs(red - 128) <= 2);
        }
        light->SetEnabled(false);
    }

    // Intensities are in the units of glTF: a directional light of 0.5 lx and a point or spot light of 2 cd at 2 m (2 / 2^2
    // = 0.5 lx) light the plane the same, half of the 1 lx that shows a white surface as white.
    void CheckLightUnits() {
        CoreEngine::ECS::Actor lamp = CoreEngine::ECS::CreateActor();
        auto* transform = lamp.AddComponent<CoreEngine::TransformComponent>();
        transform->SetPosition(glm::vec3(0, 2, 0));
        transform->SetForward(glm::vec3(0, -1, 0), glm::vec3(0, 0, -1));
        const CoreEngine::ColorRGBA white(1, 1, 1);
        const auto check = [this](const char* name, auto* light) {
            Render();
            const int red = Read(glm::vec3(0));
            std::cout << "  " << name << ": " << red << ", expected 128\n";
            assert(std::abs(red - 128) <= 2);
            light->SetEnabled(false);
        };
        check("directional light of 0.5 lx", lamp.AddComponent<CoreEngine::DirectionalLightComponent>(white, 0.5f));
        check("point light of 2 cd at 2 m", lamp.AddComponent<CoreEngine::PointLightComponent>(white, 2.0f, 1000.0f));
        check("spot light of 2 cd at 2 m", lamp.AddComponent<CoreEngine::SpotLightComponent>(glm::radians(20.0f), glm::radians(30.0f), white, 2.0f, 1000.0f));
    }

    // Between its two cones a spot light fades as in the reference code of KHR_lights_punctual: the square of how far the
    // cosine of the angle is from the outer cone's to the inner cone's. The light is 4 m above the plane, pointing down.
    void CheckSpotCone() {
        const float height = 4.0f;
        CoreEngine::ECS::Actor lamp = CoreEngine::ECS::CreateActor();
        auto* transform = lamp.AddComponent<CoreEngine::TransformComponent>();
        transform->SetPosition(glm::vec3(0, height, 0));
        transform->SetForward(glm::vec3(0, -1, 0), glm::vec3(0, 0, -1));
        auto* light = lamp.AddComponent<CoreEngine::SpotLightComponent>(glm::radians(15.0f), glm::radians(30.0f), CoreEngine::ColorRGBA(1, 1, 1), 0.8f * height * height, 1000.0f);

        const auto check = [&](float degrees) {
            const float cosine = std::cos(glm::radians(degrees)), cosInner = std::cos(light->InnerConeAngle), cosOuter = std::cos(light->OuterConeAngle);
            const float fade = std::clamp((cosine - cosOuter) / std::max(cosInner - cosOuter, 0.001f), 0.0f, 1.0f);
            const int expected = static_cast<int>(std::lround(255.0f * 0.8f * cosine * cosine * cosine * fade * fade));
            const int red = Read(glm::vec3(height * std::tan(glm::radians(degrees)), 0, 0));
            std::cout << "  spot cone 15 to " << glm::degrees(light->OuterConeAngle) << " degrees, at " << degrees << ": " << red << ", expected " << expected << "\n" << std::flush;
            assert(std::abs(red - expected) <= 6);
        };
        Render();
        for (float degrees : {0.0f, 10.0f, 17.0f, 20.0f, 22.5f, 25.0f, 28.0f, 32.0f}) check(degrees);
        // Both cones the same: a sharp edge
        light->OuterConeAngle = light->InnerConeAngle;
        Render();
        for (float degrees : {0.0f, 12.0f, 18.0f}) check(degrees);
        light->SetEnabled(false);
    }

    // The blur of a point light's shadow doesn't move the shadow. The light at (-2, 4, 0) shines on a cube of 1 m standing
    // on the plane: its top edge at (0.5, 1) ends the shadow at x = 2.5 * 4 / 3 - 2 = 1.333. However wide the blur is, the
    // shadow is half as dark there, starts right at the foot of the cube, and leaves the lit side of the cube alone.
    void CheckPointShadowEdge() {
        CoreEngine::ECS::Actor cube = ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 0.5f, 0));
        CoreEngine::ECS::Actor bulb = CoreEngine::ECS::CreateActor();
        bulb.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(-2, 4, 0));
        auto* light = bulb.AddComponent<CoreEngine::PointLightComponent>(CoreEngine::ColorRGBA(1, 1, 1), 15.0f, 1000.0f);
        auto& lights = CoreEngine::LightManager::GetInstance();
        const CoreEngine::ShadowSettings before = lights.GetShadowSettings();

        const float step = 0.01f;
        const auto readRow = [&](float from, float to) {
            std::vector<float> row;
            const int count = static_cast<int>((to - from) / step);
            row.reserve(count);
            for (int index = 0; index < count; ++index) row.push_back(static_cast<float>(Read(glm::vec3(from + static_cast<float>(index) * step, 0, 0))));
            return row;
        };
        // How much of the light arrives, along x on both sides of the cube
        const auto measure = [&](float from, float to) {
            light->CastShadows = false;
            Render();
            const std::vector<float> lit = readRow(from, to);
            light->CastShadows = true;
            Render();
            std::vector<float> row = readRow(from, to);
            for (size_t index = 0; index < row.size(); ++index) row[index] /= lit[index];
            return row;
        };
        bool passed = true;
        for (float radius : {0.0f, 0.01f, 0.03f}) {
            CoreEngine::ShadowSettings settings = before;
            settings.PointPcfDiskRadius = radius;
            lights.SetShadowSettings(settings);

            const std::vector<float> behind = measure(0.55f, 2.5f), front = measure(-2.5f, -0.55f);
            size_t edge = behind.size();
            while (edge > 0 && behind[edge - 1] > 0.5f) --edge;
            const float end = 0.55f + static_cast<float>(edge) * step;
            const float darkestInFront = *std::min_element(front.begin(), front.end());
            std::cout << "  point PCF disk " << radius << ": the shadow ends at " << end << ", expected 1.333; light at the foot behind the cube "
                      << behind.front() << ", expected 0; least light in front of it " << darkestInFront << ", expected 1\n" << std::flush;
            passed &= std::abs(end - 1.333f) < 0.05f && behind.front() < 0.1f && darkestInFront > 0.97f;
        }
        assert(passed);
        lights.SetShadowSettings(before);
        light->SetEnabled(false);
        cube.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    // How far the edge at z = 0.5 of the shadow around (2, 0, 0) fades, in shadow map texels (of texel meters): reads the
    // plane from the middle of the shadow to the light, in steps of a tenth of a texel.
    float MeasureShadowEdge(float texel) {
        Render();
        const int shadowed = Read(glm::vec3(2, 0, 0)), lit = Read(glm::vec3(2, 0, 1.0f));
        assert(shadowed + 60 < lit);
        float first = 1.0f, last = 0.0f;
        const int steps = static_cast<int>(10.0f / texel);
        for (int step = 0; step < steps; ++step) {
            const float z = static_cast<float>(step) * texel * 0.1f;
            const int red = Read(glm::vec3(2, 0, z));
            if (red > shadowed + 1 && red < lit - 1) {
                first = std::min(first, z);
                last = std::max(last, z);
            }
        }
        return std::max(last - first, 0.0f) / texel;
    }

    // PCF averages (2r + 1)^2 samples one shadow map texel apart, so the edge of a shadow fades over 2r texels. The light
    // travels along (1, -1, 0): the cube at height 2 shadows the plane at x = 2, and the edge of its shadow at z = 0.5 is
    // as long in the shadow map as on the plane. More lights with a shadow don't make the texels larger.
    void CheckPcfWidth() {
        CoreEngine::ECS::Actor cube = ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 2, 0));
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(glm::normalize(glm::vec3(1, -1, 0)), glm::vec3(0, 0, 1));
        auto* light = sun.AddComponent<CoreEngine::DirectionalLightComponent>();
        light->CastShadows = true;

        auto& lights = CoreEngine::LightManager::GetInstance();
        const CoreEngine::ShadowSettings before = lights.GetShadowSettings();
        for (int radius : {0, 1, 2, 3}) {
            CoreEngine::ShadowSettings settings = before;
            settings.SoftShadow = CoreEngine::SoftShadowSpec::PCF;
            settings.PcfKernelRadius = radius;
            settings.AtlasSize = 1024; // Large texels: a light's map is half as wide as the atlas
            lights.SetShadowSettings(settings);
            const float texel = 2.0f * settings.DirectionalDistance / static_cast<float>(settings.AtlasSize);

            const float width = MeasureShadowEdge(texel);
            std::cout << "  PCF radius " << radius << ": the edge fades over " << width << " texels, expected " << 2 * radius << "\n";
            assert(std::abs(width - 2.0f * radius) < 0.5f);

            // Spot lights without light, each with a shadow map: 1 + 4 maps, then 1 + 8
            for (int spotCount : {4, 8}) {
                std::vector<CoreEngine::ECS::Actor> spots;
                for (int index = 0; index < spotCount; ++index) {
                    spots.push_back(CoreEngine::ECS::CreateActor());
                    spots.back().AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(0, 5, 0));
                    auto* spot = spots.back().AddComponent<CoreEngine::SpotLightComponent>();
                    spot->Intensity = 0.0f;
                    spot->CastShadows = true;
                }
                const float widthOfMany = MeasureShadowEdge(texel);
                std::cout << "    with " << spotCount << " more shadow maps: " << widthOfMany << "\n";
                assert(std::abs(widthOfMany - width) < 0.15f);
                for (CoreEngine::ECS::Actor& spot : spots) CoreEngine::ECS::DestroyActor(spot);
            }
        }
        lights.SetShadowSettings(before);
        light->SetEnabled(false);
        cube.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    // Every light with CastShadows has its shadow, whatever their number: lights around a cube that all shine on it, up to
    // as many as the LightBlock holds of each type. Where the cube shadows a light, turning that light's shadow off must
    // bring back its whole light, as when it shines alone.
    void CheckEveryLightCastsItsShadow() {
        CoreEngine::ECS::Actor cube = ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 0.5f, 0));

        struct ShadowedLight {
            CoreEngine::ECS::IComponent* Component;
            bool* CastShadows;
            glm::vec3 InShadow;
        };
        for (const std::string type : {"directional", "spot", "point"}) {
            const int count = type == "directional" ? CoreEngine::MAX_DIRECTIONAL_LIGHTS : type == "spot" ? CoreEngine::MAX_SPOT_LIGHTS : CoreEngine::MAX_POINT_LIGHTS;
            std::vector<CoreEngine::ECS::Actor> actors;
            std::vector<ShadowedLight> lights;
            // Together they stay below 1, so nothing is cut
            const float brightness = 0.9f / static_cast<float>(count);
            for (int index = 0; index < count; ++index) {
                const float angle = glm::radians(360.0f * static_cast<float>(index) / static_cast<float>(count));
                const glm::vec3 side(std::cos(angle), 0, std::sin(angle));
                const CoreEngine::ColorRGBA white(1, 1, 1);
                actors.push_back(CoreEngine::ECS::CreateActor());
                CoreEngine::ECS::Actor& actor = actors.back();
                auto* transform = actor.AddComponent<CoreEngine::TransformComponent>();
                transform->SetPosition(side * 2.0f + glm::vec3(0, 2.5f, 0));
                transform->SetForward(glm::normalize(-side * 2.0f - glm::vec3(0, 2.0f, 0)));
                const glm::vec3 inShadow = side * -0.8f;
                if (type == "directional") {
                    auto* light = actor.AddComponent<CoreEngine::DirectionalLightComponent>(white, brightness);
                    lights.push_back({light, &light->CastShadows, inShadow});
                } else if (type == "spot") {
                    auto* light = actor.AddComponent<CoreEngine::SpotLightComponent>(glm::radians(30.0f), glm::radians(40.0f), white, brightness * 10.0f, 20.0f);
                    lights.push_back({light, &light->CastShadows, inShadow});
                } else {
                    auto* light = actor.AddComponent<CoreEngine::PointLightComponent>(white, brightness * 10.0f, 20.0f);
                    lights.push_back({light, &light->CastShadows, inShadow});
                }
            }

            for (ShadowedLight& light : lights) light.Component->SetEnabled(false);
            std::vector<int> alone;
            for (ShadowedLight& light : lights) {
                light.Component->SetEnabled(true);
                Render();
                alone.push_back(Read(light.InShadow));
                light.Component->SetEnabled(false);
            }
            for (ShadowedLight& light : lights) {
                light.Component->SetEnabled(true);
                *light.CastShadows = true;
            }
            std::cout << "  " << count << " " << type << " lights, taken by each one's shadow (its light alone):";
            bool allShadowed = true;
            for (size_t index = 0; index < lights.size(); ++index) {
                Render();
                const int shadowed = Read(lights[index].InShadow);
                *lights[index].CastShadows = false;
                Render();
                const int taken = Read(lights[index].InShadow) - shadowed;
                *lights[index].CastShadows = true;
                std::cout << " " << taken << "(" << alone[index] << ")";
                allShadowed &= alone[index] >= 5 && std::abs(taken - alone[index]) <= 2;
            }
            std::cout << "\n" << std::flush; // Before the assert
            assert(allShadowed);
            for (CoreEngine::ECS::Actor& actor : actors) CoreEngine::ECS::DestroyActor(actor);
        }
        cube.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    // Exposure and tone mapping of the lit color c (gamma encoded): (c^2.2 * 2^EV), with Reinhard x / (1 + x), then
    // ^(1/2.2). Without them every c above 1 is the same white, so what several lights add up to loses its shadows.
    void CheckToneMapping() {
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sun.AddComponent<CoreEngine::TransformComponent>()->SetForward(glm::vec3(0, -1, 0), glm::vec3(0, 0, 1));
        auto* light = sun.AddComponent<CoreEngine::DirectionalLightComponent>();
        auto& lights = CoreEngine::LightManager::GetInstance();

        struct Case { float Intensity; CoreEngine::ToneMappingSpec ToneMapping; float Exposure; int Expected; };
        const Case cases[] = {
            {0.5f, CoreEngine::ToneMappingSpec::None, 0.0f, 128}, {1.0f, CoreEngine::ToneMappingSpec::None, 0.0f, 255},
            {2.0f, CoreEngine::ToneMappingSpec::None, 0.0f, 255}, {1.0f, CoreEngine::ToneMappingSpec::None, -1.0f, 186},
            {0.5f, CoreEngine::ToneMappingSpec::None, 1.0f, 175}, {1.0f, CoreEngine::ToneMappingSpec::Reinhard, 0.0f, 186},
            {2.0f, CoreEngine::ToneMappingSpec::Reinhard, 0.0f, 233}, {4.0f, CoreEngine::ToneMappingSpec::Reinhard, 0.0f, 250},
            {2.0f, CoreEngine::ToneMappingSpec::Reinhard, -1.0f, 216}};
        for (const Case& test : cases) {
            light->Intensity = test.Intensity;
            lights.SetToneMapping(test.ToneMapping);
            camera->SetExposure(test.Exposure);
            Render();
            const int red = Read(glm::vec3(0));
            std::cout << "  light " << test.Intensity << (test.ToneMapping == CoreEngine::ToneMappingSpec::None ? ", no tone mapping" : ", Reinhard") << ", " << test.Exposure << " EV: " << red << ", expected " << test.Expected << "\n";
            assert(std::abs(red - test.Expected) <= 2);
        }
        lights.SetToneMapping(CoreEngine::ToneMappingSpec::None);
        camera->SetExposure(0.0f);
        light->SetEnabled(false);
    }

    void OnLoopClient() override {
        if (checked) return;
        CheckInverseSquareFalloff();
        CheckLightUnits();
        CheckSpotCone();
        CheckPointShadowEdge();
        CheckPcfWidth();
        CheckToneMapping();
        CheckEveryLightCastsItsShadow();
        checked = true;
        RequestClose();
    }

private:
    CoreEngine::CameraComponent* camera = nullptr;
};

// glTF materials drawn by the real renderer: the sampler's wrap modes reach the GL textures, a single-sided face is
// only seen from its front (also under a mirrored node), a double-sided one is lit alike from both sides.
class GltfMaterialApplication : public CoreEngine::Application {
public:
    explicit GltfMaterialApplication(CoreEngine::ApplicationConfiguration& config) : Application(config) {}
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>(); }

    static std::unique_ptr<CoreEngine::Node> Load(const char* name) {
        const std::string file = (std::filesystem::path(TEST_ASSET_DIR) / "features/gltf" / name).string();
        const auto scene = Model::SceneImporterFactory::Create(Model::SceneImporterFactory::GetSpec(file), GetRenderer()->GetResourceManager())->ImportScene(file.c_str(), 1000);
        assert(scene);
        auto root = CoreEngine::Node::Create("Scene");
        assert(Model::ModelNodeBuilder::Build(*scene, *root, "model"));
        return root;
    }

    void OnInitClient() override {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        cameraTransform = camera.AddComponent<CoreEngine::TransformComponent>();
        camera.AddComponent<CoreEngine::CameraComponent>()->SetOrthographic(1.0f, 0.1f, 20.0f);
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sunTransform = sun.AddComponent<CoreEngine::TransformComponent>();
        sun.AddComponent<CoreEngine::DirectionalLightComponent>();
    }

    // Brightness (r + g + b) of the point seen from the front (+Z) or the back, lit from the camera.
    int RenderAndRead(const glm::vec3& point, bool front) {
        const glm::vec3 forward(0, 0, front ? -1 : 1);
        cameraTransform->SetPosition(point - forward * 5.0f);
        cameraTransform->LookAt(point, glm::vec3(0, 1, 0));
        sunTransform->SetForward(forward, glm::vec3(0, 1, 0));
        GetRenderer()->OnUpdate(0.0f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        unsigned char pixel[4] = {};
        glReadPixels(static_cast<GLint>(viewport.Width / 2), static_cast<GLint>(viewport.Height / 2), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        assert(glGetError() == GL_NO_ERROR);
        return pixel[0] + pixel[1] + pixel[2];
    }

    static glm::ivec2 WrapOf(CoreEngine::Node& root, const std::string& node) {
        const auto* material =
            root.FindChild(node, true)
                ->GetComponent<CoreEngine::MeshMaterialComponent>()
                ->GetMaterialDataAs<CoreEngine::PbrMaterialData>();
        assert(material && material->BaseColorTexture);
        glm::ivec2 wrap(0);
        glBindTexture(GL_TEXTURE_2D, material->BaseColorTexture->GetTextureId());
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrap.x);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrap.y);
        glBindTexture(GL_TEXTURE_2D, 0);
        assert(glGetError() == GL_NO_ERROR);
        return wrap;
    }

    void OnLoopClient() override {
        if (checked) return;
        {
            const auto sides = Load("double_sided.gltf");
            // The triangle is (0,0) (1,0) (0,1) facing +Z; the mirrored one spans x 19..20
            const glm::vec3 single(0.25f, 0.25f, 0), both(10.25f, 0.25f, 0), mirrored(19.75f, 0.25f, 0);
            const int singleFront = RenderAndRead(single, true), singleBack = RenderAndRead(single, false);
            const int bothFront = RenderAndRead(both, true), bothBack = RenderAndRead(both, false);
            const int mirroredFront = RenderAndRead(mirrored, true), mirroredBack = RenderAndRead(mirrored, false);
            std::cout << "  single-sided: front " << singleFront << ", back " << singleBack << "; double-sided: front " << bothFront << ", back " << bothBack
                      << "; mirrored single-sided: front " << mirroredFront << ", back " << mirroredBack << "\n";
            assert(singleFront > 300 && singleBack == 0);
            assert(mirroredFront > 300 && mirroredBack == 0);
            assert(bothFront > 300 && std::abs(bothFront - bothBack) < 10);
        }
        {
            const auto wraps = Load("texture_wrap.gltf");
            for (const std::string image : {"file", "embedded"}) {
                assert(WrapOf(*wraps, image + "_repeat") == glm::ivec2(GL_REPEAT, GL_REPEAT));
                assert(WrapOf(*wraps, image + "_clamp_s") == glm::ivec2(GL_CLAMP_TO_EDGE, GL_REPEAT));
                assert(WrapOf(*wraps, image + "_mirror_t") == glm::ivec2(GL_REPEAT, GL_MIRRORED_REPEAT));
            }
        }
        checked = true;
        RequestClose();
    }

private:
    CoreEngine::TransformComponent* cameraTransform = nullptr;
    CoreEngine::TransformComponent* sunTransform = nullptr;
};

// The color space an image is loaded with: Srgb makes the GPU decode it, Linear gives the shader the stored numbers. One
// file may be both a color and data, so each color space has its own texture.
class TextureColorSpaceApplication : public CoreEngine::Application
{
public:
    explicit TextureColorSpaceApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static GLint FormatOf(const CoreEngine::ITexture* texture)
    {
        assert(texture);
        GLint format = 0;
        glBindTexture(GL_TEXTURE_2D, texture->GetTextureId());
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
        glBindTexture(GL_TEXTURE_2D, 0);
        assert(glGetError() == GL_NO_ERROR);
        return format;
    }

    void OnInitClient() override
    {
        using CoreEngine::TextureColorSpace;
        auto* resources = GltfMaterialApplication::GetRenderer()->GetResourceManager();
        const std::string file = TEST_ASSET_DIR "/features/textures/texture.png";

        CoreEngine::ITexture* stored = resources->CreateTexture(file); // What Phong uses: the numbers of the image
        CoreEngine::ITexture* decoded = resources->CreateTexture(file, TextureColorSpace::Srgb);
        assert(FormatOf(stored) == GL_RGBA8 && FormatOf(decoded) == GL_SRGB8_ALPHA8);
        assert(resources->CreateTexture(file, TextureColorSpace::Linear) == stored);
        assert(resources->CreateTexture(file, TextureColorSpace::Srgb) == decoded);

        // Freeing one leaves the other, and the next request makes a new one
        delete decoded;
        assert(resources->CreateTexture(file) == stored && FormatOf(stored) == GL_RGBA8);
        assert(FormatOf(resources->CreateTexture(file, TextureColorSpace::Srgb)) == GL_SRGB8_ALPHA8);

        std::ifstream stream(file, std::ios::binary);
        const std::vector<unsigned char> bytes{
            std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        const auto size = static_cast<unsigned int>(bytes.size());
        assert(FormatOf(resources->CreateTextureFromMemory(bytes.data(), size)) == GL_RGBA8);
        assert(
            FormatOf(resources->CreateTextureFromMemory(bytes.data(), size, TextureColorSpace::Srgb)) == GL_SRGB8_ALPHA8
        );
        checked = true;
    }

    void OnLoopClient() override { RequestClose(); }
};

// One texture per file, color space and sampler, each really sampled the way it was asked for; and a file whose path has
// letters outside ASCII.
class TextureSamplerApplication : public CoreEngine::Application
{
public:
    explicit TextureSamplerApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static bool HasSampler(
        const CoreEngine::ITexture* texture, GLint wrapS, GLint wrapT, GLint minFilter, GLint magFilter
    )
    {
        assert(texture);
        glBindTexture(GL_TEXTURE_2D, texture->GetTextureId());
        const auto get = [](GLenum name) {
            GLint value = 0;
            glGetTexParameteriv(GL_TEXTURE_2D, name, &value);
            return value;
        };
        const bool isSame = get(GL_TEXTURE_WRAP_S) == wrapS && get(GL_TEXTURE_WRAP_T) == wrapT &&
            get(GL_TEXTURE_MIN_FILTER) == minFilter && get(GL_TEXTURE_MAG_FILTER) == magFilter;
        glBindTexture(GL_TEXTURE_2D, 0);
        assert(glGetError() == GL_NO_ERROR);
        return isSame;
    }

    void OnInitClient() override
    {
        using namespace CoreEngine;
        BaseResourceManager* resources = GltfMaterialApplication::GetRenderer()->GetResourceManager();
        const std::string file = TEST_ASSET_DIR "/features/textures/texture.png";
        const TextureConfiguration clamped(
            WrapMethod::ClampToEdge, WrapMethod::MirroedRepeat, MinFilterMethod::Nearest, MagFilterMethod::Nearest
        );

        const ITexture* repeated = resources->CreateTexture(file);
        const ITexture* sampled = resources->CreateTexture(file, TextureColorSpace::Linear, clamped);
        assert(sampled != repeated);
        assert(HasSampler(sampled, GL_CLAMP_TO_EDGE, GL_MIRRORED_REPEAT, GL_NEAREST, GL_NEAREST));
        assert(HasSampler(repeated, GL_REPEAT, GL_REPEAT, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR));
        assert(resources->CreateTexture(file, TextureColorSpace::Linear, clamped) == sampled);
        assert(resources->CreateTexture(file) == repeated);
        assert(resources->CreateTexture(file, TextureColorSpace::Srgb, clamped) != sampled);

        std::ifstream stream(file, std::ios::binary);
        const std::vector<unsigned char> bytes{
            std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        const ITexture* embedded = resources->CreateTextureFromMemory(
            bytes.data(), static_cast<unsigned int>(bytes.size()), TextureColorSpace::Linear, clamped
        );
        assert(HasSampler(embedded, GL_CLAMP_TO_EDGE, GL_MIRRORED_REPEAT, GL_NEAREST, GL_NEAREST));

        // "ảnh gỗ" in UTF-8, as the Editor and the importers pass it. (A machine whose own code page is UTF-8 opens it
        // even without STBI_WINDOWS_UTF8.)
        const std::filesystem::path folder =
            std::filesystem::temp_directory_path() / std::filesystem::path(u8"ip_\u1EA3nh g\u1ED7");
        std::filesystem::create_directories(folder);
        std::filesystem::copy_file(file, folder / "a.png", std::filesystem::copy_options::overwrite_existing);
        const std::u8string path = (folder / "a.png").u8string();
        const ITexture* named = resources->CreateTexture(std::string(path.begin(), path.end()));
        std::filesystem::remove_all(folder);
        assert(named);
        checked = true;
    }

    void OnLoopClient() override { RequestClose(); }
};

// Normal maps drawn by the real renderer. Every quad of normal_map.gltf has the same constant normal map,
// (0.48, 0.6, 0.64) in tangent space; the normal the shader ends up with is measured from the light it reflects.
class NormalMapApplication : public CoreEngine::Application {
public:
    explicit NormalMapApplication(CoreEngine::ApplicationConfiguration& config) : Application(config) {}
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return GltfMaterialApplication::GetRenderer(); }

    void OnInitClient() override {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        cameraTransform = camera.AddComponent<CoreEngine::TransformComponent>();
        camera.AddComponent<CoreEngine::CameraComponent>()->SetOrthographic(1.0f, 0.1f, 20.0f);
        CoreEngine::ECS::Actor sun = CoreEngine::ECS::CreateActor();
        sunTransform = sun.AddComponent<CoreEngine::TransformComponent>();
        sun.AddComponent<CoreEngine::DirectionalLightComponent>();
    }

    // Lit from +-X, +-Y and +-Z with a white diffuse only, the pixel is max(dot(normal, light), 0): the six of them give
    // the normal back, whose length is 1. PBR gamma encodes that light, and a dielectric reflects about 3% less of it.
    glm::vec3 MeasureNormal(const glm::vec3& point, bool front) {
        const glm::vec3 forward(0, 0, front ? -1 : 1);
        cameraTransform->SetPosition(point - forward * 5.0f);
        cameraTransform->LookAt(point, glm::vec3(0, 1, 0));
        glm::vec3 normal(0);
        for (int axis = 0; axis < 3; ++axis) {
            for (const float side : {1.0f, -1.0f}) {
                glm::vec3 toLight(0);
                toLight[axis] = side;
                sunTransform->SetForward(-toLight, axis == 1 ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0));
                GetRenderer()->OnUpdate(0.0f);
                const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
                unsigned char pixel[4] = {};
                glReadPixels(static_cast<GLint>(viewport.Width / 2), static_cast<GLint>(viewport.Height / 2), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
                assert(glGetError() == GL_NO_ERROR);
                const float light = static_cast<float>(pixel[0]) / 255.0f;
                normal[axis] += side * (isPbr ? std::pow(light, 2.2f) : light);
            }
        }
        return isPbr ? glm::normalize(normal) : normal;
    }

    void Check(const char* name, bool front, const glm::vec3& expected) {
        const CoreEngine::Node* node = root->FindChild(name, true);
        assert(node);
        const glm::vec3 normal = MeasureNormal(glm::vec3(node->GetComponent<CoreEngine::TransformComponent>()->GetModelMatrix()[3]), front);
        const bool matches = glm::length(normal - expected) < 0.03f;
        std::cout << (isPbr ? "  PBR " : "  Phong ") << name << (front ? " (front)" : " (back)") << ": normal "
                  << normal.x << " " << normal.y << " " << normal.z << (matches ? "" : "  <- WRONG") << "\n";
        allMatch = allMatch && matches;
    }

    void OnLoopClient() override {
        if (checked) return;
        const CoreEngine::ColorRGBA ambient = CoreEngine::LightManager::GetInstance().GetAmbient();
        CoreEngine::LightManager::GetInstance().SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
        for (const bool usePbr : {true, false})
        {
            isPbr = usePbr;
            CheckNormals();
        }
        std::cout.flush(); // The table above, even when the assert ends the program
        assert(allMatch);

        CoreEngine::LightManager::GetInstance().SetAmbient(ambient);
        checked = true;
        RequestClose();
    }

    // White without a highlight, with the normal map the file gives. A glTF file opens with PBR materials.
    void SetWhite(CoreEngine::MeshMaterialComponent& component) const
    {
        auto* opened = component.GetMaterialDataAs<CoreEngine::PbrMaterialData>();
        assert(opened);
        opened->Metallic = 0;
        if (isPbr) return;
        const CoreEngine::PbrMaterialData source = *opened;
        auto& phong = component.EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        phong.Specular = CoreEngine::ColorRGBA(0, 0, 0);
        phong.NormalTexture = source.NormalTexture;
        phong.NormalScale = source.NormalScale;
        phong.DoubleSided = source.DoubleSided;
    }

    void CheckNormals()
    {
        root = GltfMaterialApplication::Load("normal_map.gltf");
        root->Traverse([this](CoreEngine::Node& node) {
            if (auto* material = node.GetComponent<CoreEngine::MeshMaterialComponent>()) SetWhite(*material);
        });

        Check("plain", true, {0, 0, 1}); // No normal map: the vertex normal
        Check("upright", true, {0.48f, 0.6f, 0.64f});
        Check("rotated_uv", true, {-0.6f, 0.48f, 0.64f}); // U grows along +Y, V along -X
        Check("mirrored_uv", true, {-0.48f, 0.6f, 0.64f});
        Check("mirrored_node", true, {-0.48f, 0.6f, 0.64f});
        // The back of a double-sided face: the bumps seen from behind, so the whole normal turns around
        Check("double_sided", true, {0.48f, 0.6f, 0.64f});
        Check("double_sided", false, {-0.48f, -0.6f, -0.64f});
        Check("mirrored_double_sided", true, {-0.48f, 0.6f, 0.64f});
        Check("mirrored_double_sided", false, {0.48f, -0.6f, -0.64f});
        Check("half_scale", true, glm::normalize(glm::vec3(0.24f, 0.3f, 0.64f)));
        // The file's own tangents (+Y, bitangent +X) win over the direction of the texture coordinates
        Check("file_tangent", true, {0.6f, 0.48f, 0.64f});
        Check("mirrored_file_tangent", true, {-0.6f, 0.48f, 0.64f});

        // A mesh without tangents ignores its normal map
        root->FindChild("upright", true)->GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) { data.Tangents.clear(); });
        Check("upright", true, {0, 0, 1});
        root.reset();
    }

private:
    CoreEngine::TransformComponent* cameraTransform = nullptr;
    CoreEngine::TransformComponent* sunTransform = nullptr;
    std::unique_ptr<CoreEngine::Node> root;
    bool allMatch = true;
    bool isPbr = false; // The shader being checked
};

// PBR materials drawn by the real renderer: a plane seen from straight above, whose normal, light and material change. The
// expected pixels come from the formulas of the glTF specification (appendix B) written out in full here, times pi: the
// engine's 1 lx shows a white surface as white (DirectionalLightComponent.hpp). The shader uses their simplified forms.
class PbrMaterialApplication : public CoreEngine::Application
{
public:
    explicit PbrMaterialApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer() { return GltfMaterialApplication::GetRenderer(); }

    void OnInitClient() override
    {
        CoreEngine::ECS::Actor viewer = CoreEngine::ECS::CreateActor();
        auto* viewerTransform = viewer.AddComponent<CoreEngine::TransformComponent>();
        viewerTransform->SetPosition(glm::vec3(0, 12, 0));
        viewerTransform->LookAt(glm::vec3(0), glm::vec3(0, 0, -1));
        camera = viewer.AddComponent<CoreEngine::CameraComponent>();
        camera->SetOrthographic(4.0f, 0.1f, 100.0f);

        plane = ShadowApplication::CreateMeshActor(ShadowApplication::CreatePlane(10), glm::vec3(0));
        plane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.TextureCoordinates.assign(data.Positions.size(), glm::vec2(0.5f));
            data.Colors.assign(data.Positions.size(), CoreEngine::ColorRGBA(0.25f, 0.5f, 1.0f));
        });

        CoreEngine::ECS::Actor lamp = CoreEngine::ECS::CreateActor();
        sunTransform = lamp.AddComponent<CoreEngine::TransformComponent>();
        sun = lamp.AddComponent<CoreEngine::DirectionalLightComponent>();
        CoreEngine::LightManager::GetInstance().SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
    }

    // A new material on the plane: a rough white dielectric.
    CoreEngine::PbrMaterialData& ResetMaterial()
    {
        auto& material =
            plane.GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PbrMaterialData>();
        material.Metallic = 0.0f;
        return material;
    }

    void SetNormal(const glm::vec3& normal)
    {
        plane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([&](CoreEngine::MeshData& data) {
            data.Normals.assign(data.Positions.size(), normal);
        });
    }

    void SetSun(const glm::vec3& toLight, float intensity)
    {
        sunTransform->SetForward(-toLight, std::abs(toLight.y) > 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0));
        sun->Intensity = intensity;
    }

    glm::ivec3 RenderAndRead(const glm::vec3& world = glm::vec3(0)) const
    {
        GetRenderer()->OnUpdate(0.0f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const glm::vec3 screen = glm::project(
            world,
            camera->GetViewMatrix(),
            camera->GetProjectionMatrix(),
            glm::vec4(0, 0, viewport.Width, viewport.Height)
        );
        unsigned char pixel[4] = {};
        glReadPixels(
            static_cast<GLint>(screen.x), static_cast<GLint>(screen.y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel
        );
        assert(glGetError() == GL_NO_ERROR);
        return {pixel[0], pixel[1], pixel[2]};
    }

    static glm::ivec3 Encode(const glm::vec3& light)
    {
        return glm::ivec3(glm::round(glm::pow(glm::clamp(light, 0.0f, 1.0f), glm::vec3(1 / 2.2f)) * 255.0f));
    }

    static float DecodeSrgb(int value)
    {
        const float encoded = static_cast<float>(value) / 255.0f;
        return encoded <= 0.04045f ? encoded / 12.92f : std::pow((encoded + 0.055f) / 1.055f, 2.4f);
    }

    // The light the surface sends to the camera (straight above) from a light of 1 lx.
    static glm::vec3 Reflect(
        const glm::vec3& base, float metallic, float roughness, const glm::vec3& normal, const glm::vec3& toLight
    )
    {
        const float pi = glm::pi<float>();
        const glm::vec3 view(0, 1, 0), half = glm::normalize(toLight + view);
        const float cosLight = glm::dot(normal, toLight), cosView = glm::dot(normal, view);
        const float alpha2 = std::pow(roughness, 4.0f);

        const float cosHalf = glm::dot(normal, half);
        const float distribution = alpha2 / (pi * std::pow(cosHalf * cosHalf * (alpha2 - 1.0f) + 1.0f, 2.0f));
        const auto lambda = [&](float cosine) {
            return (std::sqrt(1.0f + alpha2 * (1.0f - cosine * cosine) / (cosine * cosine)) - 1.0f) / 2.0f;
        };
        const float masking = 1.0f / (1.0f + lambda(cosLight) + lambda(cosView));
        const glm::vec3 specular(distribution * masking / (4.0f * cosLight * cosView));

        const float grazing = std::pow(1.0f - glm::dot(view, half), 5.0f);
        const glm::vec3 dielectric = glm::mix(base / pi, specular, 0.04f + 0.96f * grazing);
        const glm::vec3 metal = specular * (base + (1.0f - base) * grazing);
        return pi * cosLight * glm::mix(dielectric, metal, metallic);
    }

    void Check(const std::string& name, const glm::ivec3& pixel, const glm::ivec3& expected)
    {
        const glm::ivec3 difference = glm::abs(pixel - expected);
        const bool matches = std::max({difference.r, difference.g, difference.b}) <= 2;
        std::cout << "  " << name << ": " << pixel.r << " " << pixel.g << " " << pixel.b << ", expected " << expected.r
                  << " " << expected.g << " " << expected.b << (matches ? "" : "  <- WRONG") << "\n";
        allMatch = allMatch && matches;
    }

    // Values computed by hand, with the light, the camera and the normal in one line: D * pi = 1 / alpha^2, G2 = 1.
    void CheckByHand()
    {
        const glm::vec3 up(0, 1, 0);
        SetNormal(up);
        SetSun(up, 1.0f);
        ResetMaterial(); // 0.96 * 1 + 0.04 * 1 / 4 = 0.97
        Check("white dielectric, 1 lx", RenderAndRead(), glm::ivec3(251));
        CoreEngine::PbrMaterialData& black = ResetMaterial(); // 0.04 * 16 / 4 = 0.16
        black.BaseColor = CoreEngine::ColorRGBA(0, 0, 0);
        black.Roughness = 0.5f;
        Check("black dielectric, roughness 0.5", RenderAndRead(), glm::ivec3(111));
        CoreEngine::PbrMaterialData& metal = ResetMaterial(); // 0.5 * 1 / 4 = 0.125
        metal.BaseColor = CoreEngine::ColorRGBA(0.5f, 0.5f, 0.5f);
        metal.Metallic = 1.0f;
        Check("grey metal, roughness 1", RenderAndRead(), glm::ivec3(99));
    }

    void CheckReflection()
    {
        const glm::vec3 base(0.8f, 0.3f, 0.1f);
        struct Case
        {
            const char* Name;
            glm::vec3 Normal, ToLight;
        };
        const Case cases[] = {
            {"straight", {0, 1, 0}, {0, 1, 0}},
            {"light at 60 degrees", {0, 1, 0}, glm::normalize(glm::vec3(std::sqrt(3.0f), 1, 0))},
            {"seen at 45 degrees", glm::normalize(glm::vec3(1, 1, 0)), glm::normalize(glm::vec3(2, 0.3f, 0.5f))},
            {"grazing", glm::normalize(glm::vec3(3, 0.6f, 0)), glm::normalize(glm::vec3(1, -0.9f, 0))}};
        for (const Case& test : cases)
        {
            SetNormal(test.Normal);
            for (const float metallic : {0.0f, 0.5f, 1.0f})
            {
                for (const float roughness : {0.1f, 0.3f, 0.6f, 1.0f})
                {
                    // As strong a light as it takes for the brightest channel to be 0.5
                    const glm::vec3 reflected = Reflect(base, metallic, roughness, test.Normal, test.ToLight);
                    const float intensity = 0.5f / std::max({reflected.r, reflected.g, reflected.b});
                    SetSun(test.ToLight, intensity);
                    CoreEngine::PbrMaterialData& material = ResetMaterial();
                    material.BaseColor = CoreEngine::ColorRGBA(base.r, base.g, base.b);
                    material.Metallic = metallic;
                    material.Roughness = roughness;
                    std::ostringstream name;
                    name << test.Name << ", metallic " << metallic << ", roughness " << roughness;
                    Check(name.str(), RenderAndRead(), Encode(reflected * intensity));
                }
            }
        }
        SetNormal(glm::vec3(0, 1, 0));
    }

    // A texture of one pixel, from an uncompressed TGA image.
    static CoreEngine::ITexture* CreateTexture(const glm::ivec4& color, CoreEngine::TextureColorSpace colorSpace)
    {
        std::vector<unsigned char> image(18, 0);
        image[2] = 2;                  // True color
        image[12] = image[14] = 1;     // Width and height
        image[16] = 32, image[17] = 8; // Bits per pixel, and how many of them are alpha
        for (const int channel : {color.b, color.g, color.r, color.a})
        {
            image.push_back(static_cast<unsigned char>(channel));
        }
        CoreEngine::ITexture* texture = GetRenderer()->GetResourceManager()->CreateTextureFromMemory(
            image.data(), static_cast<unsigned int>(image.size()), colorSpace
        );
        assert(texture);
        return texture;
    }

    void CheckTextures()
    {
        using CoreEngine::TextureColorSpace;
        const glm::vec3 up(0, 1, 0);
        SetSun(up, 1.0f);

        CoreEngine::PbrMaterialData& colored = ResetMaterial();
        colored.BaseColor = CoreEngine::ColorRGBA(1.0f, 0.5f, 1.0f);
        colored.BaseColorTexture = CreateTexture({128, 200, 60, 255}, TextureColorSpace::Srgb);
        const glm::vec3 base(DecodeSrgb(128), 0.5f * DecodeSrgb(200), DecodeSrgb(60));
        Check("base color texture", RenderAndRead(), Encode(Reflect(base, 0.0f, 1.0f, up, up)));
        colored.UseVertexColor = true;
        const glm::vec3 vertexColored = base * glm::vec3(0.25f, 0.5f, 1.0f);
        Check("and vertex color", RenderAndRead(), Encode(Reflect(vertexColored, 0.0f, 1.0f, up, up)));

        // Roughness in green and metallic in blue, each times its factor; red isn't used
        CoreEngine::PbrMaterialData& mapped = ResetMaterial();
        mapped.BaseColor = CoreEngine::ColorRGBA(0.6f, 0.2f, 0.1f);
        mapped.Metallic = 0.5f;
        mapped.Roughness = 0.8f;
        mapped.MetallicRoughnessTexture = CreateTexture({10, 204, 153, 255}, TextureColorSpace::Linear);
        sun->Intensity = 0.5f;
        const glm::vec3 reflected = Reflect({0.6f, 0.2f, 0.1f}, 0.5f * 0.6f, 0.8f * 0.8f, up, up);
        Check("metallic roughness texture", RenderAndRead(), Encode(0.5f * reflected));

        // (0.48, 0.6, 0.64) in tangent space, U along +X and V along -Z; the scale halves X and Y
        plane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.Tangents.assign(data.Positions.size(), glm::vec4(1, 0, 0, 1));
        });
        CoreEngine::PbrMaterialData& bumped = ResetMaterial();
        bumped.NormalTexture = CreateTexture({189, 204, 209, 255}, TextureColorSpace::Linear);
        bumped.NormalScale = 0.5f;
        sun->Intensity = 1.0f;
        const glm::vec3 stored = glm::vec3(189, 204, 209) / 255.0f * 2.0f - 1.0f;
        const glm::vec3 bent = glm::normalize(glm::vec3(0.5f * stored.x, stored.z, -0.5f * stored.y));
        Check("normal texture", RenderAndRead(), Encode(Reflect(glm::vec3(1), 0.0f, 1.0f, bent, up)));
    }

    // The ambient is a light of one color from everywhere (stored gamma encoded, as the Editor shows it): a white surface
    // shows that color, a metal its own color times it. The occlusion texture (red) only takes away the ambient.
    void CheckAmbientAndEmissive()
    {
        using CoreEngine::TextureColorSpace;
        const glm::vec3 up(0, 1, 0);
        auto& lights = CoreEngine::LightManager::GetInstance();
        lights.SetAmbient(CoreEngine::ColorRGBA(0.5f, 0.25f, 1.0f));
        const glm::vec3 ambient = glm::pow(glm::vec3(0.5f, 0.25f, 1.0f), glm::vec3(2.2f));
        SetSun(up, 0.0f);

        CoreEngine::PbrMaterialData& white = ResetMaterial();
        Check("white in the ambient", RenderAndRead(), glm::ivec3(128, 64, 255));
        white.OcclusionTexture = CreateTexture({51, 255, 255, 255}, TextureColorSpace::Linear);
        Check("occlusion", RenderAndRead(), Encode(0.2f * ambient));
        white.OcclusionStrength = 0.5f;
        Check("half the occlusion", RenderAndRead(), Encode(0.6f * ambient));
        lights.SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
        SetSun(up, 1.0f);
        Check("occlusion leaves the light alone", RenderAndRead(), glm::ivec3(251));
        SetSun(up, 0.0f);
        lights.SetAmbient(CoreEngine::ColorRGBA(0.5f, 0.25f, 1.0f));

        CoreEngine::PbrMaterialData& metal = ResetMaterial();
        metal.BaseColor = CoreEngine::ColorRGBA(0.9f, 0.5f, 0.2f);
        metal.Metallic = 1.0f;
        metal.Roughness = 0.2f;
        Check("metal in the ambient", RenderAndRead(), Encode(glm::vec3(0.9f, 0.5f, 0.2f) * ambient));
        lights.SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));

        CoreEngine::PbrMaterialData& glowing = ResetMaterial();
        glowing.Emissive = CoreEngine::ColorRGBA(0.5f, 0.2f, 1.0f);
        Check("emissive", RenderAndRead(), Encode({0.5f, 0.2f, 1.0f}));
        glowing.EmissiveStrength = 0.5f;
        Check("half the emissive strength", RenderAndRead(), Encode({0.25f, 0.1f, 0.5f}));
        glowing.EmissiveStrength = 1.0f;
        glowing.EmissiveTexture = CreateTexture({128, 255, 40, 255}, TextureColorSpace::Srgb);
        Check("emissive texture", RenderAndRead(), Encode({0.5f * DecodeSrgb(128), 0.2f, DecodeSrgb(40)}));
    }

    // Exposure (x 2^EV) and Reinhard (x / (1 + x)) work on the light, before it is encoded.
    void CheckDisplay()
    {
        ResetMaterial();
        SetSun(glm::vec3(0, 1, 0), 1.0f);
        camera->SetExposure(-1.0f);
        Check("-1 EV", RenderAndRead(), Encode(glm::vec3(0.97f / 2.0f)));
        CoreEngine::LightManager::GetInstance().SetToneMapping(CoreEngine::ToneMappingSpec::Reinhard);
        camera->SetExposure(0.0f);
        Check("Reinhard", RenderAndRead(), Encode(glm::vec3(0.97f / 1.97f)));
        CoreEngine::LightManager::GetInstance().SetToneMapping(CoreEngine::ToneMappingSpec::None);
    }

    void CheckSurface()
    {
        const glm::vec3 up(0, 1, 0);
        SetSun(up, 1.0f);
        CoreEngine::PbrMaterialData& material = ResetMaterial();

        // The normal of the back of a face points away from the camera: only a double-sided material turns it around
        SetNormal(-up);
        Check("back of a single-sided face", RenderAndRead(), glm::ivec3(0));
        material.DoubleSided = true;
        Check("back of a double-sided face", RenderAndRead(), glm::ivec3(251));

        // Without normals: the base color, unlit
        material.BaseColor = CoreEngine::ColorRGBA(0.5f, 0.2f, 0.1f, 0.4f);
        plane.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.Normals.clear();
        });
        Check("no normals", RenderAndRead(), Encode({0.5f, 0.2f, 0.1f}));
        material.AlphaCutoff = 0.3f;
        Check("alpha above the cutoff", RenderAndRead(), Encode({0.5f, 0.2f, 0.1f}));
        material.AlphaCutoff = 0.5f;
        Check("alpha below the cutoff", RenderAndRead(), glm::ivec3(0));
        SetNormal(up);
    }

    // Unlit: the base color as it is, whatever the lights, the exposure and the other factors are.
    void CheckUnlit()
    {
        using CoreEngine::TextureColorSpace;
        const glm::vec3 up(0, 1, 0);
        auto& lights = CoreEngine::LightManager::GetInstance();
        lights.SetAmbient(CoreEngine::ColorRGBA(0.5f, 0.25f, 1.0f));
        camera->SetExposure(-1.0f);
        SetSun(up, 5.0f);

        CoreEngine::PbrMaterialData& material = ResetMaterial();
        material.Unlit = true;
        material.BaseColor = CoreEngine::ColorRGBA(0.5f, 0.2f, 0.1f, 0.4f);
        material.Metallic = 1.0f;
        material.Emissive = CoreEngine::ColorRGBA(1, 1, 1);
        Check("unlit", RenderAndRead(), Encode({0.5f, 0.2f, 0.1f}));
        SetNormal(-up);
        Check("unlit, back of a face", RenderAndRead(), Encode({0.5f, 0.2f, 0.1f}));
        SetNormal(up);

        material.BaseColorTexture = CreateTexture({128, 200, 60, 255}, TextureColorSpace::Srgb);
        material.UseVertexColor = true;
        const glm::vec3 base = glm::vec3(0.5f, 0.2f, 0.1f) * glm::vec3(0.25f, 0.5f, 1.0f) *
            glm::vec3(DecodeSrgb(128), DecodeSrgb(200), DecodeSrgb(60));
        Check("unlit texture and vertex color", RenderAndRead(), Encode(base));
        material.AlphaCutoff = 0.5f;
        Check("unlit alpha below the cutoff", RenderAndRead(), glm::ivec3(0));

        camera->SetExposure(0.0f);
        lights.SetAmbient(CoreEngine::ColorRGBA(0, 0, 0));
    }

    // A cube above the plane and a light at 45 degrees: its shadow is around (2, 0, 0). It darkens the PBR plane with every
    // filter, and a cube below its alpha cutoff casts none.
    void CheckShadows()
    {
        using CoreEngine::SoftShadowSpec;
        const glm::vec3 inShadow(2, 0, 0);
        ResetMaterial();
        CoreEngine::ECS::Actor cube =
            ShadowApplication::CreateMeshActor(ShadowApplication::CreateCube(0.5f), glm::vec3(0, 2, 0));
        auto& material =
            cube.GetComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PbrMaterialData>();
        SetSun(glm::normalize(glm::vec3(-1, 1, 0)), 1.0f);
        auto& lights = CoreEngine::LightManager::GetInstance();
        const CoreEngine::ShadowSettings before = lights.GetShadowSettings();
        const int lit = RenderAndRead(inShadow).r;
        sun->CastShadows = true;

        const auto check = [&](const std::string& name, bool shadowed) {
            const int red = RenderAndRead(inShadow).r;
            const bool matches = lit > 60 && (shadowed ? red == 0 : red == lit);
            std::cout << "  " << name << ": " << red << ", lit " << lit << (matches ? "" : "  <- WRONG") << "\n";
            allMatch = allMatch && matches;
        };
        for (const SoftShadowSpec spec : {SoftShadowSpec::Hard, SoftShadowSpec::PCF, SoftShadowSpec::Hard})
        {
            CoreEngine::ShadowSettings settings = before;
            settings.SoftShadow = spec;
            lights.SetShadowSettings(settings);
            check(spec == SoftShadowSpec::Hard ? "shadow, Hard" : "shadow, PCF", true);
        }
        GetRenderer()->SetSoftShadowStrategy(
            GetRenderer()->GetPlatform()->CreateSoftShadowStrategy(SoftShadowSpec::PCF)
        );
        check("shadow, a strategy of the client", true);
        GetRenderer()->SetSoftShadowStrategy(nullptr);
        lights.SetShadowSettings(before);

        material.AlphaCutoff = 0.5f;
        check("shadow of a cube above its alpha cutoff", true);
        material.BaseColor.Alpha = 0.2f;
        check("shadow of a cube below its alpha cutoff", false);
        material.BaseColor.Alpha = 1.0f;
        material.BaseColorTexture = CreateTexture({255, 255, 255, 60}, CoreEngine::TextureColorSpace::Srgb);
        cube.GetComponent<CoreEngine::MeshComponent>()->EditMeshData([](CoreEngine::MeshData& data) {
            data.TextureCoordinates.assign(data.Positions.size(), glm::vec2(0.5f));
        });
        check("shadow of a cube whose texture is below its alpha cutoff", false);
        sun->CastShadows = false;
        cube.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
    }

    void OnLoopClient() override
    {
        if (checked) return;
        CheckByHand();
        CheckReflection();
        CheckTextures();
        CheckAmbientAndEmissive();
        CheckDisplay();
        CheckSurface();
        CheckUnlit();
        CheckShadows();
        std::cout.flush(); // The table above, even when the assert ends the program
        assert(allMatch);
        checked = true;
        RequestClose();
    }

private:
    CoreEngine::CameraComponent* camera = nullptr;
    CoreEngine::ECS::Actor plane;
    CoreEngine::TransformComponent* sunTransform = nullptr;
    CoreEngine::DirectionalLightComponent* sun = nullptr;
    bool allMatch = true;
};

int main() {
    ExitOnFailure();
    // The debug build of wxWidgets also reports its failed checks in a dialog
    wxSetAssertHandler([](const wxString& file, int line, const wxString& function, const wxString& condition, const wxString& message) {
        std::cerr << file.utf8_string() << ":" << line << ": wxWidgets check failed in " << function.utf8_string() << ": " << condition.utf8_string() << " " << message.utf8_string() << "\n";
        std::abort();
    });
    // Recreating the application exercises wxApp, renderer and GL resource lifetimes.
    for (int run = 0; run < 2; ++run) {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx integration check"};
        config.MaxFPS = 100;
        auto* window = new TrackingWindow();
        config.WindowPlatformSpec = CoreEngine::WindowPlatformSpec::Injection;
        config.InjectedWindow = window;
        InputApplication app(config, window, run == 1);
        app.Run();
        assert(app.frames == 3 && app.stopped);
    }

    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx shadow check"};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        ShadowApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx light check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        LightApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx glTF material check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        GltfMaterialApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx texture color space check"};
        TextureColorSpaceApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx texture sampler check"};
        TextureSamplerApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx normal map check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        NormalMapApplication app(config);
        app.Run();
        assert(app.checked);
    }
    {
        CoreEngine::ApplicationConfiguration config{320, 240, "wx PBR material check"};
        config.RendererConfig.ClearBufferColor = {0, 0, 0, 1};
        config.RendererConfig.DepthOptions.Enabled = true;
        config.RendererConfig.DepthOptions.PassFunc = CoreEngine::DepthPassFunc::Less;
        config.RendererConfig.DepthOptions.Operation = CoreEngine::DepthOperation::ReadAndWrite;
        PbrMaterialApplication app(config);
        app.Run();
        assert(app.checked);
    }
    std::cout << "wx application/input/resize/embedded texture/close/shadow/light/glTF material/texture color space/"
                 "texture sampler/normal map/PBR material integration PASS\n";
}
