#pragma once
#include <pch.h>

namespace CoreEngine
{
    class CORE_API Time
    {
    public:
        // FOR CLIENT
        // Time passed to Update: the real time of the frame (since the previous frame), at most
        // ApplicationConfiguration::MaxFrameDeltaTime.
        CORE_FORCE_INLINE float GetDeltaTime() const { return mDeltaTime; }
        // What is left after the fixed steps of the frame, in [0, GetFixedDeltaTime()): how far the frame is into the
        // next fixed step (GetFixedRemainder() / GetFixedDeltaTime() interpolates between the last two fixed states).
        CORE_FORCE_INLINE float GetFixedRemainder() const { return mFixedRemainder; }
        // Step of every FixedUpdate (ApplicationConfiguration::FixedDeltaTime).
        CORE_FORCE_INLINE float GetFixedDeltaTime() const { return mFixedDeltaTime; }
        CORE_FORCE_INLINE float GetTimeScale() const { return mTimeScale; }
        CORE_FORCE_INLINE float GetTimeNow() const { return mTimeNow; }
        // Time the fixed steps have covered so far (GetTimeNow() - GetFixedTime() is the remainder).
        CORE_FORCE_INLINE float GetFixedTime() const { return mFixedTime; }
        CORE_FORCE_INLINE void SetTimeScale(float timeScale) { mTimeScale = timeScale; }

        // FOR CORE
        CORE_FORCE_INLINE void SetTimeNow(float timeNow) { mTimeNow = timeNow; }
        CORE_FORCE_INLINE void SetDeltaTime(float deltaTime) { mDeltaTime = deltaTime; }
        CORE_FORCE_INLINE void SetFixedDeltaTime(float fixedDeltaTime) { mFixedDeltaTime = fixedDeltaTime; }
        CORE_FORCE_INLINE void SetFixedTime(float fixedTime) { mFixedTime = fixedTime; }
        CORE_FORCE_INLINE void SetFixedRemainder(float fixedRemainder) { mFixedRemainder = fixedRemainder; }

        // Calls fixedUpdate(GetFixedDeltaTime()) once per whole fixed step between GetFixedTime() and GetTimeNow(),
        // moving GetFixedTime() forward by one step each time, then sets GetFixedRemainder(). The delta time of Update
        // isn't changed here (the Application sets it from the frame's real time).
        // When more than maxFrameDeltaTime is pending (breakpoint, window drag) the excess is dropped, so a long
        // frame can't make the next one longer and longer. Returns the number of fixed steps.
        template <typename TFixedUpdate>
        unsigned int StepFixed(float maxFrameDeltaTime, TFixedUpdate&& fixedUpdate)
        {
            float prevFrameTime = mFixedTime;
            if (mTimeNow - prevFrameTime > maxFrameDeltaTime)
            {
                prevFrameTime = mTimeNow - maxFrameDeltaTime;
            }

            unsigned int steps = 0;
            while (mTimeNow - prevFrameTime >= mFixedDeltaTime)
            {
                fixedUpdate(mFixedDeltaTime);
                prevFrameTime += mFixedDeltaTime;
                ++steps;
            }

            mFixedTime = prevFrameTime;
            mFixedRemainder = mTimeNow - prevFrameTime;
            return steps;
        }

        // Update time scale of the time system in the loop.
        // Currently a no-op; kept in the interface for future use.
        void Update() { }

        static Time* GetInstance()
        {
            static Time time;
            return &time;
        }

    private:
        float mDeltaTime{0.0f}, mTimeScale{1.0f}, mTimeNow{0.0f};
        float mFixedDeltaTime{0.02f}, mFixedTime{0.0f}, mFixedRemainder{0.0f};

        Time() = default;
        ~Time() = default;
    };
}