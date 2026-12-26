#pragma once
#include "../../ActiveAssert.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PbrMaterialData.hpp>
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
        mTriangle = CoreEngine::ECS::CreateActor();
        mTriangle.AddComponent<CoreEngine::MeshComponent>(std::move(triangle));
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

        SetTarget(4, full.Width, full.Height);
        mTriangle.GetComponent<CoreEngine::MeshComponent>()->SetEnabled(false);
        CheckCutout();

        checked = true;
        RequestClose();
    }

private:
    CoreEngine::ECS::Actor mTriangle;

    // The edge an alpha cutoff cuts inside a mesh: a quad over the whole window whose vertex alpha falls below the
    // cutoff along a slanted line. Each pixel runs the shader once, so the discard alone leaves the edge jagged.
    void CheckCutout() const
    {
        CoreEngine::MeshData quad;
        quad.Positions = {{-1.f, -1.f, 0.f}, {1.f, -1.f, 0.f}, {1.f, 1.f, 0.f}, {-1.f, 1.f, 0.f}};
        for (const auto& position : quad.Positions)
        {
            quad.Colors.emplace_back(1.f, 1.f, 1.f, 0.5f + 0.3f * position.x + 0.15f * position.y);
        }
        quad.Indices = {0, 1, 2, 0, 2, 3};
        CoreEngine::ECS::Actor actor = CoreEngine::ECS::CreateActor();
        actor.AddComponent<CoreEngine::MeshComponent>(std::move(quad));
        auto* material = actor.AddComponent<CoreEngine::MeshMaterialComponent>();

        const auto full = GetRenderer()->GetConfig().ViewPortOptions;
        const auto check = [&](CoreEngine::BaseLitMaterialData& data, const char* kind) {
            data.UseVertexColor = true;
            data.AlphaCutoff = 0.5f;
            const std::string name = std::string(kind) + " cutout";
            // Only the edge is partly covered: about a pixel per row
            assert(CheckEdges((name + ", 4 samples").c_str(), true) < 3 * static_cast<int>(full.Height));
            SetTarget(1, full.Width, full.Height);
            CheckEdges((name + ", 1 sample").c_str(), false);
            SetTarget(4, full.Width, full.Height);
            // Without a cutoff the alpha of an opaque material is ignored
            data.AlphaCutoff = 0.f;
            CheckEdges((std::string(kind) + " without cutoff").c_str(), false);
        };
        auto& phong = material->template EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        phong.Diffuse = {1.f, 1.f, 1.f, 1.f};
        check(phong, "Phong");
        check(material->template EmplaceMaterialData<CoreEngine::PbrMaterialData>(), "PBR");
    }

    void SetTarget(unsigned int sampleCount, unsigned int width, unsigned int height) const
    {
        CoreEngine::RendererConfiguration config = GetRenderer()->GetConfig();
        config.SampleCount = sampleCount;
        config.ViewPortOptions.Width = width;
        config.ViewPortOptions.Height = height;
        GetRenderer()->Config(config);
    }

    // Returns the number of partly covered pixels.
    int CheckEdges(const char* what, bool smooth) const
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
        return partly;
    }
};
