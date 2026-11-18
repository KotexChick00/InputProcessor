#include <Systems/Renderer/RendererSystemFactory.hpp>
#include <Systems/Renderer/Opengl/OpenglRendererSystem.hpp>

namespace CoreEngine
{
    IRendererSystem* RendererSystemFactory::Create(RendererSpec spec)
    {
        switch (spec)
        {
        case RendererSpec::Opengl: return OpenglRendererSystem::GetInstance();
        case RendererSpec::DirectX:
            CORE_ASSERT(false && "DirectX renderer currently not supported");
            break;
        case RendererSpec::Vulkan:
            CORE_ASSERT(false && "Vulkan renderer currently not supported");
            break;
        default:
            CORE_ASSERT(false && "Can't find any spec match");
            break;
        }
        return nullptr;
    }
}