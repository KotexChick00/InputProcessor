#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>

namespace Editor
{
    // Color and intensity of a directional light. It shines along the node's forward (rotate its TransformComponent).
    class DirectionalLightInspector : public ComponentInspector<CoreEngine::DirectionalLightComponent>
    {
    public:
        const char* GetName() const override { return "Directional Light"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
