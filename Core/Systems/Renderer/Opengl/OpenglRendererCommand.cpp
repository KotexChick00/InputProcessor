#include <Systems/Renderer/Opengl/OpenglRendererCommand.hpp>
#include <Logger/Logger.hpp>

namespace CoreEngine
{

    OpenglRendererCommand* OpenglRendererCommand::GetInstance()
    {
        if (sInstance == nullptr) sInstance = new OpenglRendererCommand();
        return sInstance;
    }

    void OpenglRendererCommand::Free()
    {
        if (sInstance != nullptr)
        {
            delete sInstance;
            sInstance = nullptr;
        }
    }

    void OpenglRendererCommand::ClearBuffers(ClearBufferMasks clearBufferMasks)
    {
        unsigned int bitWise = 0;
        if (HasFlag(clearBufferMasks, ClearBufferMasks::Color))
        {
            bitWise |= GL_COLOR_BUFFER_BIT;
        }

        if (HasFlag(clearBufferMasks, ClearBufferMasks::Depth))
        {
            bitWise |= GL_DEPTH_BUFFER_BIT;
        }

        if (bitWise == 0)
        {
            IP_ENGINE_ERROR("Undefined buffer flag, no clear buffers");
            return;
        }

        glClear(bitWise);
    }

    void OpenglRendererCommand::Draw(RenderMode renderMode, unsigned int count, unsigned int start)
    {
        unsigned int renderModeAddr = 0;
        switch (renderMode)
        {
        case RenderMode::Triangles:
            renderModeAddr = GL_TRIANGLES;
            break;
        default:
            IP_ENGINE_ERROR("Undefined renderMode, no action");
            break;
        }
        glDrawArrays(renderModeAddr, start, count);
    }

    void OpenglRendererCommand::DrawIndex(RenderMode renderMode, unsigned int count, unsigned int start)
    {
        unsigned int renderModeAddr = 0;
        switch (renderMode)
        {
        case RenderMode::Triangles:
            renderModeAddr = GL_TRIANGLES;
            break;
        default:
            IP_ENGINE_ERROR("Undefined renderMode, no action");
            break;
        }
        glDrawElements(renderModeAddr, count, GL_UNSIGNED_INT, (void*)start);
    }

    void OpenglRendererCommand::SetViewport(unsigned int x, unsigned int y, unsigned int width, unsigned int height)
    {
        glViewport(static_cast<GLint>(x), static_cast<GLint>(y), static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    }

    void OpenglRendererCommand::SetAlphaToCoverage(bool enabled)
    {
        if (enabled)
        {
            glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        }
        else
        {
            glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        }
    }
}
