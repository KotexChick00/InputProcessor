#include <Systems/Renderer/Opengl/OpenglConstantFactory.hpp>
#include <Logger/Logger.hpp>
#include <Systems/Renderer/Resource/ICubeMap.hpp>

namespace CoreEngine
{

    GLenum OpenglConstantFactory::ToGLRenderMode(VertexBufferRenderMode mode)
    {
        switch (mode)
        {
        case VertexBufferRenderMode::Static:
            return GL_STATIC_DRAW;
        case VertexBufferRenderMode::Stream:
            return GL_STREAM_DRAW;
        case VertexBufferRenderMode::Dynamic:
            return GL_DYNAMIC_DRAW;
        default:
            IP_ENGINE_WARN("Undefined mode, return static mode instead");
            return GL_STATIC_DRAW;
        }
    }

    GLenum OpenglConstantFactory::ToGLRenderMode(IndexBufferRenderMode mode)
    {
        switch (mode)
        {
        case IndexBufferRenderMode::Static:
            return GL_STATIC_DRAW;
        case IndexBufferRenderMode::Stream:
            return GL_STREAM_DRAW;
        case IndexBufferRenderMode::Dynamic:
            return GL_DYNAMIC_DRAW;
        default:
            IP_ENGINE_WARN("Undefined mode, return static mode instead");
            return GL_STATIC_DRAW;
        }
    }

    GLenum OpenglConstantFactory::ToGLType(VertexBufferDataType type)
    {
        switch (type)
        {
        case VertexBufferDataType::Float:
            return GL_FLOAT;
        case VertexBufferDataType::Int:
            return GL_INT;
        case VertexBufferDataType::UnsignedInt:
            return GL_UNSIGNED_INT;
        case VertexBufferDataType::Byte:
            return GL_BYTE;
        default:
            IP_ENGINE_WARN("Undefined data type, return float instead");
            return GL_FLOAT;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(WrapMethod wrapMethod)
    {
        switch (wrapMethod)
        {
        case WrapMethod::Repeat:        return GL_REPEAT;
        case WrapMethod::MirroedRepeat: return GL_MIRRORED_REPEAT;
        case WrapMethod::ClampToEdge:   return GL_CLAMP_TO_EDGE;
        case WrapMethod::ClampToBorder: return GL_CLAMP_TO_BORDER;
        default:
            IP_ENGINE_WARN("Undefined WrapMethod, defaulting to GL_REPEAT");
            return GL_REPEAT;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(MinFilterMethod minFilterMethod)
    {
        switch (minFilterMethod)
        {
        case MinFilterMethod::Nearest:               return GL_NEAREST;
        case MinFilterMethod::BiLinear:              return GL_LINEAR;
        case MinFilterMethod::NearestMimapNearest:   return GL_NEAREST_MIPMAP_NEAREST;
        case MinFilterMethod::NearestMimapBiLinear:  return GL_NEAREST_MIPMAP_LINEAR;
        case MinFilterMethod::BiLinearMimapNearest:  return GL_LINEAR_MIPMAP_NEAREST;
        case MinFilterMethod::BiLinearMimapBiLinear: return GL_LINEAR_MIPMAP_LINEAR;
        default:
            IP_ENGINE_WARN("Undefined MinFilterMethod, defaulting to GL_LINEAR_MIPMAP_LINEAR");
            return GL_LINEAR_MIPMAP_LINEAR;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(MagFilterMethod magFilterMethod)
    {
        switch (magFilterMethod)
        {
        case MagFilterMethod::Nearest:  return GL_NEAREST;
        case MagFilterMethod::BiLinear: return GL_LINEAR;
        default:
            IP_ENGINE_WARN("Undefined MagFilterMethod, defaulting to GL_LINEAR");
            return GL_LINEAR;
        }
    }

    GLenum OpenglConstantFactory::ToGLWrap(CubeMapWrapMethod wrap)
    {
        switch (wrap)
        {
        case CubeMapWrapMethod::Repeat:        return GL_REPEAT;
        case CubeMapWrapMethod::MirroedRepeat: return GL_MIRRORED_REPEAT;
        case CubeMapWrapMethod::ClampToEdge:   return GL_CLAMP_TO_EDGE;
        case CubeMapWrapMethod::ClampToBorder: return GL_CLAMP_TO_BORDER;
        default:
            IP_ENGINE_WARN("Undefined CubeMapWrapMethod, defaulting to GL_CLAMP_TO_EDGE");
            return GL_CLAMP_TO_EDGE;
        }
    }

    GLenum OpenglConstantFactory::ToGLMinFilter(CubeMapMinFilterMethod minFilter)
    {
        switch (minFilter)
        {
        case CubeMapMinFilterMethod::Nearest:               return GL_NEAREST;
        case CubeMapMinFilterMethod::BiLinear:              return GL_LINEAR;
        case CubeMapMinFilterMethod::NearestMimapNearest:   return GL_NEAREST_MIPMAP_NEAREST;
        case CubeMapMinFilterMethod::NearestMimapBiLinear:  return GL_NEAREST_MIPMAP_LINEAR;
        case CubeMapMinFilterMethod::BiLinearMimapNearest:  return GL_LINEAR_MIPMAP_NEAREST;
        case CubeMapMinFilterMethod::BiLinearMimapBiLinear: return GL_LINEAR_MIPMAP_LINEAR;
        default:
            IP_ENGINE_WARN("Undefined CubeMapMinFilterMethod, defaulting to GL_LINEAR");
            return GL_LINEAR;
        }
    }

    GLenum OpenglConstantFactory::ToGLMagFilter(CubeMapMagFilterMethod magFilter)
    {
        switch (magFilter)
        {
        case CubeMapMagFilterMethod::Nearest:  return GL_NEAREST;
        case CubeMapMagFilterMethod::BiLinear: return GL_LINEAR;
        default:
            IP_ENGINE_WARN("Undefined CubeMapMagFilterMethod, defaulting to GL_LINEAR");
            return GL_LINEAR;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(DepthPassFunc depthPassFunc)
    {
        switch (depthPassFunc)
        {
        case DepthPassFunc::Always:       return GL_ALWAYS;
        case DepthPassFunc::Never:        return GL_NEVER;
        case DepthPassFunc::Less:         return GL_LESS;
        case DepthPassFunc::Equal:        return GL_EQUAL;
        case DepthPassFunc::LessEqual:    return GL_LEQUAL;
        case DepthPassFunc::Greater:      return GL_GREATER;
        case DepthPassFunc::NotEqual:     return GL_NOTEQUAL;
        case DepthPassFunc::GreaterEqual: return GL_GEQUAL;
        default:
            IP_ENGINE_WARN("Undefined DepthPassFunc, defaulting to GL_LESS");
            return GL_LESS;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(StencilPassFunc stencilPassFunc)
    {
        switch (stencilPassFunc)
        {
        case StencilPassFunc::Always:       return GL_ALWAYS;
        case StencilPassFunc::Never:        return GL_NEVER;
        case StencilPassFunc::Less:         return GL_LESS;
        case StencilPassFunc::Equal:        return GL_EQUAL;
        case StencilPassFunc::LessEqual:    return GL_LEQUAL;
        case StencilPassFunc::Greater:      return GL_GREATER;
        case StencilPassFunc::NotEqual:     return GL_NOTEQUAL;
        case StencilPassFunc::GreaterEqual: return GL_GEQUAL;
        default:
            IP_ENGINE_WARN("Undefined StencilPassFunc, defaulting to GL_ALWAYS");
            return GL_ALWAYS;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(StencilAction stencilAction)
    {
        switch (stencilAction)
        {
        case StencilAction::Keep:          return GL_KEEP;
        case StencilAction::SetZero:       return GL_ZERO;
        case StencilAction::Replace:       return GL_REPLACE;
        case StencilAction::Increment:     return GL_INCR;
        case StencilAction::IncrementWrap: return GL_INCR_WRAP;
        case StencilAction::Decrement:     return GL_DECR;
        case StencilAction::DecrementWrap: return GL_DECR_WRAP;
        case StencilAction::InvertBitWise: return GL_INVERT;
        default:
            IP_ENGINE_WARN("Undefined StencilAction, defaulting to GL_KEEP");
            return GL_KEEP;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(BlendEquation blendEquation)
    {
        switch (blendEquation)
        {
        case BlendEquation::Add:              return GL_FUNC_ADD;
        case BlendEquation::Substract:        return GL_FUNC_SUBTRACT;
        case BlendEquation::ReverseSubstract: return GL_FUNC_REVERSE_SUBTRACT;
        case BlendEquation::Min:              return GL_MIN;
        case BlendEquation::Max:              return GL_MAX;
        default:
            IP_ENGINE_WARN("Undefined BlendEquation, defaulting to GL_FUNC_ADD");
            return GL_FUNC_ADD;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(BlendRGBFactorFunc blendFactorFunc)
    {
        switch (blendFactorFunc)
        {
        case BlendRGBFactorFunc::Zero:                     return GL_ZERO;
        case BlendRGBFactorFunc::One:                      return GL_ONE;
        case BlendRGBFactorFunc::SourceColor:              return GL_SRC_COLOR;
        case BlendRGBFactorFunc::OneMinusSourceColor:      return GL_ONE_MINUS_SRC_COLOR;
        case BlendRGBFactorFunc::DestinationColor:         return GL_DST_COLOR;
        case BlendRGBFactorFunc::OneMinusDestinationColor: return GL_ONE_MINUS_DST_COLOR;
        case BlendRGBFactorFunc::SourceAlpha:              return GL_SRC_ALPHA;
        case BlendRGBFactorFunc::OneMinusSourceAlpha:      return GL_ONE_MINUS_SRC_ALPHA;
        case BlendRGBFactorFunc::DestinationAlpha:         return GL_DST_ALPHA;
        case BlendRGBFactorFunc::OneMinusDestinationAlpha: return GL_ONE_MINUS_DST_ALPHA;
        case BlendRGBFactorFunc::ConstantColor:            return GL_CONSTANT_COLOR;
        case BlendRGBFactorFunc::OneMinusConstantColor:    return GL_ONE_MINUS_CONSTANT_COLOR;
        case BlendRGBFactorFunc::ConstantAlpha:            return GL_CONSTANT_ALPHA;
        case BlendRGBFactorFunc::OneMinusConstantAlpha:    return GL_ONE_MINUS_CONSTANT_ALPHA;
        default:
            IP_ENGINE_WARN("Undefined BlendRGBFactorFunc, defaulting to GL_ONE");
            return GL_ONE;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(BlendAlphaFactorFunc blendFactorFunc)
    {
        switch (blendFactorFunc)
        {
        case BlendAlphaFactorFunc::Zero:                     return GL_ZERO;
        case BlendAlphaFactorFunc::One:                      return GL_ONE;
        case BlendAlphaFactorFunc::SourceAlpha:              return GL_SRC_ALPHA;
        case BlendAlphaFactorFunc::OneMinusSourceAlpha:      return GL_ONE_MINUS_SRC_ALPHA;
        case BlendAlphaFactorFunc::DestinationAlpha:         return GL_DST_ALPHA;
        case BlendAlphaFactorFunc::OneMinusDestinationAlpha: return GL_ONE_MINUS_DST_ALPHA;
        case BlendAlphaFactorFunc::ConstantAlpha:            return GL_CONSTANT_ALPHA;
        case BlendAlphaFactorFunc::OneMinusConstantAlpha:    return GL_ONE_MINUS_CONSTANT_ALPHA;
        default:
            IP_ENGINE_WARN("Undefined BlendAlphaFactorFunc, defaulting to GL_ONE");
            return GL_ONE;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(CullFaceMode cullFaceMode)
    {
        switch (cullFaceMode)
        {
        case CullFaceMode::Front:        return GL_FRONT;
        case CullFaceMode::Back:         return GL_BACK;
        case CullFaceMode::FrontAndBack: return GL_FRONT_AND_BACK;
        default:
            IP_ENGINE_WARN("Undefined CullFaceMode, defaulting to GL_BACK");
            return GL_BACK;
        }
    }

    GLenum OpenglConstantFactory::ToGLEnum(CullFaceDirection cullFaceDirection)
    {
        switch (cullFaceDirection)
        {
        case CullFaceDirection::ClockWise:        return GL_CW;
        case CullFaceDirection::CounterClockWise: return GL_CCW;
        default:
            IP_ENGINE_WARN("Undefined CullFaceDirection, defaulting to GL_CCW");
            return GL_CCW;
        }
    }
}
