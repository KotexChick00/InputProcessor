#pragma once
#include <pch.h>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/BaseRendererModule.hpp>

namespace CoreEngine
{
    // Draw/clear commands of a renderer. GetGlobalMemoryManager() comes from BaseRendererModule.
    class CORE_API BaseRendererCommand : public BaseRendererModule
    {
    public:
        virtual ~BaseRendererCommand() = default;

        virtual void ClearBuffers(ClearBufferMasks clearBufferMasks) = 0;
        virtual void Draw(RenderMode renderMode, unsigned int count, unsigned int start = 0) = 0;
        virtual void DrawIndex(RenderMode renderMode, unsigned int count, unsigned int start = 0) = 0;
        // Area of the bound framebuffer the draws go to, in pixels from its bottom-left corner.
        virtual void SetViewport(unsigned int x, unsigned int y, unsigned int width, unsigned int height) = 0;
        // While on, the output alpha of a fragment says how many of the pixel's samples it covers (multisampling).
        virtual void SetAlphaToCoverage(bool enabled) = 0;
    };
}
