#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>

namespace Editor
{
    // Color, intensity and range of a point light. It shines from the node's position.
    class PointLightInspector : public ComponentInspector<CoreEngine::PointLightComponent>
    {
    public:
        const char* GetName() const override { return "Point Light"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
