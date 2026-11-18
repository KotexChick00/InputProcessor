#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>

namespace CoreEngine
{
    // Render states the renderer applies before drawing the MeshComponent of the same entity.
    // An entity without it (or with it disabled) is drawn with the renderer's RendererConfiguration,
    // which is restored after the meshes are drawn.
    struct CORE_API MeshConfigComponent : public ECS::IComponent
    {
        MeshConfigComponent() = default;

        // Starts from the renderer's states (e.g. GetRenderer()->GetConfig()), so only the changes need to be set.
        explicit MeshConfigComponent(const RendererConfiguration& configuration)
            : DepthOptions(configuration.DepthOptions)
            , StencilOptions(configuration.StencilOptions)
            , BlendOptions(configuration.BlendOptions)
            , CullFaceOptions(configuration.CullFaceOptions)
        {
        }

        CoreEngine::DepthOptions DepthOptions;
        CoreEngine::StencilOptions StencilOptions;
        CoreEngine::BlendOptions BlendOptions;
        CoreEngine::CullFaceOptions CullFaceOptions;
    };
}
