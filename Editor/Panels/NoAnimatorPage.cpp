#include <Editor/Panels/NoAnimatorPage.hpp>
#include <Editor/Animation/AnimationEditing.hpp>
#include <Editor/EditorApplication.hpp>
#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

namespace Editor
{
    using CoreEngine::Node;

    NoAnimatorPage::NoAnimatorPage(wxWindow* parent)
        : wxPanel(parent)
    {
        mText = new wxStaticText(this, wxID_ANY, wxEmptyString);
        mAddButton = new wxButton(this, wxID_ANY, "Add Animator");
        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->AddStretchSpacer();
        sizer->Add(mText, 0, wxALIGN_CENTER | wxALL, 6);
        sizer->Add(mAddButton, 0, wxALIGN_CENTER | wxALL, 6);
        sizer->AddStretchSpacer();
        SetSizer(sizer);

        mAddButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            Node* selected = mEditor != nullptr ? mEditor->GetSelected() : nullptr;
            if (selected != nullptr)
            {
                AnimationEditing::EnsureAnimator(*selected);
                mEditor->NotifyComponentsChanged("Add Animator");
            }
        });
    }

    void NoAnimatorPage::ShowFor(const Node* selected)
    {
        mText->SetLabel(
            selected != nullptr
                ? wxString::FromUTF8(selected->GetName() + " and its parents have no Animator.")
                : wxString("Select a node to animate it.")
        );
        mAddButton->Enable(selected != nullptr);
        Layout(); // Centers the new text
        Show();
    }
}
