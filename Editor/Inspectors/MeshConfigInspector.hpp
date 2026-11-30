#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>

namespace Editor
{
    // The render states of one mesh: Transparent (alpha blending, drawn after the opaque meshes), depth test / write,
    // back face culling. A new one starts from the renderer's configuration.
    class MeshConfigInspector : public ComponentInspector<CoreEngine::MeshConfigComponent>
    {
    public:
        explicit MeshConfigInspector(const CoreEngine::RendererConfiguration& rendererConfiguration)
            : mRendererConfiguration(rendererConfiguration)
        {
        }

        const char* GetName() const override { return "Render States"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;

    private:
        CoreEngine::RendererConfiguration mRendererConfiguration;
    };
}
