#pragma once
#include "../../ActiveAssert.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <wx/glcanvas.h>
#include <wx/wx.h>
#include <cmath>
#include <iostream>

// A red square of 2 x 2 in front of an orthographic camera 4 high, on blue: whatever the size of the window, it is a
// square half the viewport high in the middle of the picture. The window is resized for real (frame and canvas, down to
// 1 x 1 and 0 x 0), then the camera is taken away in the ways a scene can lose it.
class ResizeApplication : public CoreEngine::Application
{
public:
    explicit ResizeApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    void OnInitClient() override
    {
        mFrame = static_cast<wxFrame*>(wxTopLevelWindows.GetFirst()->GetData());
        mCanvas = dynamic_cast<wxGLCanvas*>(mFrame->GetChildren().GetFirst()->GetData());
        assert(mCanvas != nullptr);

        mFirst = CreateCamera(4.f);
        CoreEngine::CameraManager::GetInstance().SetMainCamera(mFirst.GetID());

        CoreEngine::MeshData quad;
        quad.Positions = {{-1.f, -1.f, 0.f}, {1.f, -1.f, 0.f}, {1.f, 1.f, 0.f}, {-1.f, 1.f, 0.f}};
        quad.Colors.assign(4, CoreEngine::ColorRGBA(1.f, 0.f, 0.f));
        quad.Indices = {0, 1, 2, 0, 2, 3};
        mQuad = CoreEngine::ECS::CreateActor();
        mQuad.AddComponent<CoreEngine::MeshComponent>(std::move(quad));

        GetEventDispatcher()->AddEventListener<CoreEngine::WindowResizeEventContext>([this](const auto& event) {
            mEventWidth = event.GetWidth();
            mEventHeight = event.GetHeight();
            return false;
        });
    }

    // One step a frame: the framebuffer of the window has its new size in the frame after the resize.
    void OnLoopClient() override
    {
        switch (++mStep)
        {
        case 1:
            CheckPicture(320, 240);
            mFrame->SetClientSize(480, 240); // Wider
            break;
        case 2:
            CheckPicture(480, 240);
            mFrame->SetClientSize(200, 150); // Smaller both ways
            break;
        case 3:
            CheckPicture(200, 150);
            mFrame->SetClientSize(300, 360); // Taller than wide, larger than it ever was
            break;
        case 4:
            CheckPicture(300, 360);
            mCanvas->SetSize(1, 1); // The frame itself can't get that small
            break;
        case 5:
            CheckOnePixel();
            mCanvas->SetSize(0, 0);
            break;
        case 6:
            CheckNoPixel();
            mCanvas->SetSize(400, 300);
            mFrame->SetClientSize(400, 300);
            break;
        case 7:
            CheckPicture(400, 300);
            CheckWithoutCameras();
            checked = true;
            RequestClose();
            break;
        default: break;
        }
    }

private:
    static CoreEngine::RendererSystem* GetRenderer()
    {
        return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>();
    }

    static CoreEngine::ECS::Actor CreateCamera(float height)
    {
        CoreEngine::ECS::Actor camera = CoreEngine::ECS::CreateActor();
        camera.AddComponent<CoreEngine::TransformComponent>()->SetPosition(glm::vec3(0, 0, 5));
        camera.AddComponent<CoreEngine::CameraComponent>()->SetOrthographic(height, 0.1f, 50.f);
        return camera;
    }

    static float GetAspectRatio(const CoreEngine::ECS::Actor& camera)
    {
        return camera.GetComponent<CoreEngine::CameraComponent>()->GetAspectRatio();
    }

    // Red (true) or blue at the pixel of the last frame.
    static bool IsRed(float x, float y)
    {
        unsigned char pixel[4] = {};
        glReadPixels(static_cast<GLint>(x), static_cast<GLint>(y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        assert(glGetError() == GL_NO_ERROR);
        const bool red = pixel[0] > 240 && pixel[1] < 15 && pixel[2] < 15;
        const bool blue = pixel[0] < 15 && pixel[1] < 15 && pixel[2] > 240;
        assert(red || blue);
        return red;
    }

    // The red square is side of the viewport's height wide and high, in the middle.
    void ExpectSquare(float side) const
    {
        GetRenderer()->OnUpdate(0.f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const float x = static_cast<float>(viewport.Width) * 0.5f;
        const float y = static_cast<float>(viewport.Height) * 0.5f;
        const float inside = static_cast<float>(viewport.Height) * side * 0.4f;
        const float outside = static_cast<float>(viewport.Height) * side * 0.6f;
        assert(IsRed(x, y));
        for (const float sign : {-1.f, 1.f})
        {
            assert(IsRed(x + sign * inside, y + inside) && IsRed(x + sign * inside, y - inside));
            assert(!IsRed(x + sign * outside, y) && !IsRed(x, y + sign * outside));
        }
    }

    void CheckPicture(unsigned int width, unsigned int height) const
    {
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const wxSize size = mCanvas->GetClientSize();
        std::cout << "  resize: canvas " << size.x << " x " << size.y << ", viewport " << viewport.Width << " x "
                  << viewport.Height << "\n";
        assert(size.x == static_cast<int>(width) && size.y == static_cast<int>(height));
        const double scale = mCanvas->GetContentScaleFactor();
        assert(viewport.Width == static_cast<unsigned int>(width * scale));
        assert(viewport.Height == static_cast<unsigned int>(height * scale));
        ExpectSquare(0.5f);
        assert(std::abs(GetAspectRatio(mFirst) - static_cast<float>(width) / static_cast<float>(height)) < 1e-4f);
    }

    // One pixel. A camera 1 high sees only the square, which then covers the pixel and every sample of it.
    void CheckOnePixel() const
    {
        auto* camera = mFirst.GetComponent<CoreEngine::CameraComponent>();
        camera->SetOrthographic(1.f, 0.1f, 50.f);
        GetRenderer()->OnUpdate(0.f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        assert(viewport.Width == 1 && viewport.Height == 1 && mEventWidth == 1 && mEventHeight == 1);
        assert(IsRed(0, 0));
        assert(std::abs(GetAspectRatio(mFirst) - 1.f) < 1e-4f);
        camera->SetOrthographic(4.f, 0.1f, 50.f);
    }

    // The client hears of the size without a pixel; the renderer keeps the last viewport and aspect ratio it can draw.
    void CheckNoPixel() const
    {
        GetRenderer()->OnUpdate(0.f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        assert(mEventWidth == 0 && mEventHeight == 0);
        assert(viewport.Width == 1 && viewport.Height == 1);
        assert(std::abs(GetAspectRatio(mFirst) - 1.f) < 1e-4f);
        assert(glGetError() == GL_NO_ERROR);
    }

    // Without a camera the view is the clip cube, which the 2 x 2 square fills: nothing of the camera that is gone may
    // stay in the shader.
    void CheckWithoutCameras()
    {
        CoreEngine::ECS::Actor second = CreateCamera(8.f); // Sees the square a quarter of the viewport high
        ExpectSquare(0.5f);

        mFirst.GetComponent<CoreEngine::CameraComponent>()->SetEnabled(false);
        ExpectSquare(0.25f);
        mFirst.GetComponent<CoreEngine::CameraComponent>()->SetEnabled(true);
        ExpectSquare(0.5f);
        CoreEngine::ECS::DestroyActor(mFirst);
        ExpectSquare(0.25f);

        CoreEngine::ECS::DestroyActor(second);
        GetRenderer()->OnUpdate(0.f);
        assert(IsRed(1, 1) && IsRed(398, 298) && IsRed(200, 150));

        // Nothing left to draw: the last picture doesn't stay
        CoreEngine::ECS::DestroyActor(mQuad);
        GetRenderer()->OnUpdate(0.f);
        assert(!IsRed(1, 1) && !IsRed(200, 150));
    }

    wxFrame* mFrame = nullptr;
    wxGLCanvas* mCanvas = nullptr;
    CoreEngine::ECS::Actor mFirst, mQuad;
    unsigned int mEventWidth = 0, mEventHeight = 0;
    int mStep = 0;
};
