#pragma once
#include <pch.h>
#include <Systems/Renderer/IRendererSystem.hpp>

namespace CoreEngine
{
    enum class CORE_API RendererSpec
    {
        Opengl,
        Vulkan,
        DirectX
    };

    class RendererSystemFactory
    {
    public:
        static IRendererSystem* Create(RendererSpec spec);

    private:
        RendererSystemFactory() = default;
        ~RendererSystemFactory() = default;
    };
}