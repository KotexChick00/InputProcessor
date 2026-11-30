#include <Editor/Inspectors/DirectionalLightInspector.hpp>

namespace Editor
{
    using CoreEngine::DirectionalLightComponent;

    void DirectionalLightInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<DirectionalLightComponent>(CoreEngine::ColorRGBA(1.0f, 0.96f, 0.9f), 0.8f);
    }

    void DirectionalLightInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const DirectionalLightComponent* light = node.GetComponent<DirectionalLightComponent>();
        builder.AddColour("Color", light->Color);
        builder.AddFloat("Intensity", light->Intensity, 0.1, 0.0, 1000.0);
    }

    bool DirectionalLightInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        DirectionalLightComponent* light = node.GetComponent<DirectionalLightComponent>();
        const wxPGProperty& property = *change.FieldProperty;
        if (change.Field == "Color")
        {
            light->Color = PropertyReader::ReadColour(property);
        }
        else if (change.Field == "Intensity")
        {
            light->Intensity = PropertyReader::ReadFloat(property);
        }
        return false;
    }
}
