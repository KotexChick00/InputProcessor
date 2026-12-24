#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>

namespace CoreEngine
{
    // Render states the renderer applies before drawing the MeshComponent of the same entity.
    // The states apply to the draw of this mesh only: the renderer's RendererConfiguration is restored right
    // after it. An entity without it (or with it disabled) is drawn with the renderer's RendererConfiguration.
    struct CORE_API MeshConfigComponent : public ECS::IComponent
    {
        // Tests and writes depth, like a scene that is drawn right: adding the component to change one state must not make
        // the mesh draw over everything in front of it.
        MeshConfigComponent() = default;

        // Starts from the renderer's states (e.g. GetConfiguration().RendererConfig in the Application), so only the changes need to be set.
        explicit MeshConfigComponent(const RendererConfiguration& configuration)
            : DepthOptions(configuration.DepthOptions)
            , StencilOptions(configuration.StencilOptions)
            , BlendOptions(configuration.BlendOptions)
            , CullFaceOptions(configuration.CullFaceOptions)
        {
        }

        CoreEngine::DepthOptions DepthOptions{true, DepthPassFunc::Less, DepthOperation::ReadAndWrite};
        CoreEngine::StencilOptions StencilOptions;
        CoreEngine::BlendOptions BlendOptions;
        CoreEngine::CullFaceOptions CullFaceOptions;
        // Blending meshes only: they are drawn by increasing RenderOrder, then from the farthest to the nearest.
        // E.g. a ground grid at -1 stays under overlays at 0 that are nearer by their bounds.
        int RenderOrder = 0;
        // Drawn into the shadow maps. Blending meshes never cast shadows.
        bool CastShadows = true;
    };
}
