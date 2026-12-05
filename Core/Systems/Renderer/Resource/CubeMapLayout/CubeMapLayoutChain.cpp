#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapLayoutChain.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/HorizontalCrossLayoutHandler.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/VerticalCrossLayoutHandler.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/EquirectangularLayoutHandler.hpp>

namespace CoreEngine
{
    Unique<ICubeMapLayoutHandler> CubeMapLayoutChain::CreateDefault()
    {
        Unique<ICubeMapLayoutHandler> chain = std::make_unique<HorizontalCrossLayoutHandler>();
        chain->SetNext(std::make_unique<VerticalCrossLayoutHandler>())
            ->SetNext(std::make_unique<EquirectangularLayoutHandler>());
        return chain;
    }
}
