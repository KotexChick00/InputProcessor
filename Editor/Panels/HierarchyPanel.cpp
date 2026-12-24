#include <Editor/Panels/HierarchyPanel.hpp>
#include <Editor/EditorApplication.hpp>
#include <wx/button.h>
#include <wx/menu.h>
#include <wx/sizer.h>

namespace Editor
{
    using CoreEngine::Node;

    namespace
    {
        class NodeItemData : public wxTreeItemData
        {
        public:
            NodeItemData(Node* node, SceneNodeId id)
                : NodeRef(node)
                , Id(id)
            {
            }

            Node* NodeRef; // Borrowed, may be stale until the next Rebuild
            SceneNodeId Id;
        };

        enum MenuID
        {
            ID_AddFirst = 1, // One ID per NodePreset from here
            ID_Rename = 1000,
            ID_Delete,
        };

        void AppendPresets(wxMenu& menu)
        {
            for (int preset = 0; preset < static_cast<int>(NodePreset::Count); ++preset)
            {
                menu.Append(ID_AddFirst + preset, GetNodePresetName(static_cast<NodePreset>(preset)));
            }
        }

        bool IsPresetID(int id)
        {
            return id >= ID_AddFirst && id < ID_AddFirst + static_cast<int>(NodePreset::Count);
        }
    }

    HierarchyPanel::HierarchyPanel(wxWindow* parent)
        : wxPanel(parent, wxID_ANY)
    {
        auto* addButton = new wxButton(this, wxID_ANY, "+ Add");
        auto* deleteButton = new wxButton(this, wxID_ANY, "Delete");
        mTree = new wxTreeCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTR_DEFAULT_STYLE | wxTR_EDIT_LABELS | wxTR_SINGLE);

        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        buttons->Add(addButton, 1, wxRIGHT, 4);
        buttons->Add(deleteButton, 1);
        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(buttons, 0, wxEXPAND | wxALL, 4);
        sizer->Add(mTree, 1, wxEXPAND);
        SetSizer(sizer);

        addButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
        {
            if (mEditor != nullptr)
            {
                ShowAddMenu();
            }
        });
        deleteButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
        {
            if (mEditor != nullptr)
            {
                mEditor->DeleteNode(mEditor->GetSelected());
            }
        });

        mTree->Bind(wxEVT_TREE_SEL_CHANGED, &HierarchyPanel::OnSelectionChanged, this);
        mTree->Bind(wxEVT_TREE_BEGIN_LABEL_EDIT, &HierarchyPanel::OnBeginLabelEdit, this);
        mTree->Bind(wxEVT_TREE_END_LABEL_EDIT, &HierarchyPanel::OnEndLabelEdit, this);
        mTree->Bind(wxEVT_TREE_BEGIN_DRAG, &HierarchyPanel::OnBeginDrag, this);
        mTree->Bind(wxEVT_TREE_END_DRAG, &HierarchyPanel::OnEndDrag, this);
        mTree->Bind(wxEVT_TREE_ITEM_MENU, &HierarchyPanel::OnItemMenu, this);
        mTree->Bind(wxEVT_TREE_KEY_DOWN, &HierarchyPanel::OnKeyDown, this);
    }

    void HierarchyPanel::SetEditor(EditorApplication* editor)
    {
        mEditor = editor;
        mDragged = nullptr;
        Rebuild();
    }

    void HierarchyPanel::Rebuild()
    {
        mSyncing = true;
        mTree->Freeze();
        if (mTree->GetRootItem().IsOk())
        {
            RememberCollapsed(mTree->GetRootItem());
        }
        mTree->DeleteAllItems();
        if (mEditor != nullptr && mEditor->GetSceneRoot() != nullptr)
        {
            Node& root = *mEditor->GetSceneRoot();
            const wxTreeItemId rootItem = mTree->AddRoot(
                wxString::FromUTF8(root.GetName()), -1, -1, new NodeItemData(&root, mEditor->GetNodeId(root))
            );
            for (const Unique<Node>& child : root.GetChildren())
            {
                AddItems(rootItem, *child);
            }
            mTree->ExpandAll();
            CollapseRemembered(rootItem);
        }
        mTree->Thaw();
        mSyncing = false;
        ShowSelection();
    }

    void HierarchyPanel::AddItems(const wxTreeItemId& parentItem, Node& node)
    {
        const wxTreeItemId item = mTree->AppendItem(
            parentItem, wxString::FromUTF8(node.GetName()), -1, -1, new NodeItemData(&node, mEditor->GetNodeId(node))
        );
        for (const Unique<Node>& child : node.GetChildren())
        {
            AddItems(item, *child);
        }
    }

    void HierarchyPanel::RememberCollapsed(const wxTreeItemId& item)
    {
        const auto* data = static_cast<const NodeItemData*>(mTree->GetItemData(item));
        // A leaf says nothing: a node that lost its children for a moment keeps what the user chose.
        if (!mTree->ItemHasChildren(item) || data == nullptr)
        {
            return;
        }
        if (mTree->IsExpanded(item))
        {
            mCollapsed.erase(data->Id);
        }
        else
        {
            mCollapsed.insert(data->Id);
        }
        wxTreeItemIdValue cookie;
        for (wxTreeItemId child = mTree->GetFirstChild(item, cookie); child.IsOk();
             child = mTree->GetNextChild(item, cookie))
        {
            RememberCollapsed(child);
        }
    }

    void HierarchyPanel::CollapseRemembered(const wxTreeItemId& item)
    {
        wxTreeItemIdValue cookie;
        for (wxTreeItemId child = mTree->GetFirstChild(item, cookie); child.IsOk();
             child = mTree->GetNextChild(item, cookie))
        {
            CollapseRemembered(child);
        }
        const auto* data = static_cast<const NodeItemData*>(mTree->GetItemData(item));
        if (data != nullptr && mCollapsed.contains(data->Id))
        {
            mTree->Collapse(item);
        }
    }

    void HierarchyPanel::ShowSelection()
    {
        mSyncing = true;
        const Node* selected = mEditor != nullptr ? mEditor->GetSelected() : nullptr;
        const wxTreeItemId root = mTree->GetRootItem();
        const wxTreeItemId item = selected != nullptr && root.IsOk() ? FindItem(root, selected) : wxTreeItemId();
        if (item.IsOk())
        {
            if (mTree->GetSelection() != item)
            {
                mTree->SelectItem(item);
            }
            mTree->EnsureVisible(item);
        }
        else
        {
            mTree->UnselectAll();
        }
        mSyncing = false;
    }

    void HierarchyPanel::BeginRename(Node* node)
    {
        const wxTreeItemId root = mTree->GetRootItem();
        if (node == nullptr || !root.IsOk())
        {
            return;
        }
        const wxTreeItemId item = FindItem(root, node);
        if (item.IsOk())
        {
            mTree->SetFocus();
            mTree->EditLabel(item);
        }
    }

    wxTreeItemId HierarchyPanel::FindItem(const wxTreeItemId& from, const Node* node) const
    {
        if (const auto* data = static_cast<const NodeItemData*>(mTree->GetItemData(from)); data != nullptr && data->NodeRef == node)
        {
            return from;
        }
        wxTreeItemIdValue cookie;
        for (wxTreeItemId child = mTree->GetFirstChild(from, cookie); child.IsOk(); child = mTree->GetNextChild(from, cookie))
        {
            if (const wxTreeItemId found = FindItem(child, node); found.IsOk())
            {
                return found;
            }
        }
        return wxTreeItemId();
    }

    Node* HierarchyPanel::GetNode(const wxTreeItemId& item) const
    {
        if (mEditor == nullptr || !item.IsOk())
        {
            return nullptr;
        }
        const auto* data = static_cast<const NodeItemData*>(mTree->GetItemData(item));
        return data != nullptr && mEditor->ContainsNode(data->NodeRef) ? data->NodeRef : nullptr;
    }

    void HierarchyPanel::ShowAddMenu()
    {
        wxMenu menu;
        AppendPresets(menu);
        const int id = GetPopupMenuSelectionFromUser(menu);
        if (mEditor != nullptr && IsPresetID(id))
        {
            mEditor->CreateNode(static_cast<NodePreset>(id - ID_AddFirst), nullptr);
        }
    }

    void HierarchyPanel::OnSelectionChanged(wxTreeEvent& event)
    {
        if (!mSyncing && mEditor != nullptr)
        {
            mEditor->Select(GetNode(event.GetItem()));
        }
    }

    void HierarchyPanel::OnBeginLabelEdit(wxTreeEvent& event)
    {
        if (GetNode(event.GetItem()) == nullptr)
        {
            event.Veto();
        }
    }

    void HierarchyPanel::OnEndLabelEdit(wxTreeEvent& event)
    {
        Node* node = GetNode(event.GetItem());
        if (event.IsEditCancelled() || node == nullptr)
        {
            return;
        }
        wxString label = event.GetLabel();
        const std::string name = label.Trim().Trim(false).utf8_string();
        if (!mEditor->RenameNode(node, name))
        {
            event.Veto(); // The item shows the name the node still has
        }
    }

    void HierarchyPanel::OnBeginDrag(wxTreeEvent& event)
    {
        Node* node = GetNode(event.GetItem());
        if (node != nullptr && !node->IsRoot())
        {
            mDragged = node;
            event.Allow();
        }
    }

    void HierarchyPanel::OnEndDrag(wxTreeEvent& event)
    {
        Node* dragged = mDragged;
        mDragged = nullptr;
        if (mEditor == nullptr || dragged == nullptr)
        {
            return;
        }
        // Dropped outside any item: back under the root.
        Node* target = GetNode(event.GetItem());
        mEditor->ReparentNode(dragged, target != nullptr ? target : mEditor->GetSceneRoot());
    }

    void HierarchyPanel::OnItemMenu(wxTreeEvent& event)
    {
        Node* node = GetNode(event.GetItem());
        if (node == nullptr)
        {
            return;
        }
        mEditor->Select(node);

        auto* addMenu = new wxMenu(); // Owned by menu
        AppendPresets(*addMenu);
        wxMenu menu;
        menu.AppendSubMenu(addMenu, "Add Child");
        menu.Append(ID_Rename, "Rename\tF2");
        menu.Append(ID_Delete, "Delete\tDel")->Enable(!node->IsRoot());
        const int id = GetPopupMenuSelectionFromUser(menu);

        if (mEditor == nullptr || !mEditor->ContainsNode(node))
        {
            return;
        }
        if (IsPresetID(id))
        {
            mEditor->CreateNode(static_cast<NodePreset>(id - ID_AddFirst), node);
        }
        else if (id == ID_Rename)
        {
            BeginRename(node);
        }
        else if (id == ID_Delete)
        {
            mEditor->DeleteNode(node);
        }
    }

    void HierarchyPanel::OnKeyDown(wxTreeEvent& event)
    {
        if (mEditor == nullptr)
        {
            event.Skip();
            return;
        }
        switch (event.GetKeyCode())
        {
        case WXK_DELETE:
            mEditor->DeleteNode(GetNode(mTree->GetSelection()));
            break;
        case WXK_F2:
            BeginRename(GetNode(mTree->GetSelection()));
            break;
        default:
            event.Skip();
            break;
        }
    }
}
