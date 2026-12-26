#pragma once
#include "../../ActiveAssert.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/EquirectangularLayoutHandler.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

// A skybox whose colors change smoothly with the direction has no visible line where two faces of its cubemap meet: the
// texels are filtered across the edge. The camera looks at a corner of the cube, so three edges are in the picture.
class SkyboxApplication : public CoreEngine::Application
{
public:
    explicit SkyboxApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static CoreEngine::RendererSystem* GetRenderer()
    {
        return CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>();
    }

    // Small faces: a texel covers many pixels, so a step between two faces is as large as a step between two texels.
    static CoreEngine::CubeMapFaceImages CreateSmoothFaces()
    {
        CoreEngine::CubeMapFaceImages faces;
        faces.Size = 32;
        faces.Channels = 3;
        for (size_t face = 0; face < faces.Faces.size(); ++face)
        {
            for (int row = 0; row < faces.Size; ++row)
            {
                for (int column = 0; column < faces.Size; ++column)
                {
                    const glm::vec3 direction = glm::normalize(
                        CoreEngine::EquirectangularLayoutHandler::GetFaceDirection(
                            static_cast<CoreEngine::CubeMapFace>(face), column, row, faces.Size
                        )
                    );
                    for (int channel = 0; channel < 3; ++channel)
                    {
                        const float wave = std::sin(4.f * direction[channel] + 2.f * direction[(channel + 1) % 3]);
                        faces.Faces[face].push_back(static_cast<unsigned char>(127.5f + 127.f * wave));
                    }
                }
            }
        }
        return faces;
    }

    void OnInitClient() override
    {
        CoreEngine::ECS::Actor viewer = CoreEngine::ECS::CreateActor();
        viewer.AddComponent<CoreEngine::TransformComponent>()->LookAt(glm::vec3(1, 1, -1), glm::vec3(0, 1, 0));
        mCamera = viewer.AddComponent<CoreEngine::CameraComponent>();

        sky = CoreEngine::Node::Create("Sky");
        CoreEngine::ICubeMap* cubeMap =
            GetRenderer()->GetResourceManager()->CreateCubeMapFromFaces(CreateSmoothFaces());
        assert(cubeMap != nullptr);
        sky->AddComponent<CoreEngine::SkyboxComponent>(cubeMap);
    }

    void OnLoopClient() override
    {
        GetRenderer()->OnUpdate(0.f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        const int width = static_cast<int>(viewport.Width);
        const int height = static_cast<int>(viewport.Height);
        std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        assert(glGetError() == GL_NO_ERROR);

        int largestStep = 0;
        int darkest = 255;
        int brightest = 0;
        const auto compare = [&](size_t a, size_t b) {
            largestStep = std::max(largestStep, std::abs(pixels[a] - pixels[b]));
        };
        const size_t rowBytes = static_cast<size_t>(width) * 4;
        for (size_t y = 0; y + 1 < static_cast<size_t>(height); ++y)
        {
            for (size_t x = 0; x + 1 < static_cast<size_t>(width); ++x)
            {
                for (size_t channel = 0; channel < 3; ++channel)
                {
                    const size_t pixel = y * rowBytes + x * 4 + channel;
                    compare(pixel, pixel + 4);
                    compare(pixel, pixel + rowBytes);
                    darkest = std::min<int>(darkest, pixels[pixel]);
                    brightest = std::max<int>(brightest, pixels[pixel]);
                }
            }
        }
        std::cout << "  skybox: colors " << darkest << " to " << brightest << ", largest step between two pixels "
                  << largestStep << ", expected at most 4\n";
        assert(brightest - darkest > 100); // The sky is drawn
        assert(largestStep <= 4);
        CheckOrthographicCamera(pixels);
        checked = true;
        RequestClose();
    }

    // The sky is infinitely far away, so how much of the world an orthographic camera shows doesn't change it: it fills
    // the picture as with the perspective camera it was (same field of view).
    void CheckOrthographicCamera(const std::vector<unsigned char>& perspective) const
    {
        mCamera->SetOrthographic(20.f, 0.1f, 100.f);
        GetRenderer()->OnUpdate(0.f);
        const auto viewport = GetRenderer()->GetConfig().ViewPortOptions;
        std::vector<unsigned char> pixels(perspective.size());
        glReadPixels(
            0,
            0,
            static_cast<int>(viewport.Width),
            static_cast<int>(viewport.Height),
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixels.data()
        );
        assert(glGetError() == GL_NO_ERROR);

        int largestDifference = 0;
        for (size_t index = 0; index < pixels.size(); ++index)
        {
            largestDifference = std::max(largestDifference, std::abs(pixels[index] - perspective[index]));
        }
        std::cout << "  skybox with an orthographic camera: largest difference from the perspective one "
                  << largestDifference << ", expected at most 2\n"
                  << std::flush;
        assert(largestDifference <= 2);
    }

private:
    CoreEngine::CameraComponent* mCamera = nullptr;
    Unique<CoreEngine::Node> sky;
};
