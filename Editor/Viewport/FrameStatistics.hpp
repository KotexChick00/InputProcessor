#pragma once
#include <string>

namespace Editor
{
    // Averages the frame time over a fixed interval, for the status bar. No window, no clock: the caller gives each
    // frame's duration, so the logic runs headless (see test_editor).
    class FrameStatistics
    {
    public:
        // intervalSeconds: real time of frames averaged per report.
        explicit FrameStatistics(float intervalSeconds = 0.5f);

        // Adds one frame. Returns true when the frames since the last report cover the interval and a new report
        // (GetFramesPerSecond / GetFrameMilliseconds / Format) is ready. A frame with a negative duration is ignored.
        bool AddFrame(float deltaTime);

        // The last report; 0 before the first one.
        float GetFramesPerSecond() const { return mFramesPerSecond; }
        float GetFrameMilliseconds() const { return mFrameMilliseconds; }

        // The last report as text, e.g. "60.0 FPS (16.67 ms)".
        std::string Format() const;

    private:
        float mInterval;
        unsigned int mFrames = 0;
        float mTime = 0.0f;
        float mFramesPerSecond = 0.0f;
        float mFrameMilliseconds = 0.0f;
    };
}
