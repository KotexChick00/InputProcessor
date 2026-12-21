#include <Editor/Viewport/FrameStatistics.hpp>
#include <format>

namespace Editor
{
    FrameStatistics::FrameStatistics(float intervalSeconds)
        : mInterval(intervalSeconds)
    {
    }

    bool FrameStatistics::AddFrame(float deltaTime)
    {
        if (deltaTime < 0.0f)
        {
            return false;
        }

        ++mFrames;
        mTime += deltaTime;
        if (mTime < mInterval || mTime <= 0.0f)
        {
            return false;
        }

        mFrameMilliseconds = mTime * 1000.0f / static_cast<float>(mFrames);
        mFramesPerSecond = 1000.0f / mFrameMilliseconds;
        mFrames = 0;
        mTime = 0.0f;
        return true;
    }

    std::string FrameStatistics::Format() const
    {
        return std::format("{:.1f} FPS ({:.2f} ms)", mFramesPerSecond, mFrameMilliseconds);
    }
}
