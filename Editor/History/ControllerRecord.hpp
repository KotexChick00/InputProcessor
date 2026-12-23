#pragma once
#include <pch.h>
#include <Systems/Animation/StateMachine/AnimatorController.hpp>
#include <string>
#include <vector>

namespace Editor
{
    // Everything of an AnimatorController at one moment, its clips with their keys included. It never changes; the
    // records of one controller share the tracks that are the same.
    class ControllerRecord
    {
    public:
        struct ClipRecord
        {
            Shared<CoreEngine::AnimationClip> Clip; // The object the states and the panels know, not a copy
            std::string Name;
            CoreEngine::AnimationWrapMode WrapMode = CoreEngine::AnimationWrapMode::Loop;
            float Length = 0.0f; // Seconds
            std::vector<Shared<const CoreEngine::IAnimationTrack>> Tracks;

            bool HasTracksOf(const CoreEngine::AnimationClip& clip) const;
        };

        // previous: the record before, whose tracks go on being used where they are the same. May be null.
        static Shared<const ControllerRecord> Capture(
            const CoreEngine::AnimatorController& controller, const ControllerRecord* previous
        );
        bool Matches(const CoreEngine::AnimatorController& controller) const;
        // Makes the controller match. The clips stay the same objects and the states get their ids back, because the
        // animators, the panels and the graph layout know them by these. A clip that already matches keeps its tracks.
        void Apply(CoreEngine::AnimatorController& controller) const;

        const std::vector<ClipRecord>& GetClips() const { return mClips; }

    private:
        struct ConditionRecord
        {
            CoreEngine::AnimatorConditionSpec Spec;
            std::string Parameter;
            float Threshold;

            bool operator==(const ConditionRecord&) const = default;
        };

        struct TransitionRecord
        {
            size_t TargetState = 0;
            size_t Id = 0;
            float Duration = 0.0f;
            bool HasExitTime = false;
            float ExitTime = 0.0f;
            std::vector<ConditionRecord> Conditions;

            bool operator==(const TransitionRecord&) const = default;
        };

        struct StateRecord
        {
            size_t Id;
            std::string Name;
            Shared<CoreEngine::AnimationClip> Clip;
            float Speed;
            std::vector<TransitionRecord> Transitions;

            bool operator==(const StateRecord&) const = default;
        };

        // All but the clips. It is small, so it is read again to be compared.
        struct StateMachineRecord
        {
            std::string Name;
            std::vector<CoreEngine::AnimatorParameter> Parameters;
            std::vector<StateRecord> States;
            std::vector<TransitionRecord> AnyStateTransitions;
            size_t DefaultState = CoreEngine::AnimatorController::NoIndex;

            bool operator==(const StateMachineRecord&) const = default;
        };

        static StateMachineRecord ReadStateMachine(const CoreEngine::AnimatorController& controller);
        static std::vector<TransitionRecord> ReadTransitions(
            const std::vector<CoreEngine::AnimatorTransition>& transitions
        );
        static void WriteTransitions(
            std::vector<CoreEngine::AnimatorTransition>& transitions, const std::vector<TransitionRecord>& records
        );

        StateMachineRecord mStateMachine;
        std::vector<ClipRecord> mClips;
    };
}
