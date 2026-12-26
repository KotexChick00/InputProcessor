#pragma once
#include "EditorSceneApplication.hpp" // PanelAnswers
#include "EditorTestApplication.hpp"
#include <Editor/Panels/HierarchyPanel.hpp>
#include <Editor/Panels/InspectorPanel.hpp>
#include <wx/treectrl.h>
#include <string>

// The Hierarchy under the mouse and the keys (drag and drop, its menu, Delete and F2), and the menus of its buttons and
// of the Inspector's. The events go to the tree itself.
class EditorHierarchyApplication : public EditorTestApplication
{
public:
    using EditorTestApplication::EditorTestApplication;

protected:
    std::vector<std::function<void()>> GetSteps() override
    {
        return {
            [this]() { MakeNodes(); },
            [this]() { DragChairOntoTable(); },
            [this]() { DragChairOutside(); },
            [this]() { CheckRefusedDrags(); },
            [this]() { CheckF2(); },
            [this]() { CheckOtherKeys(); },
            [this]() { CheckDeleteKey(); },
        // A popup menu can only be answered on Windows: elsewhere it would wait for the user.
#ifdef __WXMSW__
            [this]() { MakeNodes(); },
            [this]() { AddChildFromMenu(); },
            [this]() { RenameFromMenu(); },
            [this]() { DeleteFromMenu(); },
            [this]() { AddFromButton(); },
            [this]() { Select(GetNode("Table")); },
            [this]() { AddComponentFromButton(); },
            [this]() { RemoveComponentFromButton(); },
#endif
            [this]() { CheckDeleteButton(); },
        };
    }

private:
    static wxTreeCtrl& GetTree()
    {
        auto* tree = FindChild<wxTreeCtrl>(&GetPanel<Editor::HierarchyPanel>());
        assert(tree);
        return *tree;
    }

    static wxTreeItemId FindItem(const wxTreeItemId& from, const wxString& name)
    {
        if (GetTree().GetItemText(from) == name)
        {
            return from;
        }
        wxTreeItemIdValue cookie;
        for (wxTreeItemId child = GetTree().GetFirstChild(from, cookie); child.IsOk();
             child = GetTree().GetNextChild(from, cookie))
        {
            if (const wxTreeItemId found = FindItem(child, name); found.IsOk())
            {
                return found;
            }
        }
        return wxTreeItemId();
    }

    static wxTreeItemId GetItem(const wxString& name)
    {
        const wxTreeItemId item = FindItem(GetTree().GetRootItem(), name);
        assert(item.IsOk());
        return item;
    }

    static void SendToTree(wxEventType type, const wxTreeItemId& item)
    {
        wxTreeEvent event(type, &GetTree(), item);
        GetTree().ProcessWindowEvent(event);
    }

    static void PressKey(int code)
    {
        wxKeyEvent key(wxEVT_KEY_DOWN);
        key.m_keyCode = code;
        wxTreeEvent event(wxEVT_TREE_KEY_DOWN, &GetTree(), GetTree().GetSelection());
        event.SetKeyEvent(key);
        GetTree().ProcessWindowEvent(event);
    }

    CoreEngine::Node* GetNode(const std::string& name) const { return GetSceneRoot()->FindChild(name); }

    // Table and Chair side by side under the root.
    void MakeNodes()
    {
        NewScene();
        for (const char* name : {"Table", "Chair"})
        {
            CoreEngine::Node* node = CreateNode(Editor::NodePreset::Empty, nullptr);
            assert(RenameNode(node, name));
        }
    }

    // ----- Drag and drop -----

    void DragChairOntoTable()
    {
        SendToTree(wxEVT_TREE_BEGIN_DRAG, GetItem("Chair"));
        SendToTree(wxEVT_TREE_END_DRAG, GetItem("Table"));
        assert(!GetNode("Chair") && GetNode("Table")->FindChild("Chair"));
        assert(GetUndoName() == "Move Chair");
    }

    // Dropped outside any item: back under the root.
    void DragChairOutside()
    {
        SendToTree(wxEVT_TREE_BEGIN_DRAG, GetItem("Chair"));
        SendToTree(wxEVT_TREE_END_DRAG, wxTreeItemId());
        assert(GetNode("Chair") && GetNode("Table")->GetChildCount() == 0);
    }

    void CheckRefusedDrags()
    {
        assert(ReparentNode(GetNode("Chair"), GetNode("Table")));
        GetPanel<Editor::HierarchyPanel>().Rebuild();

        // The root isn't dragged, a node isn't dropped into itself, and a drop without a drag is none
        SendToTree(wxEVT_TREE_BEGIN_DRAG, GetTree().GetRootItem());
        SendToTree(wxEVT_TREE_END_DRAG, GetItem("Table"));
        SendToTree(wxEVT_TREE_BEGIN_DRAG, GetItem("Table"));
        SendToTree(wxEVT_TREE_END_DRAG, GetItem("Chair"));
        SendToTree(wxEVT_TREE_BEGIN_DRAG, GetItem("Table"));
        SendToTree(wxEVT_TREE_END_DRAG, GetItem("Table"));
        SendToTree(wxEVT_TREE_END_DRAG, GetItem("Table"));
        assert(GetSceneRoot()->GetChildCount() == 1 && GetNode("Table")->FindChild("Chair"));
    }

    // ----- Keys -----

    void CheckF2()
    {
        Select(GetNode("Table"));
        PressKey(WXK_F2);
        assert(GetTree().GetEditControl() != nullptr);
        GetTree().EndEditLabel(GetItem("Table"), true);
        assert(GetNode("Table"));
    }

    void CheckOtherKeys()
    {
        PressKey('X');
        PressKey(WXK_RETURN);
        assert(GetSelected() == GetNode("Table") && GetSceneRoot()->GetChildCount() == 1);
    }

    void CheckDeleteKey()
    {
        Select(nullptr);
        PressKey(WXK_DELETE); // Nothing selected
        Select(GetSceneRoot());
        PressKey(WXK_DELETE); // The root stays
        assert(GetNode("Table"));
        Select(GetNode("Table"));
        PressKey(WXK_DELETE);
        assert(GetSceneRoot()->GetChildCount() == 0 && !GetSelected());
    }

    // ----- Menus -----

    void AddChildFromMenu()
    {
        PanelAnswers answers;
        answers.Item = "Cube";
        SendToTree(wxEVT_TREE_ITEM_MENU, GetItem("Table"));
        assert(answers.Item.empty());
        const CoreEngine::Node* cube = GetNode("Table")->FindChild("Cube");
        assert(cube && GetSelected() == cube);
    }

    void RenameFromMenu()
    {
        PanelAnswers answers;
        answers.Item = "Rename";
        SendToTree(wxEVT_TREE_ITEM_MENU, GetItem("Chair"));
        assert(answers.Item.empty() && GetSelected() == GetNode("Chair"));
        assert(GetTree().GetEditControl() != nullptr);
        GetTree().EndEditLabel(GetItem("Chair"), true);
    }

    void DeleteFromMenu()
    {
        PanelAnswers answers;
        answers.Item = "Delete";
        SendToTree(wxEVT_TREE_ITEM_MENU, GetItem("Chair"));
        assert(answers.Item.empty() && !GetNode("Chair") && GetNode("Table"));
    }

    // "+ Add" makes a node under the root, whatever is selected.
    void AddFromButton()
    {
        Select(GetNode("Table"));
        PanelAnswers answers;
        answers.Item = "Sphere";
        PressButton<Editor::HierarchyPanel>("+ Add");
        assert(answers.Item.empty() && GetNode("Sphere") && GetSelected() == GetNode("Sphere"));
    }

    void AddComponentFromButton()
    {
        PanelAnswers answers;
        answers.Item = "Point Light";
        PressButton<Editor::InspectorPanel>("Add Component");
        assert(answers.Item.empty() && GetUndoName() == "Add Point Light");
    }

    void RemoveComponentFromButton()
    {
        PanelAnswers answers;
        answers.Item = "Point Light";
        PressButton<Editor::InspectorPanel>("Remove Component");
        assert(answers.Item.empty() && GetUndoName() == "Remove Point Light");
    }

    void CheckDeleteButton()
    {
        CoreEngine::Node* node = CreateNode(Editor::NodePreset::Empty, nullptr);
        const size_t count = GetSceneRoot()->GetChildCount();
        Select(node);
        PressButton<Editor::HierarchyPanel>("Delete");
        assert(GetSceneRoot()->GetChildCount() == count - 1 && !GetSelected());
        PressButton<Editor::HierarchyPanel>("Delete"); // Nothing selected any more
        assert(GetSceneRoot()->GetChildCount() == count - 1);
    }
};
