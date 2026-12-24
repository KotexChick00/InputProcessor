#pragma once
#include <pch.h>
#include <atomic>
#include <cstdint>
#include <Systems/Renderer/Resource/IShader.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapImageTypes.hpp>

namespace CoreEngine
{
    enum class CORE_API CubeMapMagFilterMethod
    {
        BiLinear,
        Nearest
    };

    enum class CORE_API CubeMapMinFilterMethod
    {
        BiLinear,
        Nearest,
        BiLinearMimapBiLinear,
        BiLinearMimapNearest,
        NearestMimapBiLinear,
        NearestMimapNearest
    };

    // Most of time use ClampToBorder because of hardware limitation
    enum class CORE_API CubeMapWrapMethod
    {
        Repeat = 0,
        MirroedRepeat = 1,
        ClampToEdge = 2,
        ClampToBorder = 3
    };

    struct CORE_API CubeMapConfiguration
    {
        CubeMapMinFilterMethod MinFilterMethod = CubeMapMinFilterMethod::BiLinear;
        CubeMapMagFilterMethod MagFilterMethod = CubeMapMagFilterMethod::BiLinear;

        CubeMapWrapMethod WrapSMethod = CubeMapWrapMethod::ClampToEdge;
        CubeMapWrapMethod WrapTMethod = CubeMapWrapMethod::ClampToEdge;
        CubeMapWrapMethod WrapRMethod = CubeMapWrapMethod::ClampToEdge;
    };

    typedef unsigned int CubeMapID;

    class CORE_API ICubeMap
    {
    public:
        virtual ~ICubeMap() = default;

        // Different for every cubemap ever made, unlike its id and address: what is derived from it can be kept by it.
        CORE_FORCE_INLINE std::uint64_t GetSerial() const { return mSerial; }

        virtual void Config(const CubeMapConfiguration& configuration) = 0;
        virtual void SetCubeMap(const std::string& samplerName, IShader* shader) = 0;
        virtual void SetCubeMap(const std::string& samplerName, unsigned int textureIdx, IShader* shader) = 0;

        virtual CubeMapID GetCubeMapId() const = 0;

        // True when the texels hold linear light (an HDR image, a filtered environment), false for the displayed colors
        // of an ordinary image.
        virtual bool IsLinear() const = 0;

        // The faces in linear light, from the largest mip level that is at most maxSize wide. False when they can't be
        // read.
        virtual bool ReadFaces(unsigned int maxSize, CubeMapHdrFaces& faces) const = 0;

    private:
        static std::uint64_t NextSerial()
        {
            static std::atomic<std::uint64_t> sNextSerial{1};
            return sNextSerial++;
        }

        const std::uint64_t mSerial = NextSerial();
    };
}