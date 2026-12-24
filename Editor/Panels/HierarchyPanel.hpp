#pragma once
#include <Editor/History/SceneNodeIds.hpp>
#include <wx/panel.h>
#include <wx/treectrl.h>
#include <unordered_set>

namespace CoreEngine
{
    class Node;
}

namespace Editor
{
    class EditorApplication;

    // The scene tree: one item per Node (the item data holds the Node*, checked with EditorApplication::ContainsNode
    // before use). Selecting an item selects the node; F2 / a slow click renames; drag and drop reparents (keeping the
    // world transform); right click opens Add child / Rename / Delete. The toolbar adds a node under the selection.
    class HierarchyPanel : public wxPanel
    {
    public:
        explicit HierarchyPanel(wxWindow* parent);

        // Null detaches (the tree is cleared).
        void SetEditor(EditorApplication* editor);
        // Rebuilds the tree from the scene and shows the selection. The branches the user closed stay closed.
        void Rebuild();
        // Selects the editor's selected node in the tree (without notifying the editor back).
        void ShowSelection();
        void BeginRename(CoreEngine::Node* node);

    private:
        void AddItems(const wxTreeItemId& parentItem, CoreEngine::Node& node);
        wxTreeItemId FindItem(const wxTreeItemId& from, const CoreEngine::Node* node) const;
        // Adds to mCollapsed, or takes out of it, every branch of the tree as it is now.
        void RememberCollapsed(const wxTreeItemId& item);
        void CollapseRemembered(const wxTreeItemId& item);
        // The live node of the item, or null.
        CoreEngine::Node* GetNode(const wxTreeItemId& item) const;
        // The "+ Add" button: a new node at the root, like the Create menu. "Add Child" of a node's own menu makes a
        // child.
        void ShowAddMenu();

        void OnSelectionChanged(wxTreeEvent& event);
        void OnBeginLabelEdit(wxTreeEvent& event);
        void OnEndLabelEdit(wxTreeEvent& event);
        void OnBeginDrag(wxTreeEvent& event);
        void OnEndDrag(wxTreeEvent& event);
        void OnItemMenu(wxTreeEvent& event);
        void OnKeyDown(wxTreeEvent& event);

    private:
        EditorApplication* mEditor = nullptr; // Borrowed
        wxTreeCtrl* mTree = nullptr;
        CoreEngine::Node* mDragged = nullptr;
        std::unordered_set<SceneNodeId> mCollapsed; // Also of deleted nodes: an undo brings their branch back closed
        bool mSyncing = false; // Set while the tree is changed by code: its selection events are ignored
    };
}
