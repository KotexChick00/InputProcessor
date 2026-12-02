#pragma once
#include <pch.h>
#include <Systems/Renderer/IRendererPlatform.hpp>

namespace CoreEngine
{
    enum class CORE_API RendererSpec
    {
        Opengl,
        Vulkan,
        DirectX
    };

    // Creates the platform of a graphics API; the caller owns it (the Application keeps it and lends it to the RendererSystem).
    class RendererPlatformFactory
    {
    public:
        static IRendererPlatform* Create(RendererSpec spec);

    private:
        RendererPlatformFactory() = default;
        ~RendererPlatformFactory() = default;
    };
}
