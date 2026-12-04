#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>

namespace CoreEngine
{
    class ICubeMap;

    // The sky drawn behind the scene: a cubemap seen from the inside, following the camera's rotation but not its
    // position. Any Node (or actor) can have one, but the RendererSystem only draws the skybox of the scene's root:
    // the first enabled SkyboxComponent with a cubemap whose actor is a root Node (GetSceneSkybox). The skybox of a
    // child node is kept and drawn again once that node becomes a root.
    struct CORE_API SkyboxComponent : public ECS::IComponent
    {
        explicit SkyboxComponent(ICubeMap* cubeMap = nullptr)
            : CubeMap(cubeMap)
        {
        }

        // The skybox the renderer draws this frame (see above), null when the scene has none.
        static const SkyboxComponent* GetSceneSkybox();

        ICubeMap* CubeMap; // Borrowed, owned by the resource manager (BaseResourceManager::CreateCubeMap*); null draws nothing
    };
}
