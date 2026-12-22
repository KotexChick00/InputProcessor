#include <Editor/Inspectors/TransformInspector.hpp>

namespace Editor
{
    using CoreEngine::TransformComponent;

    void TransformInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<TransformComponent>();
    }

    void TransformInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const TransformComponent* transform = node.GetComponent<TransformComponent>();
        builder.AddVec3("Position", transform->GetPosition(), 0.1, PropertyUnit::Meter);
        builder.AddVec3("Rotation", glm::degrees(transform->GetRotationEuler()), 5.0, PropertyUnit::Degree);
        builder.AddVec3("Scale", transform->GetScale(), 0.1);
    }

    bool TransformInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        TransformComponent* transform = node.GetComponent<TransformComponent>();
        const glm::vec3 value = PropertyReader::ReadVec3(*change.FieldProperty);
        if (change.Field == "Position")
        {
            transform->SetPosition(value);
        }
        else if (change.Field == "Rotation")
        {
            transform->SetRotationEuler(glm::radians(value));
        }
        else if (change.Field == "Scale")
        {
            transform->SetScale(value);
        }
        return false;
    }
}
