#pragma once
#include <Systems/Renderer/Resource/CubeMapLayout/ICubeMapLayoutHandler.hpp>

namespace CoreEngine
{
    // Builds the chains of ICubeMapLayoutHandler. A new layout is a new handler appended here.
    class CORE_API CubeMapLayoutChain
    {
    public:
        // Horizontal cross (4:3) -> vertical cross (3:4) -> equirectangular panorama (2:1).
        static Unique<ICubeMapLayoutHandler> CreateDefault();
    };
}
