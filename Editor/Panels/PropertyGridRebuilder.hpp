#pragma once
#include <pch.h>
#include <functional>
#include <vector>

class wxIdleEvent;
class wxPropertyGrid;
class wxWindow;

namespace Editor
{
    // Recreates the properties of a panel's grids at a moment when no editor control uses them. While a property is
    // selected, its editor control (e.g. an enum's combo box) may still use it after a change, and clearing the grid
    // then crashes. So the editor is closed first, and the grids are recreated a few idle passes later, once
    // wxPropertyGrid has destroyed that control.
    class PropertyGridRebuilder
    {
    public:
        // owner: the panel holding the grids; its idle events drive the wait, so it must own this object too.
        // rebuild: clears and fills every grid.
        PropertyGridRebuilder(wxWindow& owner, std::vector<wxPropertyGrid*> grids, std::function<void()> rebuild);

        // From anywhere, also from an event of a grid.
        void Request();
        // At once: not from an event of a grid.
        void RebuildNow();
        // The grids still show what they showed before Request().
        bool IsPending() const { return mPending; }

    private:
        bool IsEditing() const;
        // Hides the editor controls; the grids destroy them on idle.
        void CloseEditors();
        void OnIdle(wxIdleEvent& event);

    private:
        std::vector<wxPropertyGrid*> mGrids; // Borrowed (children of the owner)
        std::function<void()> mRebuild;
        bool mPending = false;
        int mIdlePassesToWait = 0;
    };
}
