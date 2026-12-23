#include <Editor/Inspectors/AnimatorStateInspector.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/Inspectors/PropertyHelpers.hpp>
#include <wx/msgdlg.h>
#include <wx/propgrid/propgrid.h>
#include <algorithm>

namespace Editor
{
    using CoreEngine::AnimationClip;
    using CoreEngine::AnimationWrapMode;
    using CoreEngine::AnimatorController;
    using CoreEngine::AnimatorState;

    void AnimatorStateInspector::Populate(
        wxPropertyGrid& grid, const Shared<AnimatorController>& controller, size_t index
    )
    {
        const AnimatorState* state = controller->GetState(index);
        if (state == nullptr)
        {
            return;
        }
        PropertyBuilder builder(grid, "State", "State");
        // write changes the state, found by its id: another one may be at this index by then. It returns what
        // PropertyEdit::Function does.
        const auto bind = [&controller, id = state->Id](wxPGProperty* field, auto write) {
            PropertyEdit::Bind(field, [controller, id, write](const wxPGProperty& property) {
                const size_t current = controller->FindStateById(id);
                return current != AnimatorController::NoIndex && write(*controller, current, property);
            });
        };

        bind(
            builder.AddString("Name", state->Name),
            [&grid](AnimatorController& edited, size_t current, const wxPGProperty& property) {
                if (!AnimationEditing::RenameState(edited, current, PropertyReader::ReadString(property)))
                {
                    wxMessageBox(
                        "A state needs a name no other state has.", "Rename State", wxOK | wxICON_WARNING, &grid
                    );
                }
                return false;
            }
        );

        const std::vector<Shared<AnimationClip>>& library = controller->GetClips();
        std::vector<std::string> clips = {"(None)"};
        int clipIndex = 0;
        for (const Shared<AnimationClip>& clip : library)
        {
            if (clip == state->Clip)
            {
                clipIndex = static_cast<int>(clips.size());
            }
            clips.push_back(clip->GetName());
        }
        clips.emplace_back("<New Clip>");
        bind(
            builder.AddEnum("Clip", clips, clipIndex),
            [](AnimatorController& edited, size_t current, const wxPGProperty& property) {
                const int choice = PropertyReader::ReadEnum(property);
                if (choice > static_cast<int>(edited.GetClips().size()))
                {
                    AnimationEditing::CreateStateClip(edited, current);
                }
                else
                {
                    edited.GetState(current)->Clip =
                        choice > 0 ? edited.GetClips()[static_cast<size_t>(choice) - 1] : nullptr;
                }
                return true;
            }
        );
        bind(
            builder.AddFloat("Speed", state->Speed, 0.1, 0.0, 100.0),
            [](AnimatorController& edited, size_t current, const wxPGProperty& property) {
                edited.GetState(current)->Speed = std::max(PropertyReader::ReadFloat(property), 0.f);
                return false;
            }
        );
        if (state->Clip != nullptr)
        {
            bind(
                builder.AddEnum(
                    "Wrap Mode", AnimationEditing::GetWrapModeNames(), static_cast<int>(state->Clip->GetWrapMode())
                ),
                [](AnimatorController& edited, size_t current, const wxPGProperty& property) {
                    if (const Shared<AnimationClip>& clip = edited.GetState(current)->Clip)
                    {
                        clip->SetWrapMode(static_cast<AnimationWrapMode>(PropertyReader::ReadEnum(property)));
                    }
                    return false;
                }
            );
            builder.AddReadOnly("Clip Duration", wxString::Format("%.2f s", state->Clip->GetDuration()));
        }
        builder.AddReadOnly("Default", index == controller->GetDefaultState() ? "Yes" : "No");
        builder.AddReadOnly("Transitions", wxString::Format("%zu", state->Transitions.size()));
    }

    void AnimatorStateInspector::PopulateAnyState(wxPropertyGrid& grid, const AnimatorController& controller)
    {
        PropertyBuilder builder(grid, "Any State", "AnyState");
        builder.AddReadOnly("Transitions", wxString::Format("%zu", controller.GetAnyStateTransitions().size()));
        builder.AddReadOnly("Note", "Its transitions are checked first, from any state");
    }
}
