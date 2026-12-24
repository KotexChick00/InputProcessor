#include <Editor/Panels/InspectorPanel.hpp>
#include <Editor/EditorApplication.hpp>
#include <Editor/History/ComponentRecorders.hpp>
#include <Editor/Inspectors/AnimatorInspector.hpp>
#include <Editor/Inspectors/CameraInspector.hpp>
#include <Editor/Inspectors/DirectionalLightInspector.hpp>
#include <Editor/Inspectors/MaterialInspector.hpp>
#include <Editor/Inspectors/MeshConfigInspector.hpp>
#include <Editor/Inspectors/MeshInspector.hpp>
#include <Editor/Inspectors/PointLightInspector.hpp>
#include <Editor/Inspectors/SkinInspectors.hpp>
#include <Editor/Inspectors/SkyboxInspector.hpp>
#include <Editor/Inspectors/SpotLightInspector.hpp>
#include <Editor/Inspectors/TransformInspector.hpp>
#include <Editor/Panels/PropertyGridRebuilder.hpp>
#include <wx/button.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/propgrid/propgrid.h>
#include <algorithm>
#include <format>

namespace Editor
{
    using CoreEngine::Node;

    namespace
    {
        constexpr const char* EnabledField = "Enabled";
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

        mRebuilder = std::make_unique<PropertyGridRebuilder>(*this, std::vector<wxPropertyGrid*>{mGrid}, [this]() {
            FillGrid();
        });
        mRebuilder->RebuildNow();
    }

    InspectorPanel::~InspectorPanel() = default;

    void InspectorPanel::SetEditor(EditorApplication* editor)
    {
        mEditor = editor;
        mShownNode = nullptr;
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
            mInspectors.push_back(std::make_unique<SkinnedMeshInspector>());
            mInspectors.push_back(std::make_unique<JointInspector>());
            for ([[maybe_unused]] const Unique<IComponentInspector>& inspector : mInspectors)
            {
                CORE_ASSERT(
                    ComponentRecorders::Find(inspector->GetName()) != nullptr && "Undo must know the component"
                );
            }
        }
        // Now: the categories point to the inspectors just replaced (attach/detach, not from a grid event)
        mRebuilder->RebuildNow();
    }

    void InspectorPanel::Rebuild()
    {
        mRebuilder->Request();
    }

    void InspectorPanel::NodeRemoving(const Node& node)
    {
        if (mShownNode == &node || node.IsAncestorOf(mShownNode))
        {
            mShownNode = nullptr;
        }
    }

    void InspectorPanel::FillGrid()
    {
        mShownNode = mEditor != nullptr ? mEditor->GetSelected() : nullptr;
        Node* node = mShownNode;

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
                if (inspector->CanDisable())
                {
                    builder.AddBool(EnabledField, inspector->IsEnabled(*node));
                }
                inspector->Populate(builder, *node);
            }
            mGrid->ExpandAll();
        }
        mGrid->Thaw();
    }

    void InspectorPanel::OnPropertyChanged(wxPropertyGridEvent& event)
    {
        Node* node = mShownNode;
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
        bool mustRebuild = false;
        if (change.Field == EnabledField)
        {
            inspector->SetEnabled(*node, PropertyReader::ReadBool(*field));
        }
        else
        {
            mustRebuild = inspector->Apply(*node, change);
        }

        const std::string fieldName = std::format("{} {}", inspector->GetName(), change.Field);
        mEditor->CommitEdit(
            "Change " + fieldName,
            PropertyEdit::GetMergeKey(*property, std::format("{}@{}", fieldName, node->GetEntityID()))
        );
        if (mustRebuild)
        {
            mEditor->RefreshInspector(); // Rebuilt after this event
        }
    }

    void InspectorPanel::ApplyName()
    {
        if (mShownNode != nullptr)
        {
            wxString name = mName->GetValue();
            name.Trim().Trim(false);
            if (!mEditor->RenameNode(mShownNode, name.utf8_string()))
            {
                mName->ChangeValue(wxString::FromUTF8(mShownNode->GetName()));
            }
        }
    }

    void InspectorPanel::ShowComponentMenu(bool add)
    {
        Node* node = mShownNode;
        if (node == nullptr)
        {
            return;
        }

        wxMenu menu;
        for (size_t index = 0; index < mInspectors.size(); ++index)
        {
            if (mInspectors[index]->Has(*node) != add && (!add || mInspectors[index]->CanAdd()))
            {
                menu.Append(static_cast<int>(index) + 1, mInspectors[index]->GetName());
            }
        }
        if (menu.GetMenuItemCount() == 0)
        {
            menu.Append(9999, add ? "Every component is added" : "No component")->Enable(false);
        }

        const int id = GetPopupMenuSelectionFromUser(menu);
        if (id < 1 || id > static_cast<int>(mInspectors.size()))
        {
            return;
        }
        const std::string name = mInspectors[static_cast<size_t>(id) - 1]->GetName();
        if (add)
        {
            AddComponent(name);
        }
        else
        {
            RemoveComponent(name);
        }
    }

    IComponentInspector* InspectorPanel::FindInspector(const std::string& name) const
    {
        const auto found = std::ranges::find_if(mInspectors, [&name](const Unique<IComponentInspector>& inspector) {
            return inspector->GetName() == name;
        });
        return found != mInspectors.end() ? found->get() : nullptr;
    }

    void InspectorPanel::AddComponent(const std::string& name)
    {
        IComponentInspector* inspector = FindInspector(name);
        if (inspector == nullptr || mShownNode == nullptr || inspector->Has(*mShownNode) || !inspector->CanAdd())
        {
            return;
        }
        inspector->Add(*mShownNode);
        mEditor->NotifyComponentsChanged("Add " + name);
    }

    void InspectorPanel::RemoveComponent(const std::string& name)
    {
        IComponentInspector* inspector = FindInspector(name);
        if (inspector == nullptr || mShownNode == nullptr || !inspector->Has(*mShownNode))
        {
            return;
        }
        inspector->Remove(*mShownNode);
        mEditor->NotifyComponentsChanged("Remove " + name);
    }

    void InspectorPanel::FinishEditing()
    {
        ApplyName();
        mGrid->CommitChangesFromEditor();
    }
}
