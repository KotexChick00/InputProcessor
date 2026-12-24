#pragma once
#include <pch.h>
#include <wx/panel.h>

class wxPropertyGrid;
class wxPropertyGridEvent;

namespace Editor
{
    class EditorApplication;

    // Scene-wide lighting settings (View > Lighting): the ambient, the light of the
    // skybox on the PBR materials (on/off, intensity), the tone mapping
    // with the exposure of the viewport's camera, and the shadow settings
    // (CoreEngine::ShadowSettings: on/off, Hard / PCF filtering and its radii, shadow
    // map sizes, directional shadow distance). Edits go to the editor
    // right away, so the viewport shows them on the next frame.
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
        // Shows the stored shadow settings (clamped, whole kernel radius) and which
        // fields apply, in place: the grid isn't rebuilt after a change, because
        // clearing it while the combo box of a choice (Soft Shadow, the map sizes) is
        // still alive frees the choices that combo box paints (crash in
        // wxPGComboBox::OnDrawItem).
        void RefreshShadowValues();

    private:
        EditorApplication* mEditor = nullptr; // Borrowed
        wxPropertyGrid* mGrid = nullptr;
    };
}
