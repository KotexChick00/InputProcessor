#pragma once
#include <wx/panel.h>

class wxButton;
class wxStaticText;

namespace CoreEngine
{
    class Node;
}

namespace Editor
{
    class EditorApplication;

    // What the Animator and Animation panels show when neither the selected node nor its parents have an animator: a
    // line saying so, and a button that adds one to the node.
    class NoAnimatorPage : public wxPanel
    {
    public:
        explicit NoAnimatorPage(wxWindow* parent);

        // Null detaches.
        void SetEditor(EditorApplication* editor) { mEditor = editor; }
        // selected: the node selected in the scene, null when none.
        void ShowFor(const CoreEngine::Node* selected);

    private:
        EditorApplication* mEditor = nullptr; // Borrowed
        wxStaticText* mText = nullptr;
        wxButton* mAddButton = nullptr;
    };
}
