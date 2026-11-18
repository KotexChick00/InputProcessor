#pragma once
#include <glad/glad.h>
#include <Systems/Renderer/Resource/IVertexBuffer.hpp>
#include <Systems/Renderer/Resource/IIndexBuffer.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/Resource/ITexture.hpp>
#include <Systems/Renderer/Resource/ICubeMap.hpp>

namespace CoreEngine
{
    class OpenglConstantFactory
    {
    public:
        static GLenum ToGLRenderMode(VertexBufferRenderMode mode);
        static GLenum ToGLRenderMode(IndexBufferRenderMode mode);
        static GLenum ToGLType(VertexBufferDataType type);
        static GLenum ToGLEnum(WrapMethod wrapMethod);
        static GLenum ToGLEnum(MinFilterMethod minFilterMethod);
        static GLenum ToGLEnum(MagFilterMethod magFilterMethod);
        static GLenum ToGLWrap(CubeMapWrapMethod wrap);
        static GLenum ToGLMinFilter(CubeMapMinFilterMethod minFilter);
        static GLenum ToGLMagFilter(CubeMapMagFilterMethod magFilter);

        // Render states
        static GLenum ToGLEnum(DepthPassFunc depthPassFunc);
        static GLenum ToGLEnum(StencilPassFunc stencilPassFunc);
        static GLenum ToGLEnum(StencilAction stencilAction);
        static GLenum ToGLEnum(BlendEquation blendEquation);
        static GLenum ToGLEnum(BlendRGBFactorFunc blendFactorFunc);
        static GLenum ToGLEnum(BlendAlphaFactorFunc blendFactorFunc);
        static GLenum ToGLEnum(CullFaceMode cullFaceMode);
        static GLenum ToGLEnum(CullFaceDirection cullFaceDirection);
    };
}
