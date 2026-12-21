#pragma once
#include <pch.h>
#include <wx/panel.h>
#include <vector>

class wxButton;
class wxIdleEvent;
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
        // Shows the editor's selected node again. While a property is selected (its editor control, e.g. an enum's
        // combo box, may still use it after a change), the editor is closed first and the grid is recreated a few
        // idle passes later, once wxPropertyGrid has destroyed that control: clearing the grid earlier crashes.
        void Rebuild();

    private:
        // Recreates the grid now (no property may be in use by an editor control).
        void RebuildNow();
        void OnIdle(wxIdleEvent& event);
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
        bool mRebuildPending = false; // Rebuild() waits for the closed editor control to be destroyed
        int mIdlePassesToWait = 0;
    };
}
