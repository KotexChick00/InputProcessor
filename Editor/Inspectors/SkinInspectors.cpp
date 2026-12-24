#include <Editor/Inspectors/SkinInspectors.hpp>
#include <format>

namespace Editor
{
    // The name of a skin, which a file may leave out.
    static wxString GetSkinName(const CoreEngine::Skin* skin)
    {
        if (skin == nullptr)
        {
            return "None";
        }
        return skin->Name.empty() ? wxString("(unnamed)") : wxString::FromUTF8(skin->Name);
    }

    void SkinnedMeshInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const CoreEngine::Skin* skin = node.GetComponent<CoreEngine::SkinnedMeshComponent>()->GetSkin().get();
        builder.AddReadOnly("Skin", GetSkinName(skin));
        builder.AddReadOnly("Joints", std::to_string(skin != nullptr ? skin->InverseBindMatrices.size() : 0));
    }

    void JointInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const std::vector<CoreEngine::JointBinding>& bindings =
            node.GetComponent<CoreEngine::JointComponent>()->GetBindings();
        for (size_t index = 0; index < bindings.size(); ++index)
        {
            const std::string label = std::format("Skin {}", index + 1);
            builder.AddReadOnly(
                label.c_str(),
                GetSkinName(bindings[index].Skin.get()) + wxString::Format(", joint %u", bindings[index].Index)
            );
        }
    }
}
