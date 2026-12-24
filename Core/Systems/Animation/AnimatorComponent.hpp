#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Animation/AnimatedValueBackup.hpp>
#include <Systems/Animation/StateMachine/AnimatorController.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace CoreEngine
{
    class Node;

    // Plays an AnimatorController on the node holding it (the root of the animated character; tracks reach the
    // children through their paths). Each component keeps its own parameter values, current state and crossfade.
    // The AnimationSystem runs the state machine in the fixed steps and samples the clips every frame.
    //
    // With PlayOnStart (default) it starts playing the default state at its first update; Play/Pause/Stop/
    // Play(state)/CrossFade take over from PlayOnStart. A paused animator doesn't write the properties (so they can be
    // edited by hand), except once after SetTime, a state change or a structural change of its controller. A stopped
    // one writes nothing: Stop gives the properties back the values they had before the animator first wrote to them.
    // A property that another animator holds too gets its value back when the last of them stops.
    class CORE_API AnimatorComponent : public ECS::IComponent
    {
    public:
        static constexpr size_t NoIndex = AnimatorController::NoIndex;

        explicit AnimatorComponent(Shared<AnimatorController> controller = nullptr);

        AnimatorComponent(const AnimatorComponent&) = delete;
        AnimatorComponent& operator=(const AnimatorComponent&) = delete;

        // --- Configuration ---
        CORE_FORCE_INLINE const Shared<AnimatorController>& GetController() const { return mController; }
        // Rebinds to the new controller (default state, default parameter values).
        void SetController(Shared<AnimatorController> controller);
        CORE_FORCE_INLINE float GetSpeed() const { return mSpeed; }
        CORE_FORCE_INLINE void SetSpeed(float speed) { mSpeed = std::max(speed, 0.f); }
        CORE_FORCE_INLINE bool IsPlayOnStart() const { return mPlayOnStart; }
        CORE_FORCE_INLINE void SetPlayOnStart(bool playOnStart) { mPlayOnStart = playOnStart; }

        // --- Playback ---
        void Play();
        void Pause();
        // Pauses, goes back to the default state at time 0 with the default parameter values and gives every property
        // written since the last Stop (by the state machine or PreviewClip) its value from before. An edit made by hand
        // meanwhile to such a property is lost. Destroying the component gives nothing back.
        void Stop();
        CORE_FORCE_INLINE bool IsPlaying() const { return mPlaying; }
        // Whether some property holds a value of an animation (playing, paused or previewed) that Stop will take back.
        CORE_FORCE_INLINE bool IsPosing() const { return !mBackup.IsEmpty(); }
        // Switches to the state at once and plays; false (logged) when no state has that name.
        bool Play(std::string_view stateName);
        // Crossfades to the state over duration seconds and plays; false (logged) when no state has that name.
        bool CrossFade(std::string_view stateName, float duration);
        // Moves the current state to time (seconds) and samples once, also while paused.
        void SetTime(float time);

        // --- Parameters --- (false / default value, logged, for an unknown name or another type)
        bool SetFloat(std::string_view name, float value);
        bool SetInt(std::string_view name, int value);
        bool SetBool(std::string_view name, bool value);
        // Sets a Trigger; it stays set until a transition using it fires (or ResetTrigger).
        bool SetTrigger(std::string_view name);
        bool ResetTrigger(std::string_view name);
        // Sets the parameter called name to value (of the same type): SetFloat, SetInt, SetBool, or, for a Trigger,
        // SetTrigger when value.Bool is true and ResetTrigger when it is false.
        bool SetParameter(std::string_view name, const AnimatorParameterValue& value);
        float GetFloat(std::string_view name) const;
        int GetInt(std::string_view name) const;
        // Also reads a Trigger.
        bool GetBool(std::string_view name) const;
        // In the order of the controller's parameters (as of the last rebind).
        CORE_FORCE_INLINE const std::vector<AnimatorParameterValue>& GetParameterValues() const { return mParameterValues; }

        // --- State ---
        // NoIndex without a controller or states.
        CORE_FORCE_INLINE size_t GetCurrentState() const { return mCurrent.State; }
        std::string GetCurrentStateName() const;
        // Seconds since the current state started (unwrapped: grows past the clip's end while it loops).
        CORE_FORCE_INLINE float GetCurrentStateTime() const { return mCurrent.Time; }
        // Current state time / its clip's duration.
        float GetCurrentStateNormalizedTime() const;
        CORE_FORCE_INLINE bool IsInTransition() const { return mNext.State != NoIndex; }
        // The state being crossfaded to, NoIndex outside a transition.
        CORE_FORCE_INLINE size_t GetNextState() const { return mNext.State; }
        // In [0, 1] during a transition.
        float GetTransitionProgress() const;
        // The running transition: its source state (NoIndex = Any State) and its index in that state's transitions;
        // both NoIndex for a CrossFade call or outside a transition.
        CORE_FORCE_INLINE size_t GetTransitionSource() const { return mTransitionSource; }
        CORE_FORCE_INLINE size_t GetTransitionIndex() const { return mTransitionIndex; }

        // --- Tools ---
        // Applies clip at time (in the clip) to the animated node at once, without touching the state machine
        // (the Editor's clip preview). Stop takes it back.
        void PreviewClip(const AnimationClip& clip, float time);
        // Takes the pose off the animated nodes, so they hold the values Stop would give back, and puts it on again at
        // the second call. Nothing may play, stop or be destroyed in between.
        void SwapSceneValues() { mBackup.Swap(); }
        // Rebuilds the runtime state after the controller's structure changed: keeps the current state and the
        // parameter values whose name and type still exist. Done automatically when GetVersion() changes.
        void Rebind();

    private:
        friend class AnimationSystem;

        struct StatePlayback
        {
            size_t State = NoIndex; // Index in the controller, as of the last rebind
            size_t StateId = 0;     // Its AnimatorState::Id: finds the state again when the indices have shifted
            float Time = 0.f;
        };

        // A pair of tracks of the same property crossfaded during a transition. From is null when only the
        // destination clip animates the property (then Snapshot, a one-key track holding the value at the start of
        // the transition, is used as From); To is null when only the source clip does.
        struct TrackBlendPair
        {
            const IAnimationTrack* From = nullptr;
            const IAnimationTrack* To = nullptr;
            Unique<IAnimationTrack> Snapshot;
        };

        // Called by the AnimationSystem.
        void FixedStep(float fixedDeltaTime);
        void SampleFrame(float remainder);
        // AnimationClip::Sample, keeping the values it writes over.
        void SampleClip(Node& root, const AnimationClip& clip, float time);

        // Rebinds when the controller changed; false without a controller.
        bool SyncController();
        Node* GetNode() const;
        // The state at index of the controller (NoIndex: none), at time 0.
        StatePlayback StartState(size_t index) const;
        const AnimationClip* GetClip(size_t state) const;
        float GetNormalizedTime(const StatePlayback& playback) const;
        void ResetParameters();
        size_t FindParameterIndex(std::string_view name) const;
        AnimatorParameterValue* FindParameterValue(std::string_view name, AnimatorParameterSpec type, bool acceptTrigger = false);
        const AnimatorParameterValue* FindParameterValue(std::string_view name, AnimatorParameterSpec type, bool acceptTrigger = false) const;

        void TryStartTransition(float previousNormalizedTime, float normalizedTime);
        void StartTransition(size_t targetState, float duration, size_t source, size_t index);
        void FinishTransition();
        void CancelTransition();
        // Finds the running transition again and pairs the tracks anew, after the controller changed.
        void RebindTransition();
        void BuildBlendPairs();

    private:
        Shared<AnimatorController> mController;
        float mSpeed = 1.f;
        bool mPlayOnStart = true;

        bool mStarted = false; // PlayOnStart was applied or the playback was controlled explicitly
        bool mPlaying = false;
        bool mNeedsSample = false; // Sample once even when not playing
        bool mBound = false;
        uint64_t mBoundVersion = 0;

        std::vector<std::string> mParameterNames; // Parallel to mParameterValues
        std::vector<AnimatorParameterValue> mParameterValues;

        StatePlayback mCurrent;
        StatePlayback mNext; // State == NoIndex outside a transition
        float mTransitionTime = 0.f;
        float mTransitionDuration = 0.f;
        size_t mTransitionSource = NoIndex;
        size_t mTransitionIndex = NoIndex;
        std::vector<TrackBlendPair> mBlendPairs;
        uint64_t mBlendFromVersion = 0; // Clip versions the pairs were built with
        uint64_t mBlendToVersion = 0;
        bool mFromPose = false; // This crossfade interrupted another one: its source is the pose that one showed

        AnimatedValueBackup mBackup; // The values from before, since the last Stop; empty: nothing was written
    };
}
