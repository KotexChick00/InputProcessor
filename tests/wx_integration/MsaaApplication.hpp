#pragma once
#include "../ActiveAssert.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <iostream>
#include <vector>

// A white triangle with slanted edges on black. With multisampling a pixel the edge crosses is partly white (the
// average of its samples), without it every pixel is either black or white.
class MsaaApplication : public CoreEngine::Application
{
public:
    explicit MsaaApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer()
    {
        return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>();
    }

    void OnInitClient() override
    {
        CoreEngine::MeshData triangle;
        triangle.Positions = {{-0.8f, -0.8f, 0.f}, {0.8f, -0.6f, 0.f}, {-0.6f, 0.8f, 0.f}};
        triangle.Colors.assign(3, CoreEngine::ColorRGBA(1.f, 1.f, 1.f));
        CoreEngine::ECS::CreateActor().AddComponent<CoreEngine::MeshComponent>(std::move(triangle));
    }

    void OnLoopClient() override
    {
        const auto full = GetRenderer()->GetConfig().ViewPortOptions;

        CheckEdges("the default configuration", true);
        SetTarget(1, full.Width, full.Height);
        CheckEdges("1 sample", false);
        SetTarget(4, full.Width, full.Height);
        CheckEdges("4 samples again", true);
        // The multisample target follows the viewport, smaller and larger again
        SetTarget(4, full.Width / 2, full.Height / 2);
        CheckEdges("half the viewport", true);
        SetTarget(4, full.Width, full.Height);
        CheckEdges("the whole viewport", true);
        // More samples than the GPU has: as many as it has
        SetTarget(1024, full.Width, full.Height);
        CheckEdges("1024 samples", true);

        checked = true;
        RequestClose();
    }

private:
    void SetTarget(unsigned int sampleCount, unsigned int width, unsigned int height) const
    {
        CoreEngine::RendererConfiguration config = GetRenderer()->GetConfig();
        config.SampleCount = sampleCount;
        config.ViewPortOptions.Width = width;
        config.ViewPortOptions.Height = height;
        GetRenderer()->Config(config);
    }

    void CheckEdges(const char* what, bool smooth) const
    {
        GetRenderer()->OnUpdate(0.f);

        // The frame ends up in the window's framebuffer, which is bound again
        GLint drawFramebuffer = -1;
        GLint readFramebuffer = -1;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFramebuffer);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
        assert(drawFramebuffer == 0 && readFramebuffer == 0);

        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        std::vector<unsigned char> pixels(static_cast<size_t>(viewport.Width) * viewport.Height * 4);
        glReadPixels(
            0,
            0,
            static_cast<GLsizei>(viewport.Width),
            static_cast<GLsizei>(viewport.Height),
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixels.data()
        );
        assert(glGetError() == GL_NO_ERROR);

        int white = 0;
        int partly = 0;
        for (size_t index = 0; index < pixels.size(); index += 4)
        {
            white += pixels[index] > 235 ? 1 : 0;
            partly += pixels[index] > 20 && pixels[index] <= 235 ? 1 : 0;
        }
        std::cout << "  msaa, " << what << ": " << partly << " partly covered pixels, " << white << " white\n"
                  << std::flush;
        assert(white > 1000); // The triangle is drawn
        assert(smooth ? partly > 50 : partly == 0);
    }
};
