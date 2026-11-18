#include <Systems/Renderer/RendererPlatformFactory.hpp>
#include <Systems/Renderer/Opengl/OpenglRendererPlatform.hpp>

namespace CoreEngine
{
    IRendererPlatform* RendererPlatformFactory::Create(RendererSpec spec)
    {
        switch (spec)
        {
        case RendererSpec::Opengl: return new OpenglRendererPlatform();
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
