#include <Editor/Panels/InspectorPanel.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/Inspectors/AnimatorInspector.hpp>
#include <Editor/Inspectors/CameraInspector.hpp>
#include <Editor/Inspectors/DirectionalLightInspector.hpp>
#include <Editor/Inspectors/MaterialInspector.hpp>
#include <Editor/Inspectors/MeshConfigInspector.hpp>
#include <Editor/Inspectors/MeshInspector.hpp>
#include <Editor/Inspectors/PointLightInspector.hpp>
#include <Editor/Inspectors/SkyboxInspector.hpp>
#include <Editor/Inspectors/SpotLightInspector.hpp>
#include <Editor/Inspectors/TransformInspector.hpp>
#include <wx/button.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/propgrid/propgrid.h>

namespace Editor
{
    using CoreEngine::Node;

    namespace
    {
        constexpr const char* EnabledField = "Enabled";
        // Idle passes between closing the selected property's editor and recreating the grid: the grid deletes the
        // closed control on idle, and the combo box popup finishes closing.
        constexpr int IdlePassesBeforeRebuild = 2;
    }

    InspectorPanel::InspectorPanel(wxWindow* parent)
        : wxPanel(parent, wxID_ANY)
    {
        wxPropertyGrid::RegisterAdditionalEditors(); // Spin editors

        mName = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
        mAddButton = new wxButton(this, wxID_ANY, "Add Component");
        mRemoveButton = new wxButton(this, wxID_ANY, "Remove Component");
        mGrid = new wxPropertyGrid(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxPG_DEFAULT_STYLE | wxPG_SPLITTER_AUTO_CENTER);

        auto* nameRow = new wxBoxSizer(wxHORIZONTAL);
        nameRow->Add(new wxStaticText(this, wxID_ANY, "Name"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
        nameRow->Add(mName, 1);
        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        buttons->Add(mAddButton, 1, wxRIGHT, 4);
        buttons->Add(mRemoveButton, 1);
        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(nameRow, 0, wxEXPAND | wxALL, 4);
        sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        sizer->Add(mGrid, 1, wxEXPAND);
        SetSizer(sizer);

        mName->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { ApplyName(); });
        mName->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event)
        {
            ApplyName();
            event.Skip();
        });
        mAddButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ShowComponentMenu(true); });
        mRemoveButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ShowComponentMenu(false); });
        mGrid->Bind(wxEVT_PG_CHANGED, &InspectorPanel::OnPropertyChanged, this);
        Bind(wxEVT_IDLE, &InspectorPanel::OnIdle, this);

        RebuildNow();
    }

    InspectorPanel::~InspectorPanel() = default;

    void InspectorPanel::SetEditor(EditorApplication* editor)
    {
        mEditor = editor;
        mInspectors.clear();
        if (editor != nullptr)
        {
            mInspectors.push_back(std::make_unique<TransformInspector>());
            mInspectors.push_back(std::make_unique<MeshInspector>());
            mInspectors.push_back(std::make_unique<MaterialInspector>(editor->GetTextureLibrary()));
            mInspectors.push_back(std::make_unique<MeshConfigInspector>(editor->GetConfiguration().RendererConfig));
            mInspectors.push_back(std::make_unique<DirectionalLightInspector>());
            mInspectors.push_back(std::make_unique<PointLightInspector>());
            mInspectors.push_back(std::make_unique<SpotLightInspector>());
            mInspectors.push_back(std::make_unique<CameraInspector>());
            mInspectors.push_back(std::make_unique<SkyboxInspector>(editor->GetTextureLibrary()));
            mInspectors.push_back(std::make_unique<AnimatorInspector>());
        }
        // Now: the categories point to the inspectors just replaced (attach/detach, not from a grid event)
        mRebuildPending = false;
        mGrid->ClearSelection(false);
        RebuildNow();
    }

    void InspectorPanel::Rebuild()
    {
        if (mRebuildPending)
        {
            return;
        }
        if (mGrid->GetSelection() == nullptr)
        {
            RebuildNow();
            return;
        }
        mGrid->ClearSelection(false); // Hides the editor control; the grid destroys it on idle
        mRebuildPending = true;
        mIdlePassesToWait = IdlePassesBeforeRebuild;
    }

    void InspectorPanel::OnIdle(wxIdleEvent& event)
    {
        event.Skip();
        if (!mRebuildPending)
        {
            return;
        }
        // A property selected again meanwhile opened a new editor control: close it and wait again
        if (mGrid->GetSelection() != nullptr)
        {
            mGrid->ClearSelection(false);
            mIdlePassesToWait = IdlePassesBeforeRebuild;
        }
        if (mIdlePassesToWait > 0)
        {
            --mIdlePassesToWait;
            event.RequestMore();
            return;
        }
        mRebuildPending = false;
        RebuildNow();
    }

    void InspectorPanel::RebuildNow()
    {
        Node* node = mEditor != nullptr ? mEditor->GetSelected() : nullptr;

        mGrid->Freeze();
        mGrid->Clear();
        mName->ChangeValue(node != nullptr ? wxString::FromUTF8(node->GetName()) : wxString());
        mName->Enable(node != nullptr);
        mAddButton->Enable(node != nullptr);
        mRemoveButton->Enable(node != nullptr);

        if (node != nullptr)
        {
            for (const Unique<IComponentInspector>& inspector : mInspectors)
            {
                if (!inspector->Has(*node))
                {
                    continue;
                }
                const std::string name = inspector->GetName();
                wxPGProperty* category = mGrid->Append(new wxPropertyCategory(name, "Category." + name));
                category->SetClientData(inspector.get());
                PropertyBuilder builder(*mGrid, category, name);
                builder.AddBool(EnabledField, inspector->IsEnabled(*node));
                inspector->Populate(builder, *node);
            }
            mGrid->ExpandAll();
        }
        mGrid->Thaw();
    }

    void InspectorPanel::OnPropertyChanged(wxPropertyGridEvent& event)
    {
        Node* node = mEditor != nullptr ? mEditor->GetSelected() : nullptr;
        wxPGProperty* property = event.GetProperty();
        if (node == nullptr || property == nullptr)
        {
            return;
        }

        // The field is the property right under the category (a vector's X / Y / Z belong to their parent).
        wxPGProperty* field = property;
        while (field->GetParent() != nullptr && !field->GetParent()->IsCategory() && !field->GetParent()->IsRoot())
        {
            field = field->GetParent();
        }
        wxPGProperty* category = field->GetParent();
        auto* inspector = category != nullptr && category->IsCategory() ? static_cast<IComponentInspector*>(category->GetClientData()) : nullptr;
        if (inspector == nullptr || !inspector->Has(*node))
        {
            return;
        }

        PropertyChange change;
        change.Field = field->GetLabel().utf8_string();
        change.FieldProperty = field;
        if (change.Field == EnabledField)
        {
            inspector->SetEnabled(*node, PropertyReader::ReadBool(*field));
        }
        else if (inspector->Apply(*node, change))
        {
            mEditor->NotifyComponentsChanged(); // Rebuilt after this event
        }
    }

    void InspectorPanel::ApplyName()
    {
        if (mEditor != nullptr && mEditor->GetSelected() != nullptr)
        {
            wxString name = mName->GetValue();
            name.Trim().Trim(false);
            if (name.empty())
            {
                mName->ChangeValue(wxString::FromUTF8(mEditor->GetSelected()->GetName()));
                return;
            }
            mEditor->RenameNode(mEditor->GetSelected(), name.utf8_string());
        }
    }

    void InspectorPanel::ShowComponentMenu(bool add)
    {
        Node* node = mEditor != nullptr ? mEditor->GetSelected() : nullptr;
        if (node == nullptr)
        {
            return;
        }

        wxMenu menu;
        for (size_t index = 0; index < mInspectors.size(); ++index)
        {
            if (mInspectors[index]->Has(*node) != add)
            {
                menu.Append(static_cast<int>(index) + 1, mInspectors[index]->GetName());
            }
        }
        if (menu.GetMenuItemCount() == 0)
        {
            menu.Append(9999, add ? "Every component is added" : "No component")->Enable(false);
        }

        const int id = GetPopupMenuSelectionFromUser(menu);
        node = mEditor != nullptr ? mEditor->GetSelected() : nullptr;
        if (node == nullptr || id < 1 || id > static_cast<int>(mInspectors.size()))
        {
            return;
        }
        IComponentInspector& inspector = *mInspectors[static_cast<size_t>(id) - 1];
        if (add)
        {
            inspector.Add(*node);
        }
        else
        {
            inspector.Remove(*node);
        }
        mEditor->NotifyComponentsChanged();
    }
}
