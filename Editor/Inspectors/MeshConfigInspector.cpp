#include <Editor/Inspectors/MeshConfigInspector.hpp>

namespace Editor
{
    using CoreEngine::MeshConfigComponent;

    void MeshConfigInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<MeshConfigComponent>(mRendererConfiguration);
    }

    void MeshConfigInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const MeshConfigComponent* config = node.GetComponent<MeshConfigComponent>();
        builder.AddBool("Transparent", config->BlendOptions.Enabled);
        builder.AddBool("Depth Test", config->DepthOptions.Enabled);
        builder.AddBool("Depth Write", config->DepthOptions.Operation == CoreEngine::DepthOperation::ReadAndWrite);
        builder.AddBool("Cull Back Faces", config->CullFaceOptions.Enabled);
        builder.AddBool("Cast Shadows", config->CastShadows);
    }

    bool MeshConfigInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        MeshConfigComponent* config = node.GetComponent<MeshConfigComponent>();
        const bool value = PropertyReader::ReadBool(*change.FieldProperty);
        if (change.Field == "Transparent")
        {
            // Standard alpha blending: the material's Opacity is the alpha.
            config->BlendOptions.Enabled = value;
            config->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
            config->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
            config->BlendOptions.SourceAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::One;
            config->BlendOptions.DestinationAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::OneMinusSourceAlpha;
        }
        else if (change.Field == "Depth Test")
        {
            config->DepthOptions.Enabled = value;
        }
        else if (change.Field == "Depth Write")
        {
            config->DepthOptions.Operation = value ? CoreEngine::DepthOperation::ReadAndWrite : CoreEngine::DepthOperation::ReadOnly;
        }
        else if (change.Field == "Cull Back Faces")
        {
            config->CullFaceOptions.Enabled = value;
            config->CullFaceOptions.CullFaceMode = CoreEngine::CullFaceMode::Back;
            config->CullFaceOptions.CullFaceDirection = CoreEngine::CullFaceDirection::CounterClockWise;
        }
        else if (change.Field == "Cast Shadows")
        {
            config->CastShadows = value;
        }
        return false;
    }
}
