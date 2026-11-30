#pragma once
#include <pch.h>
#include <wx/panel.h>
#include <vector>

class wxButton;
class wxTextCtrl;
class wxPropertyGrid;
class wxPropertyGridEvent;

namespace Editor
{
    class EditorApplication;
    class IComponentInspector;

    // The selected node: its name, Add Component / Remove Component, and one property grid category per component
    // (shown by its IComponentInspector, with an Enabled checkbox). Edits are applied to the components right away.
    class InspectorPanel : public wxPanel
    {
    public:
        explicit InspectorPanel(wxWindow* parent);
        ~InspectorPanel() override;

        // Null detaches (the grid is cleared).
        void SetEditor(EditorApplication* editor);
        // Shows the editor's selected node again.
        void Rebuild();

    private:
        void OnPropertyChanged(wxPropertyGridEvent& event);
        void ApplyName();
        void ShowComponentMenu(bool add);

    private:
        EditorApplication* mEditor = nullptr; // Borrowed
        std::vector<Unique<IComponentInspector>> mInspectors;
        wxTextCtrl* mName = nullptr;
        wxButton* mAddButton = nullptr;
        wxButton* mRemoveButton = nullptr;
        wxPropertyGrid* mGrid = nullptr;
    };
}
