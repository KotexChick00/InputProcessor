#pragma once
#include <pch.h>
#include <wx/panel.h>
#include <functional>
#include <vector>

class wxMouseEvent;
class wxMouseCaptureLostEvent;
class wxPaintEvent;

namespace Editor
{
    // The time ruler of the Animation panel: ticks in seconds, the playhead and the keys of the selected track
    // (diamonds). Dragging on the ruler or on empty space scrubs; clicking a key selects it, dragging it moves it
    // (snapped to 0.01 s) past the other keys. It only draws what it is given: the panel applies the changes through
    // the callbacks.
    class TimelineCtrl : public wxPanel
    {
    public:
        static constexpr size_t NoKey = static_cast<size_t>(-1);

        explicit TimelineCtrl(wxWindow* parent);

        // Seconds shown from 0 (at least 1 s).
        void SetLength(float seconds);
        void SetTime(float seconds);
        void SetKeys(std::vector<float> times, size_t selectedKey);

        // The playhead was dragged to a time.
        void SetScrubCallback(std::function<void(float)> callback) { mScrubCallback = std::move(callback); }
        // Called once when a scrub drag ends (mouse released or capture lost), not on every mouse move.
        void SetScrubEndCallback(std::function<void()> callback) { mScrubEndCallback = std::move(callback); }
        // A key was clicked (NoKey: none).
        void SetSelectKeyCallback(std::function<void(size_t)> callback) { mSelectKeyCallback = std::move(callback); }
        // A key is dragged to a time: returns its new index (keys stay sorted).
        void SetMoveKeyCallback(std::function<size_t(size_t, float)> callback) { mMoveKeyCallback = std::move(callback); }
        // Called once when a key drag ends (mouse released or capture lost).
        void SetMoveKeyEndCallback(std::function<void()> callback) { mMoveKeyEndCallback = std::move(callback); }
        bool IsDraggingKey() const { return mDrag == DragMode::Key; }
        // Ends the drag under way, as if the mouse was released.
        void EndDrag();

    private:
        void OnPaint(wxPaintEvent& event);
        void OnLeftDown(wxMouseEvent& event);
        void OnLeftUp(wxMouseEvent& event);
        void OnMotion(wxMouseEvent& event);
        void OnCaptureLost(wxMouseCaptureLostEvent& event);

        float GetPixelsPerSecond() const;
        int TimeToX(float time) const;
        float XToTime(int x) const;
        size_t HitKey(const wxPoint& point) const;

    private:
        enum class DragMode
        {
            None,
            Scrub,
            Key
        };

        float mLength = 1.f;
        float mTime = 0.f;
        std::vector<float> mKeys;
        size_t mSelectedKey = NoKey;
        DragMode mDrag = DragMode::None;
        int mPressX = 0; // Where the dragged key was pressed, and its time then
        float mPressTime = 0.f;

        std::function<void(float)> mScrubCallback;
        std::function<void()> mScrubEndCallback;
        std::function<void(size_t)> mSelectKeyCallback;
        std::function<size_t(size_t, float)> mMoveKeyCallback;
        std::function<void()> mMoveKeyEndCallback;
    };
}
