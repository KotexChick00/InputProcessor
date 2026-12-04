#pragma once
#include <pch.h>
#include <wx/panel.h>

class wxPropertyGrid;
class wxPropertyGridEvent;

namespace Editor
{
    class EditorApplication;

    // Scene-wide lighting settings (View > Lighting): the ambient and the shadow settings (CoreEngine::ShadowSettings:
    // on/off, Hard / PCF filtering and its radii, shadow map sizes, directional shadow distance). Edits go to the
    // editor right away, so the viewport shows them on the next frame.
    class LightingPanel : public wxPanel
    {
    public:
        explicit LightingPanel(wxWindow* parent);
        ~LightingPanel() override;

        // Null detaches (the grid is cleared).
        void SetEditor(EditorApplication* editor);
        // Shows the editor's current settings again.
        void Rebuild();

    private:
        void OnPropertyChanged(wxPropertyGridEvent& event);
        // Writes the editor's current settings into the existing properties, without recreating them: the property
        // just edited may still be used by its editor control (an enum's combo box measures its items through it).
        void RefreshValues();

    private:
        EditorApplication* mEditor = nullptr; // Borrowed
        wxPropertyGrid* mGrid = nullptr;
    };
}
