#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/LightComponent.hpp>

namespace Editor
{
    // Type, color and intensity of a light; Range for Point / Spot, the cone angles (degrees) for Spot.
    // It shines from the node's TransformComponent (rotate it to aim Directional / Spot lights).
    class LightInspector : public ComponentInspector<CoreEngine::LightComponent>
    {
    public:
        const char* GetName() const override { return "Light"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
