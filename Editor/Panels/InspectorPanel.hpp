#pragma once
#include <pch.h>
#include <wx/panel.h>
#include <vector>

class wxButton;
class wxTextCtrl;
class wxPropertyGrid;
class wxPropertyGridEvent;

namespace CoreEngine
{
    class Node;
}

namespace Editor
{
    class EditorApplication;
    class IComponentInspector;
    class PropertyGridRebuilder;

    // The selected node: its name, Add Component / Remove Component, and one property grid category per component
    // (shown by its IComponentInspector, with an Enabled checkbox). Edits are applied to the components right away.
    class InspectorPanel : public wxPanel
    {
    public:
        explicit InspectorPanel(wxWindow* parent);
        ~InspectorPanel() override;

        // Null detaches (the grid is cleared).
        void SetEditor(EditorApplication* editor);
        // Shows the editor's selected node again (also from an event of the grid, see PropertyGridRebuilder).
        void Rebuild();
        // Called before node (and its descendants) is destroyed.
        void NodeRemoving(const CoreEngine::Node& node);
        // Adds the component (IComponentInspector::GetName) to the node shown here, or removes it from it.
        void AddComponent(const std::string& name);
        void RemoveComponent(const std::string& name);
        // Hands over the value that is still being typed.
        void FinishEditing();

    private:
        void FillGrid();
        void OnPropertyChanged(wxPropertyGridEvent& event);
        void ApplyName();
        void ShowComponentMenu(bool add);
        IComponentInspector* FindInspector(const std::string& name) const;

    private:
        EditorApplication* mEditor = nullptr; // Borrowed
        // The node the fields were filled for, which every edit goes to. It isn't always the selected one: the grid
        // gives the value still being typed in it when it is rebuilt, and by then another node is selected.
        CoreEngine::Node* mShownNode = nullptr;
        std::vector<Unique<IComponentInspector>> mInspectors;
        wxTextCtrl* mName = nullptr;
        wxButton* mAddButton = nullptr;
        wxButton* mRemoveButton = nullptr;
        wxPropertyGrid* mGrid = nullptr;
        Unique<PropertyGridRebuilder> mRebuilder;
    };
}
