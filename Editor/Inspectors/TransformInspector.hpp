#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Transform/TransformComponent.hpp>

namespace Editor
{
    // Local Position, Rotation (Euler angles in degrees) and Scale.
    class TransformInspector : public ComponentInspector<CoreEngine::TransformComponent>
    {
    public:
        const char* GetName() const override { return "Transform"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
