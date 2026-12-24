#include <Editor/Panels/TimelineCtrl.hpp>
#include <wx/dcbuffer.h>
#include <wx/settings.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace Editor
{
    namespace
    {
        constexpr int Margin = 12;      // Pixels left and right of the time range
        constexpr int RulerHeight = 22; // The band with the tick labels
        constexpr int KeyRadius = 6;    // Half the diagonal of a key's diamond
        constexpr float SnapStep = 0.01f;
    }

    TimelineCtrl::TimelineCtrl(wxWindow* parent)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxSize(-1, 70))
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &TimelineCtrl::OnPaint, this);
        Bind(wxEVT_LEFT_DOWN, &TimelineCtrl::OnLeftDown, this);
        // The second press of a fast double click
        Bind(wxEVT_LEFT_DCLICK, &TimelineCtrl::OnLeftDown, this);
        Bind(wxEVT_LEFT_UP, &TimelineCtrl::OnLeftUp, this);
        Bind(wxEVT_MOTION, &TimelineCtrl::OnMotion, this);
        Bind(wxEVT_MOUSE_CAPTURE_LOST, &TimelineCtrl::OnCaptureLost, this);
        Bind(wxEVT_SIZE, [this](wxSizeEvent& event)
        {
            Refresh();
            event.Skip();
        });
    }

    void TimelineCtrl::SetLength(float seconds)
    {
        mLength = std::max(seconds, 1.f);
        Refresh();
    }

    void TimelineCtrl::SetTime(float seconds)
    {
        mTime = std::max(seconds, 0.f);
        Refresh();
    }

    void TimelineCtrl::SetKeys(std::vector<float> times, size_t selectedKey)
    {
        mKeys = std::move(times);
        mSelectedKey = selectedKey < mKeys.size() ? selectedKey : NoKey;
        Refresh();
    }

    float TimelineCtrl::GetPixelsPerSecond() const
    {
        // 15% of room after the length, so the last key isn't on the border.
        const int width = std::max(GetClientSize().x - 2 * Margin, 10);
        return static_cast<float>(width) / (mLength * 1.15f);
    }

    int TimelineCtrl::TimeToX(float time) const
    {
        return Margin + static_cast<int>(std::lround(time * GetPixelsPerSecond()));
    }

    float TimelineCtrl::XToTime(int x) const
    {
        return std::max(static_cast<float>(x - Margin) / GetPixelsPerSecond(), 0.f);
    }

    size_t TimelineCtrl::HitKey(const wxPoint& point) const
    {
        if (point.y < RulerHeight)
        {
            return NoKey;
        }
        // The selected key first: it is drawn on top.
        if (mSelectedKey != NoKey && std::abs(point.x - TimeToX(mKeys[mSelectedKey])) <= KeyRadius)
        {
            return mSelectedKey;
        }
        for (size_t i = 0; i < mKeys.size(); ++i)
        {
            if (std::abs(point.x - TimeToX(mKeys[i])) <= KeyRadius)
            {
                return i;
            }
        }
        return NoKey;
    }

    void TimelineCtrl::OnPaint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        const wxSize size = GetClientSize();
        const int keyRow = RulerHeight + (size.y - RulerHeight) / 2;

        dc.SetBackground(wxBrush(wxColour(52, 52, 56)));
        dc.Clear();
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(wxColour(38, 38, 42)));
        dc.DrawRectangle(0, 0, size.x, RulerHeight);

        // Labels every `step` seconds, at least 60 px apart; 5 minor ticks between them.
        static constexpr std::array<float, 9> Steps = {0.01f, 0.05f, 0.1f, 0.25f, 0.5f, 1.f, 2.f, 5.f, 10.f};
        const float pixelsPerSecond = GetPixelsPerSecond();
        float step = Steps.back();
        for (float candidate : Steps)
        {
            if (candidate * pixelsPerSecond >= 60.f)
            {
                step = candidate;
                break;
            }
        }
        const float visible = XToTime(size.x);
        dc.SetFont(wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT).Smaller());
        dc.SetTextForeground(wxColour(190, 190, 190));
        const int labelCount = static_cast<int>(visible / step) + 1;
        for (int label = 0; label <= labelCount; ++label)
        {
            for (int minor = 0; minor < 5; ++minor)
            {
                const float time = (static_cast<float>(label) + static_cast<float>(minor) / 5.f) * step;
                const int x = TimeToX(time);
                dc.SetPen(wxPen(minor == 0 ? wxColour(150, 150, 150) : wxColour(95, 95, 95)));
                dc.DrawLine(x, minor == 0 ? 4 : RulerHeight - 6, x, RulerHeight);
                if (minor == 0)
                {
                    dc.SetPen(wxPen(wxColour(64, 64, 70)));
                    dc.DrawLine(x, RulerHeight, x, size.y);
                    dc.DrawText(wxString::Format(step < 0.1f ? "%.2f" : (step < 1.f ? "%.1f" : "%.0f"), time), x + 3, 3);
                }
            }
        }

        // End of the clip.
        dc.SetPen(wxPen(wxColour(110, 110, 120), 1, wxPENSTYLE_SHORT_DASH));
        const int endX = TimeToX(mLength);
        dc.DrawLine(endX, RulerHeight, endX, size.y);

        // Keys.
        dc.SetPen(wxPen(wxColour(20, 20, 20)));
        for (size_t i = 0; i < mKeys.size(); ++i)
        {
            if (i == mSelectedKey)
            {
                continue;
            }
            const int x = TimeToX(mKeys[i]);
            const wxPoint diamond[4] = {{x, keyRow - KeyRadius}, {x + KeyRadius, keyRow}, {x, keyRow + KeyRadius}, {x - KeyRadius, keyRow}};
            dc.SetBrush(wxBrush(wxColour(200, 200, 200)));
            dc.DrawPolygon(4, diamond);
        }
        if (mSelectedKey != NoKey)
        {
            const int x = TimeToX(mKeys[mSelectedKey]);
            const wxPoint diamond[4] = {{x, keyRow - KeyRadius - 1}, {x + KeyRadius + 1, keyRow}, {x, keyRow + KeyRadius + 1}, {x - KeyRadius - 1, keyRow}};
            dc.SetBrush(wxBrush(wxColour(255, 190, 60)));
            dc.DrawPolygon(4, diamond);
        }

        // Playhead.
        const int playheadX = TimeToX(mTime);
        dc.SetPen(wxPen(wxColour(90, 170, 255), 2));
        dc.DrawLine(playheadX, 0, playheadX, size.y);
    }

    void TimelineCtrl::OnLeftDown(wxMouseEvent& event)
    {
        SetFocus();
        const size_t key = HitKey(event.GetPosition());
        if (key != NoKey)
        {
            mSelectedKey = key;
            mDrag = DragMode::Key;
            mPressX = event.GetX();
            mPressTime = mKeys[key];
            if (mSelectKeyCallback)
            {
                mSelectKeyCallback(key);
            }
        }
        else
        {
            mDrag = DragMode::Scrub;
            if (mScrubCallback)
            {
                mScrubCallback(XToTime(event.GetX()));
            }
        }
        if (!HasCapture())
        {
            CaptureMouse();
        }
        Refresh();
    }

    void TimelineCtrl::OnMotion(wxMouseEvent& event)
    {
        if (mDrag == DragMode::Scrub && mScrubCallback)
        {
            mScrubCallback(XToTime(event.GetX()));
        }
        else if (mDrag == DragMode::Key && mMoveKeyCallback && mSelectedKey != NoKey)
        {
            // Where it was pressed the key has its old time, which may lie between two notches: a click moves nothing
            const float notch = std::round(XToTime(event.GetX()) / SnapStep) * SnapStep;
            mSelectedKey = mMoveKeyCallback(mSelectedKey, event.GetX() == mPressX ? mPressTime : notch);
        }
    }

    void TimelineCtrl::OnLeftUp(wxMouseEvent&)
    {
        EndDrag();
    }

    void TimelineCtrl::OnCaptureLost(wxMouseCaptureLostEvent&)
    {
        EndDrag();
    }

    void TimelineCtrl::EndDrag()
    {
        const DragMode ended = mDrag;
        mDrag = DragMode::None;
        if (HasCapture())
        {
            ReleaseMouse();
        }
        if (ended == DragMode::Scrub && mScrubEndCallback)
        {
            mScrubEndCallback();
        }
        else if (ended == DragMode::Key && mMoveKeyEndCallback)
        {
            mMoveKeyEndCallback();
        }
    }
}
