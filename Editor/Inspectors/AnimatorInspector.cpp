#include <Editor/Inspectors/AnimatorInspector.hpp>
#include <Editor/Animation/AnimationEditing.hpp>

namespace Editor
{
    using CoreEngine::AnimatorComponent;

    void AnimatorInspector::Add(CoreEngine::Node& node)
    {
        AnimationEditing::AddDefaultAnimator(node);
    }

    void AnimatorInspector::Remove(CoreEngine::Node& node)
    {
        if (AnimatorComponent* animator = node.GetComponent<AnimatorComponent>())
        {
            animator->Stop();
        }
        ComponentInspector::Remove(node);
    }

    void AnimatorInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const AnimatorComponent* animator = node.GetComponent<AnimatorComponent>();
        const CoreEngine::AnimatorController* controller = animator->GetController().get();
        builder.AddString("Controller", controller != nullptr ? controller->GetName() : std::string());
        builder.AddFloat("Speed", animator->GetSpeed(), 0.1, 0.0, 100.0);
        builder.AddBool("Play On Start", animator->IsPlayOnStart());
        builder.AddReadOnly("Current State", wxString::FromUTF8(animator->GetCurrentStateName()));
        builder.AddReadOnly("Playing", animator->IsPlaying() ? "Yes" : "No");
        builder.AddReadOnly("States", wxString::Format("%zu", controller != nullptr ? controller->GetStates().size() : 0));
        builder.AddReadOnly("Clips", wxString::Format("%zu", controller != nullptr ? controller->GetClips().size() : 0));
    }

    bool AnimatorInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        AnimatorComponent* animator = node.GetComponent<AnimatorComponent>();
        const wxPGProperty& property = *change.FieldProperty;
        if (change.Field == "Controller")
        {
            const std::string name = PropertyReader::ReadString(property);
            if (animator->GetController() != nullptr && !name.empty())
            {
                animator->GetController()->SetName(name);
            }
        }
        else if (change.Field == "Speed")
        {
            animator->SetSpeed(PropertyReader::ReadFloat(property));
        }
        else if (change.Field == "Play On Start")
        {
            animator->SetPlayOnStart(PropertyReader::ReadBool(property));
        }
        return false;
    }
}
