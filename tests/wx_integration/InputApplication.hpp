#pragma once
#include "../ActiveAssert.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <Camera/OrbitCamera/OrbitCameraController.hpp>
#include <ECS/SystemManager.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpModelImporter.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Window/Wx/WxWindow.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <wx/glcanvas.h>
#include <wx/wx.h>
#include <memory>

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
            CheckNoJumpAfterFocusLoss();
        } else {
            CheckDoubleClickPresses();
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
        const auto x = static_cast<GLint>(viewport.Width / 4), y = static_cast<GLint>(viewport.Height / 4);
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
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
    // The position from before the focus was lost is forgotten: the first move after it has nothing to be measured from.
    void CheckNoJumpAfterFocusLoss()
    {
        wxMouseEvent move(wxEVT_MOTION);
        move.SetPosition({200, 100});
        canvas->GetEventHandler()->ProcessEvent(move);
        assert(GetInput().MouseInput->GetDeltaX() == 0 && GetInput().MouseInput->GetDeltaY() == 0);
        move.SetPosition({203, 101});
        canvas->GetEventHandler()->ProcessEvent(move);
        assert(GetInput().MouseInput->GetDeltaX() == 3 && GetInput().MouseInput->GetDeltaY() == 1);
    }

    // Windows sends the second press of a fast double click as a double-click event: it is a press all the same.
    void CheckDoubleClickPresses()
    {
        using CoreEngine::MouseButton;
        const std::pair<wxEventType, MouseButton> buttons[] = {
            {wxEVT_LEFT_DCLICK, MouseButton::ButtonLeft},
            {wxEVT_RIGHT_DCLICK, MouseButton::ButtonRight},
            {wxEVT_MIDDLE_DCLICK, MouseButton::ButtonMiddle},
        };
        for (const auto& [type, button] : buttons)
        {
            wxMouseEvent press(type);
            press.SetPosition({10, 10});
            canvas->GetEventHandler()->ProcessEvent(press);
            assert(GetInput().MouseInput->CheckIsHeld(button));
            wxMouseEvent release(
                type == wxEVT_LEFT_DCLICK ? wxEVT_LEFT_UP
                    : type == wxEVT_RIGHT_DCLICK
                    ? wxEVT_RIGHT_UP
                    : wxEVT_MIDDLE_UP
            );
            release.SetPosition({10, 10});
            canvas->GetEventHandler()->ProcessEvent(release);
        }
    }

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
