#include <Editor/Panels/AnimationPanel.hpp>
#include <Editor/Panels/NoAnimatorPage.hpp>
#include <Editor/Panels/TimelineCtrl.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/EditorApplication.hpp>
#include <Systems/Animation/Property/AnimatablePropertyRegistry.hpp>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textdlg.h>
#include <algorithm>
#include <format>

namespace Editor
{
    using CoreEngine::AnimationClip;
    using CoreEngine::AnimationWrapMode;
    using CoreEngine::AnimatorComponent;
    using CoreEngine::AnimatorController;
    using CoreEngine::IAnimationTrack;
    using CoreEngine::KeyInterpolationSpec;
    using CoreEngine::Node;

    namespace
    {
        wxArrayString ToChoices(const std::vector<std::string>& names)
        {
            wxArrayString choices;
            for (const std::string& name : names)
            {
                choices.Add(wxString::FromUTF8(name));
            }
            return choices;
        }

        std::string GetTrackLabel(const IAnimationTrack& track)
        {
            const std::string& property = track.GetProperty()->GetName();
            const std::string label = track.GetTargetPath().empty() ? property : track.GetTargetPath() + " : " + property;
            return label + "  (" + std::to_string(track.GetKeyCount()) + (track.GetKeyCount() == 1 ? " key)" : " keys)");
        }
    }

    AnimationPanel::AnimationPanel(wxWindow* parent)
        : wxPanel(parent, wxID_ANY)
    {
        mEmpty = new NoAnimatorPage(this);

        // --- Clip editing ---
        mContent = new wxPanel(this);
        mClipChoice = new wxChoice(mContent, wxID_ANY, wxDefaultPosition, wxSize(150, -1));
        auto* newClipButton = new wxButton(mContent, wxID_ANY, "New", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* renameClipButton = new wxButton(mContent, wxID_ANY, "Rename", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* deleteClipButton = new wxButton(mContent, wxID_ANY, "Delete", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        mWrapChoice = new wxChoice(mContent, wxID_ANY, wxDefaultPosition, wxDefaultSize, ToChoices(AnimationEditing::GetWrapModeNames()));
        mLengthSpin = new wxSpinCtrlDouble(
            mContent,
            wxID_ANY,
            wxEmptyString,
            wxDefaultPosition,
            wxSize(80, -1),
            wxSP_ARROW_KEYS | wxTE_PROCESS_ENTER,
            0.0,
            600.0,
            0.0,
            0.1
        );
        mLengthSpin->SetDigits(2);
        mLengthSpin->SetToolTip("Length of the clip in seconds; 0 = up to its last key");

        auto* clipRow = new wxBoxSizer(wxHORIZONTAL);
        clipRow->Add(new wxStaticText(mContent, wxID_ANY, "Clip"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
        clipRow->Add(mClipChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
        clipRow->Add(newClipButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 2);
        clipRow->Add(renameClipButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 2);
        clipRow->Add(deleteClipButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        clipRow->Add(new wxStaticText(mContent, wxID_ANY, "Wrap"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
        clipRow->Add(mWrapChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        clipRow->Add(new wxStaticText(mContent, wxID_ANY, "Length (s)"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
        clipRow->Add(mLengthSpin, 0, wxALIGN_CENTER_VERTICAL);

        mPlayButton = new wxButton(mContent, wxID_ANY, "Preview");
        auto* stopButton = new wxButton(mContent, wxID_ANY, "Stop", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        mTimeSpin = new wxSpinCtrlDouble(
            mContent,
            wxID_ANY,
            wxEmptyString,
            wxDefaultPosition,
            wxSize(80, -1),
            wxSP_ARROW_KEYS | wxTE_PROCESS_ENTER,
            0.0,
            600.0,
            0.0,
            0.05
        );
        mTimeSpin->SetDigits(2);
        mInterpolationChoice = new wxChoice(mContent, wxID_ANY, wxDefaultPosition, wxDefaultSize, ToChoices(AnimationEditing::GetInterpolationNames()));
        mInterpolationChoice->SetSelection(static_cast<int>(KeyInterpolationSpec::Linear));
        mInterpolationChoice->SetToolTip("How the value moves from the selected key (or a new key) to the next one");
        mAddKeyButton = new wxButton(mContent, wxID_ANY, "Add Key");
        mAddKeyButton->SetToolTip("Record the current value of the track's property at the playhead");
        mDeleteKeyButton = new wxButton(mContent, wxID_ANY, "Delete Key");

        auto* keyRow = new wxBoxSizer(wxHORIZONTAL);
        keyRow->Add(mPlayButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 2);
        keyRow->Add(stopButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        keyRow->Add(new wxStaticText(mContent, wxID_ANY, "Time (s)"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
        keyRow->Add(mTimeSpin, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        keyRow->Add(new wxStaticText(mContent, wxID_ANY, "Interpolation"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
        keyRow->Add(mInterpolationChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
        keyRow->Add(mAddKeyButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 2);
        keyRow->Add(mDeleteKeyButton, 0, wxALIGN_CENTER_VERTICAL);

        mTrackList = new wxListBox(mContent, wxID_ANY, wxDefaultPosition, wxSize(280, -1));
        auto* addTrackButton = new wxButton(mContent, wxID_ANY, "Add Track");
        addTrackButton->SetToolTip("Animate a property of the selected node");
        mRemoveTrackButton = new wxButton(mContent, wxID_ANY, "Remove Track");
        auto* trackButtons = new wxBoxSizer(wxHORIZONTAL);
        trackButtons->Add(addTrackButton, 1, wxRIGHT, 2);
        trackButtons->Add(mRemoveTrackButton, 1);
        auto* trackColumn = new wxBoxSizer(wxVERTICAL);
        trackColumn->Add(mTrackList, 1, wxEXPAND | wxBOTTOM, 2);
        trackColumn->Add(trackButtons, 0, wxEXPAND);

        mTimeline = new TimelineCtrl(mContent);
        auto* body = new wxBoxSizer(wxHORIZONTAL);
        body->Add(trackColumn, 0, wxEXPAND | wxRIGHT, 4);
        body->Add(mTimeline, 1, wxEXPAND);

        auto* contentSizer = new wxBoxSizer(wxVERTICAL);
        contentSizer->Add(clipRow, 0, wxEXPAND | wxALL, 4);
        contentSizer->Add(keyRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        contentSizer->Add(body, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        mContent->SetSizer(contentSizer);

        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(mEmpty, 1, wxEXPAND);
        sizer->Add(mContent, 1, wxEXPAND);
        SetSizer(sizer);

        // --- Events ---
        mClipChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event)
        {
            const int index = event.GetSelection();
            if (mSelection.GetController() != nullptr && index >= 0 && index < static_cast<int>(mSelection.GetController()->GetClips().size()))
            {
                ShowClip(mSelection.GetController()->GetClips()[index]);
            }
        });
        newClipButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnNewClip(); });
        renameClipButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnRenameClip(); });
        deleteClipButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnDeleteClip(); });
        mWrapChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event)
        {
            if (mClip != nullptr)
            {
                mClip->SetWrapMode(static_cast<AnimationWrapMode>(event.GetSelection()));
                NotifyChanged("Set Clip Wrap Mode");
            }
        });
        // A spin field sends its value when an arrow changes it or the field is left, but not on Enter: the typed text
        // is read there
        const auto bindSpin = [](wxSpinCtrlDouble* spin, const std::function<void(double)>& apply) {
            spin->Bind(wxEVT_SPINCTRLDOUBLE, [apply](wxSpinDoubleEvent& event) { apply(event.GetValue()); });
            spin->Bind(wxEVT_TEXT_ENTER, [apply, spin](wxCommandEvent&) {
                double value = 0.0;
                if (spin->GetTextValue().ToDouble(&value))
                {
                    spin->SetValue(value); // Into the range of the field
                    apply(spin->GetValue());
                }
            });
        };
        bindSpin(mLengthSpin, [this](double value) {
            if (mClip != nullptr)
            {
                mClip->SetLength(static_cast<float>(value));
                mEditor->CommitEdit("Set Clip Length", std::format("Clip Length@{}", static_cast<void*>(mClip.get())));
                UpdateTimeline();
            }
        });
        mPlayButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
        {
            AnimatorComponent* animator = GetAnimator();
            if (mPreviewing)
            {
                PausePreview();
            }
            else if (animator != nullptr && mClip != nullptr)
            {
                animator->Pause(); // The preview plays the clip alone, not the state machine
                mPreviewing = true;
                mPreviewClock = mTime >= mClip->GetDuration() && !mClip->IsLooping() ? 0.f : mTime;
                mPlayButton->SetLabel("Pause");
            }
        });
        stopButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
        {
            if (AnimatorComponent* animator = GetAnimator())
            {
                animator->Stop(); // Also when the state machine plays
            }
            ResetPreview();
            ShowPreviewedValues();
        });
        bindSpin(mTimeSpin, [this](double value) {
            SetPreviewTime(static_cast<float>(value));
            ShowPreviewedValues();
        });
        mInterpolationChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&)
        {
            IAnimationTrack* track = GetTrack();
            if (track != nullptr && mKeyIndex < track->GetKeyCount())
            {
                track->SetKeyInterpolation(mKeyIndex, GetChosenInterpolation());
                NotifyChanged("Set Key Interpolation");
            }
        });
        mAddKeyButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnAddKey(); });
        mDeleteKeyButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnDeleteKey(); });
        mTrackList->Bind(wxEVT_LISTBOX, [this](wxCommandEvent& event)
        {
            mTrackIndex = event.GetSelection();
            RememberTrack();
            mKeyIndex = IAnimationTrack::NoKey;
            UpdateKeyControls();
            UpdateTimeline();
        });
        addTrackButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnAddTrack(); });
        mRemoveTrackButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnRemoveTrack(); });

        // While dragging only the preview follows the mouse; the inspector (a rebuild of three panels) is refreshed once at the end
        mTimeline->SetScrubCallback([this](float time)
        {
            PausePreview();
            SetPreviewTime(time);
        });
        mTimeline->SetScrubEndCallback([this]() { ShowPreviewedValues(); });
        mTimeline->SetSelectKeyCallback([this](size_t key)
        {
            mKeyIndex = key;
            UpdateKeyControls();
            // Move the playhead onto the key: the node shows the key's value, and Add Key then overwrites this key
            IAnimationTrack* track = GetTrack();
            if (track != nullptr && key < track->GetKeyCount())
            {
                PausePreview();
                SetPreviewTime(track->GetKeyTime(key));
                ShowPreviewedValues();
            }
        });
        mTimeline->SetMoveKeyCallback([this](size_t key, float time)
        {
            IAnimationTrack* track = GetTrack();
            if (track == nullptr || key >= track->GetKeyCount())
            {
                return key;
            }
            mKeyIndex = AnimationEditing::MoveKey(*track, key, time);
            UpdateTimeline();
            UpdateKeyControls();
            SetPreviewTime(track->GetKeyTime(mKeyIndex)); // The playhead follows the moved key
            return mKeyIndex;
        });
        mTimeline->SetMoveKeyEndCallback([this]() { NotifyChanged("Move Key"); });

        Rebuild();
    }

    AnimationPanel::~AnimationPanel() = default;

    void AnimationPanel::SetEditor(EditorApplication* editor)
    {
        mEditor = editor;
        mEmpty->SetEditor(editor);
        mSelection.Clear();
        mClip = nullptr;
        ResetPreview();
        Rebuild();
    }

    AnimatorComponent* AnimationPanel::GetAnimator() const
    {
        return mSelection.GetAnimator();
    }

    void AnimationPanel::NodeRemoving(const Node& removed)
    {
        if (mSelection.NodeRemoving(removed))
        {
            mClip = nullptr;
            ResetPreview(); // Rebuild() follows with the new selection
        }
    }

    void AnimationPanel::RememberTrack()
    {
        const IAnimationTrack* track = GetTrack();
        mTrackPath = track != nullptr ? track->GetTargetPath() : std::string();
        mTrackProperty = track != nullptr ? track->GetProperty() : nullptr;
    }

    IAnimationTrack* AnimationPanel::GetTrack() const
    {
        if (mClip == nullptr || mTrackIndex < 0 || mTrackIndex >= static_cast<int>(mClip->GetTracks().size()))
        {
            return nullptr;
        }
        return mClip->GetTracks()[mTrackIndex].get();
    }

    Node* AnimationPanel::GetTrackTarget(const IAnimationTrack& track) const
    {
        if (GetAnimator() == nullptr)
        {
            return nullptr;
        }
        return AnimationClip::ResolveTarget(*mSelection.GetNode(), track.GetTargetPath());
    }

    KeyInterpolationSpec AnimationPanel::GetChosenInterpolation() const
    {
        const int selection = mInterpolationChoice->GetSelection();
        return selection >= 0 ? static_cast<KeyInterpolationSpec>(selection) : KeyInterpolationSpec::Linear;
    }

    void AnimationPanel::Rebuild()
    {
        Node* selected = mEditor != nullptr ? mEditor->GetSelected() : nullptr;

        AnimatorComponent* previewed = mShowsClip ? GetAnimator() : nullptr;
        if (mSelection.Follow(selected))
        {
            if (previewed != nullptr)
            {
                previewed->Stop();
            }
            ResetPreview();
            mTrackIndex = -1;
            mKeyIndex = IAnimationTrack::NoKey;
            mClip = nullptr;
            const Shared<AnimatorController>& controller = mSelection.GetController();
            if (controller != nullptr)
            {
                // The clip of the state the animator is in, else the first one.
                const CoreEngine::AnimatorState* state = controller->GetState(mSelection.GetAnimator()->GetCurrentState());
                mClip = state != nullptr && state->Clip != nullptr ? state->Clip : (controller->GetClips().empty() ? nullptr : controller->GetClips().front());
            }
        }

        // The clip, track and key may have been removed meanwhile.
        if (mSelection.GetController() != nullptr && mClip != nullptr)
        {
            const auto& clips = mSelection.GetController()->GetClips();
            if (std::find(clips.begin(), clips.end(), mClip) == clips.end())
            {
                ResetPreview(); // It played that clip, not the one shown now
                mClip = clips.empty() ? nullptr : clips.front();
                mTrackIndex = -1;
            }
        }
        // Tracks may have gone or come back before it (Undo). One whose path changed is still at its index.
        if (mClip != nullptr && mTrackIndex >= 0)
        {
            const IAnimationTrack* same = mClip->FindTrack(mTrackPath, mTrackProperty);
            const auto& tracks = mClip->GetTracks();
            for (size_t i = 0; i < tracks.size(); ++i)
            {
                if (tracks[i].get() == same)
                {
                    mTrackIndex = static_cast<int>(i);
                }
            }
        }
        if (mClip == nullptr || mTrackIndex >= static_cast<int>(mClip->GetTracks().size()) || mTrackIndex < 0)
        {
            mTrackIndex = mClip != nullptr && !mClip->GetTracks().empty() ? 0 : -1;
            mKeyIndex = IAnimationTrack::NoKey;
        }
        RememberTrack();
        IAnimationTrack* track = GetTrack();
        if (track == nullptr || mKeyIndex >= track->GetKeyCount() || track->GetKeyTime(mKeyIndex) != mKeyTime)
        {
            mKeyIndex = IAnimationTrack::NoKey;
        }

        const bool hasController = mSelection.GetController() != nullptr;
        mContent->Show(hasController);
        if (hasController)
        {
            mEmpty->Hide();
            RebuildClipChoice();
            RebuildTrackList();
            UpdateClipControls();
            UpdateKeyControls();
            UpdateTimeline();
        }
        else
        {
            mEmpty->ShowFor(selected);
        }
        Layout();
    }

    void AnimationPanel::ShowClip(const Shared<AnimationClip>& clip)
    {
        if (clip == nullptr || clip == mClip)
        {
            return;
        }
        EndPreview();
        mClip = clip;
        mTrackIndex = -1;
        mKeyIndex = IAnimationTrack::NoKey;
        Rebuild();
    }

    void AnimationPanel::RebuildClipChoice()
    {
        mClipChoice->Clear();
        int selection = wxNOT_FOUND;
        const auto& clips = mSelection.GetController()->GetClips();
        for (size_t i = 0; i < clips.size(); ++i)
        {
            mClipChoice->Append(wxString::FromUTF8(clips[i]->GetName()));
            if (clips[i] == mClip)
            {
                selection = static_cast<int>(i);
            }
        }
        mClipChoice->SetSelection(selection);
    }

    void AnimationPanel::RebuildTrackList()
    {
        mTrackList->Clear();
        if (mClip != nullptr)
        {
            for (const Unique<IAnimationTrack>& track : mClip->GetTracks())
            {
                mTrackList->Append(wxString::FromUTF8(GetTrackLabel(*track)));
            }
        }
        if (mTrackIndex >= 0)
        {
            mTrackList->SetSelection(mTrackIndex);
        }
        mRemoveTrackButton->Enable(mTrackIndex >= 0);
    }

    void AnimationPanel::UpdateClipControls()
    {
        const bool hasClip = mClip != nullptr;
        mWrapChoice->Enable(hasClip);
        mLengthSpin->Enable(hasClip);
        mPlayButton->Enable(hasClip);
        mPlayButton->SetLabel(mPreviewing ? "Pause" : "Preview");
        if (hasClip)
        {
            mWrapChoice->SetSelection(static_cast<int>(mClip->GetWrapMode()));
            mLengthSpin->SetValue(mClip->GetLength());
        }
        mTimeSpin->SetValue(mTime);
    }

    void AnimationPanel::UpdateKeyControls()
    {
        IAnimationTrack* track = GetTrack();
        mAddKeyButton->Enable(track != nullptr);
        const bool hasKey = track != nullptr && mKeyIndex < track->GetKeyCount();
        mDeleteKeyButton->Enable(hasKey);
        if (hasKey)
        {
            mKeyTime = track->GetKeyTime(mKeyIndex);
            mInterpolationChoice->SetSelection(static_cast<int>(track->GetKeyInterpolation(mKeyIndex)));
        }
    }

    void AnimationPanel::UpdateTimeline()
    {
        std::vector<float> keys;
        if (IAnimationTrack* track = GetTrack())
        {
            for (size_t i = 0; i < track->GetKeyCount(); ++i)
            {
                keys.push_back(track->GetKeyTime(i));
            }
        }
        mTimeline->SetLength(mClip != nullptr ? mClip->GetDuration() : 1.f);
        mTimeline->SetKeys(std::move(keys), mKeyIndex);
        mTimeline->SetTime(mTime);
    }

    void AnimationPanel::SetPreviewTime(float time)
    {
        mTime = std::max(time, 0.f);
        AnimatorComponent* animator = GetAnimator();
        if (animator != nullptr && mClip != nullptr)
        {
            animator->PreviewClip(*mClip, mTime);
            mShowsClip = animator->IsPosing(); // Not a clip without tracks
        }
        mTimeSpin->SetValue(mTime);
        mTimeline->SetTime(mTime);
    }

    void AnimationPanel::PausePreview()
    {
        if (!mPreviewing)
        {
            return;
        }
        mPreviewing = false;
        mPlayButton->SetLabel("Preview");
        ShowPreviewedValues(); // The ones where the preview stopped
    }

    void AnimationPanel::EndPreview()
    {
        AnimatorComponent* animator = GetAnimator();
        if (mShowsClip && animator != nullptr)
        {
            animator->Stop();
        }
        ResetPreview();
        ShowPreviewedValues();
    }

    void AnimationPanel::ResetPreview()
    {
        mPreviewing = false;
        mShowsClip = false;
        mTime = 0.f;
        mPlayButton->SetLabel("Preview");
        mTimeSpin->SetValue(mTime);
        mTimeline->SetTime(mTime);
    }

    bool AnimationPanel::IsDraggingKey() const
    {
        return mTimeline->IsDraggingKey();
    }

    void AnimationPanel::FinishDrag()
    {
        if (IsDraggingKey())
        {
            mTimeline->EndDrag();
        }
    }

    void AnimationPanel::NotifyChanged(const std::string& name)
    {
        if (mEditor != nullptr)
        {
            mEditor->NotifyComponentsChanged(name);
        }
    }

    void AnimationPanel::ShowPreviewedValues()
    {
        if (mEditor != nullptr)
        {
            mEditor->RefreshInspector();
        }
    }

    void AnimationPanel::Tick(float frameTime)
    {
        const float deltaTime = std::min(frameTime, 0.1f); // A stall must not make the preview jump
        if (mEditor == nullptr)
        {
            return;
        }

        AnimatorComponent* animator = GetAnimator();
        if (animator == nullptr || mClip == nullptr)
        {
            mPreviewing = false;
            return;
        }

        if (animator->IsPlaying())
        {
            // The state machine plays: follow it when it is in this clip's state.
            if (mPreviewing)
            {
                mPlayButton->SetLabel("Preview");
            }
            mPreviewing = false;
            mShowsClip = false;
            const CoreEngine::AnimatorState* state = animator->GetController()->GetState(animator->GetCurrentState());
            if (state != nullptr && state->Clip == mClip)
            {
                mTime = mClip->WrapTime(animator->GetCurrentStateTime());
                mTimeline->SetTime(mTime);
                mTimeSpin->SetValue(mTime);
            }
            return;
        }

        if (mShowsClip && !animator->IsPosing())
        {
            ResetPreview(); // Stopped by the Animator panel or for an export
        }
        if (mPreviewing)
        {
            mPreviewClock += deltaTime;
            const float duration = mClip->GetDuration();
            if (!mClip->IsLooping() && mPreviewClock >= duration)
            {
                SetPreviewTime(duration);
                PausePreview();
            }
            else
            {
                SetPreviewTime(mClip->WrapTime(mPreviewClock));
            }
        }
    }

    void AnimationPanel::OnNewClip()
    {
        if (mSelection.GetController() == nullptr)
        {
            return;
        }
        std::vector<std::string> names;
        for (const Shared<AnimationClip>& clip : mSelection.GetController()->GetClips())
        {
            names.push_back(clip->GetName());
        }
        const wxString name = wxGetTextFromUser("Name of the new clip:", "New Clip", wxString::FromUTF8(AnimationEditing::MakeUniqueName("Clip", names)), this);
        if (name.IsEmpty())
        {
            return;
        }
        ShowClip(mSelection.GetController()->CreateClip(AnimationEditing::MakeUniqueName(name.utf8_string(), names)));
        NotifyChanged("New Clip");
    }

    void AnimationPanel::OnRenameClip()
    {
        if (mClip == nullptr)
        {
            return;
        }
        const wxString name = wxGetTextFromUser("New name of the clip:", "Rename Clip", wxString::FromUTF8(mClip->GetName()), this);
        if (!name.IsEmpty())
        {
            mClip->SetName(name.utf8_string());
            RebuildClipChoice();
            NotifyChanged("Rename Clip");
        }
    }

    void AnimationPanel::OnDeleteClip()
    {
        if (mClip == nullptr || mSelection.GetController() == nullptr)
        {
            return;
        }
        const wxString message = wxString::FromUTF8("Delete the clip '" + mClip->GetName() + "'? The states playing it will play nothing.");
        if (wxMessageBox(message, "Delete Clip", wxYES_NO | wxICON_QUESTION, this) != wxYES)
        {
            return;
        }
        EndPreview();
        mSelection.GetController()->RemoveClip(mClip.get());
        mClip = nullptr;
        Rebuild();
        NotifyChanged("Delete Clip");
    }

    void AnimationPanel::OnAddTrack()
    {
        Node* selected = mEditor != nullptr ? mEditor->GetSelected() : nullptr;
        if (selected == nullptr || mClip == nullptr || GetAnimator() == nullptr)
        {
            return;
        }

        // The properties of the selected node's components.
        std::vector<const CoreEngine::IAnimatableProperty*> properties;
        wxMenu menu;
        for (const Unique<CoreEngine::IAnimatableProperty>& property : CoreEngine::AnimatablePropertyRegistry::GetInstance().GetAll())
        {
            if (property->IsAvailableOn(*selected))
            {
                menu.Append(static_cast<int>(properties.size()) + 1, wxString::FromUTF8(property->GetName()));
                properties.push_back(property.get());
            }
        }
        if (properties.empty())
        {
            menu.Append(wxID_ANY, wxString::FromUTF8(selected->GetName() + " has no animatable component"))->Enable(false);
        }

        const int choice = GetPopupMenuSelectionFromUser(menu);
        if (choice < 1 || choice > static_cast<int>(properties.size()))
        {
            return;
        }

        const std::string path = AnimationEditing::MakeTargetPath(*mSelection.GetNode(), *selected);
        IAnimationTrack* track = mClip->AddTrack(path, properties[choice - 1]->GetName());
        if (track == nullptr)
        {
            return;
        }
        // Starts with the current value at the playhead.
        track->RecordKey(*selected, mTime, GetChosenInterpolation());
        const auto& tracks = mClip->GetTracks();
        for (size_t i = 0; i < tracks.size(); ++i)
        {
            if (tracks[i].get() == track)
            {
                mTrackIndex = static_cast<int>(i);
            }
        }
        mKeyIndex = track->FindKey(mTime);
        RememberTrack();
        RebuildTrackList();
        UpdateKeyControls();
        UpdateTimeline();
        NotifyChanged("Add Track");
    }

    void AnimationPanel::OnRemoveTrack()
    {
        IAnimationTrack* track = GetTrack();
        if (track == nullptr)
        {
            return;
        }
        mClip->RemoveTrack(track);
        mTrackIndex = mClip->GetTracks().empty() ? -1 : 0;
        mKeyIndex = IAnimationTrack::NoKey;
        RememberTrack();
        RebuildTrackList();
        UpdateKeyControls();
        UpdateTimeline();
        NotifyChanged("Remove Track");
    }

    void AnimationPanel::OnAddKey()
    {
        IAnimationTrack* track = GetTrack();
        Node* target = track != nullptr ? GetTrackTarget(*track) : nullptr;
        if (target == nullptr)
        {
            if (track != nullptr)
            {
                wxMessageBox(wxString::FromUTF8("The node '" + track->GetTargetPath() + "' of this track or its component is missing."), "Add Key", wxOK | wxICON_WARNING, this);
            }
            return;
        }
        if (!track->RecordKey(*target, mTime, GetChosenInterpolation()))
        {
            wxMessageBox("The node of this track doesn't have the property's component any more.", "Add Key", wxOK | wxICON_WARNING, this);
            return;
        }
        mKeyIndex = track->FindKey(mTime);
        RebuildTrackList();
        UpdateKeyControls();
        UpdateTimeline();
        NotifyChanged("Add Key");
    }

    void AnimationPanel::OnDeleteKey()
    {
        IAnimationTrack* track = GetTrack();
        if (track == nullptr || mKeyIndex >= track->GetKeyCount())
        {
            return;
        }
        track->RemoveKey(mKeyIndex);
        mKeyIndex = IAnimationTrack::NoKey;
        RebuildTrackList();
        UpdateKeyControls();
        UpdateTimeline();
        NotifyChanged("Delete Key");
    }
}
