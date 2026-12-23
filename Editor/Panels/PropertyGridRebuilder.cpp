#include <Editor/Panels/PropertyGridRebuilder.hpp>
#include <wx/propgrid/propgrid.h>
#include <algorithm>

namespace Editor
{
    namespace
    {
        // Idle passes between closing the editor controls and recreating the grids: a grid deletes the closed control on
        // idle, and the combo box popup finishes closing.
        constexpr int IdlePassesBeforeRebuild = 2;
    }

    PropertyGridRebuilder::PropertyGridRebuilder(
        wxWindow& owner, std::vector<wxPropertyGrid*> grids, std::function<void()> rebuild
    )
        : mGrids(std::move(grids))
        , mRebuild(std::move(rebuild))
    {
        owner.Bind(wxEVT_IDLE, &PropertyGridRebuilder::OnIdle, this);
    }

    void PropertyGridRebuilder::Request()
    {
        if (mPending)
        {
            return;
        }
        if (!IsEditing())
        {
            mRebuild();
            return;
        }
        CloseEditors();
        mPending = true;
    }

    void PropertyGridRebuilder::RebuildNow()
    {
        mPending = false;
        CloseEditors();
        mRebuild();
    }

    bool PropertyGridRebuilder::IsEditing() const
    {
        return std::ranges::any_of(mGrids, [](const wxPropertyGrid* grid) { return grid->GetSelection() != nullptr; });
    }

    void PropertyGridRebuilder::CloseEditors()
    {
        for (wxPropertyGrid* grid : mGrids)
        {
            grid->ClearSelection(false);
        }
        mIdlePassesToWait = IdlePassesBeforeRebuild;
    }

    void PropertyGridRebuilder::OnIdle(wxIdleEvent& event)
    {
        event.Skip();
        if (!mPending)
        {
            return;
        }
        if (IsEditing())
        {
            CloseEditors(); // A property selected meanwhile opened a new editor control: wait again
        }
        if (mIdlePassesToWait > 0)
        {
            --mIdlePassesToWait;
            event.RequestMore();
            return;
        }
        mPending = false;
        mRebuild();
    }
}
