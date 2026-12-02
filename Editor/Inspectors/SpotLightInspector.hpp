#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>

namespace Editor
{
    // Color, intensity, range and cone angles (degrees) of a spot light. It shines from the node's position along its
    // forward (rotate its TransformComponent to aim it).
    class SpotLightInspector : public ComponentInspector<CoreEngine::SpotLightComponent>
    {
    public:
        const char* GetName() const override { return "Spot Light"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
