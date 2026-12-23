#pragma once
#include <iostream>
#include <Systems/Renderer/BaseRendererCommand.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    class OpenglRendererCommand : public BaseRendererCommand
    {
    public:
        static OpenglRendererCommand* GetInstance();
        static void Free();

        void ClearBuffers(ClearBufferMasks clearBufferMasks) override;
        void Draw(RenderMode renderMode, unsigned int count, unsigned int start = 0) override;
        void DrawIndex(RenderMode renderMode, unsigned int count, unsigned int start = 0) override;
        void SetViewport(unsigned int x, unsigned int y, unsigned int width, unsigned int height) override;
        void SetAlphaToCoverage(bool enabled) override;

    private:
        OpenglRendererCommand() = default;
        ~OpenglRendererCommand() override = default;

        inline static OpenglRendererCommand* sInstance = nullptr;
    };
}