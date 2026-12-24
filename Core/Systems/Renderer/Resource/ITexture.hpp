#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IShader.hpp>
#include <compare>

namespace CoreEngine
{
    enum class CORE_API WrapMethod
    {
        Repeat = 0,
        MirroedRepeat = 1,
        ClampToEdge = 2,
        ClampToBorder = 3
    };

    enum class CORE_API MinFilterMethod
    {
        BiLinear,
        Nearest,
        BiLinearMimapBiLinear,
        BiLinearMimapNearest,
        NearestMimapBiLinear,
        NearestMimapNearest
    };

    enum class CORE_API MagFilterMethod
    {
        BiLinear,
        Nearest
    };

    struct CORE_API TextureConfiguration
    {
        WrapMethod WrapSMethod;
        WrapMethod WrapTMethod;
        MinFilterMethod MinFilter;
        MagFilterMethod MagFilter;

        TextureConfiguration(
            WrapMethod wrapSMethod,
            WrapMethod wrapTMethod,
            MinFilterMethod minFilter,
            MagFilterMethod magFilter)
            : WrapSMethod(wrapSMethod)
            , WrapTMethod(wrapTMethod)
            , MinFilter(minFilter)
            , MagFilter(magFilter)
        {
        }

        TextureConfiguration()
            : WrapSMethod(WrapMethod::Repeat)
            , WrapTMethod(WrapMethod::Repeat)
            , MinFilter(MinFilterMethod::BiLinearMimapBiLinear)
            , MagFilter(MagFilterMethod::BiLinear)
        {
        }

        auto operator<=>(const TextureConfiguration&) const = default; // Part of the key of the texture caches
    };

    // What the shader reads from a texture. An image of colors (sRGB encoded, as nearly all are) can be read either way;
    // data (normal maps, roughness...) is always Linear.
    enum class CORE_API TextureColorSpace
    {
        Linear, // The stored numbers as they are. Also the colors of the Phong shader, which lights encoded colors
        Srgb    // Colors decoded to linear light by the GPU, before it filters them; the alpha stays as it is
    };

    typedef unsigned int TextureID;

    class CORE_API ITexture
    {
    public:
        virtual ~ITexture() = default;

        // Changes how the texture is sampled for everyone who uses it. A texture from BaseResourceManager::CreateTexture
        // may be shared: ask that function for one with the other sampler instead.
        virtual void Config(const TextureConfiguration& config) = 0;

        // Binds the texture to a unit and points the sampler2D of the shader at it (the shader is left in use). Units from
        // FIRST_RESERVED_TEXTURE_UNIT on are never used by the material textures.
        virtual void SetTexture(const std::string& samplerName, unsigned int textureIdx, IShader* shader) = 0;

        virtual TextureID GetTextureId() const = 0;
    };
}