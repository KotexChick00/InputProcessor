#include <Editor/History/ControllerRecord.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <algorithm>

using CoreEngine::AnimationClip;
using CoreEngine::AnimatorController;
using CoreEngine::AnimatorState;
using CoreEngine::AnimatorTransition;
using CoreEngine::IAnimationTrack;
using CoreEngine::IAnimatorCondition;

namespace Editor
{
    bool ControllerRecord::ClipRecord::HasTracksOf(const AnimationClip& clip) const
    {
        return std::ranges::equal(clip.GetTracks(), Tracks, [](const auto& track, const auto& record) {
            return track->IsSameAs(*record);
        });
    }

    Shared<const ControllerRecord> ControllerRecord::Capture(
        const AnimatorController& controller, const ControllerRecord* previous
    )
    {
        auto record = std::make_shared<ControllerRecord>();
        record->mStateMachine = ReadStateMachine(controller);
        for (const Shared<AnimationClip>& clip : controller.GetClips())
        {
            ClipRecord clipRecord{clip, clip->GetName(), clip->GetWrapMode(), clip->GetLength(), {}};
            const ClipRecord* known = nullptr;
            if (previous != nullptr)
            {
                const auto found = std::ranges::find(previous->mClips, clip, &ClipRecord::Clip);
                known = found != previous->mClips.end() ? &*found : nullptr;
            }
            for (const Unique<IAnimationTrack>& track : clip->GetTracks())
            {
                const auto isSame = [&track](const Shared<const IAnimationTrack>& other) {
                    return track->IsSameAs(*other);
                };
                Shared<const IAnimationTrack> shared;
                if (known != nullptr)
                {
                    const auto found = std::ranges::find_if(known->Tracks, isSame);
                    shared = found != known->Tracks.end() ? *found : nullptr;
                }
                clipRecord.Tracks.push_back(shared != nullptr ? std::move(shared) : track->Clone());
            }
            record->mClips.push_back(std::move(clipRecord));
        }
        return record;
    }

    bool ControllerRecord::Matches(const AnimatorController& controller) const
    {
        const auto isSame = [](const Shared<AnimationClip>& clip, const ClipRecord& record) {
            return clip == record.Clip && clip->GetName() == record.Name && clip->GetWrapMode() == record.WrapMode &&
                clip->GetLength() == record.Length && record.HasTracksOf(*clip);
        };
        return std::ranges::equal(controller.GetClips(), mClips, isSame) &&
            ReadStateMachine(controller) == mStateMachine;
    }

    void ControllerRecord::Apply(AnimatorController& controller) const
    {
        while (!controller.GetStates().empty())
        {
            controller.RemoveState(controller.GetStates().size() - 1);
        }
        while (!controller.GetParameters().empty())
        {
            controller.RemoveParameter(controller.GetParameters().back().Name);
        }
        while (!controller.GetClips().empty())
        {
            controller.RemoveClip(controller.GetClips().back().get());
        }

        controller.SetName(mStateMachine.Name);
        for (const ClipRecord& record : mClips)
        {
            AnimationClip& clip = *record.Clip;
            clip.SetName(record.Name);
            clip.SetWrapMode(record.WrapMode);
            clip.SetLength(record.Length);
            if (!record.HasTracksOf(clip))
            {
                std::vector<Unique<IAnimationTrack>> tracks;
                tracks.reserve(record.Tracks.size());
                for (const Shared<const IAnimationTrack>& track : record.Tracks)
                {
                    tracks.push_back(track->Clone());
                }
                clip.SetTracks(std::move(tracks));
            }
            controller.AddClip(record.Clip);
        }
        for (const CoreEngine::AnimatorParameter& parameter : mStateMachine.Parameters)
        {
            controller.AddParameter(parameter.Name, parameter.DefaultValue);
        }
        for (const StateRecord& record : mStateMachine.States)
        {
            AnimatorState& state = controller.AddState(record.Name);
            state.Id = record.Id; // An older one: AddState goes on counting from the last it gave
            state.Clip = record.Clip;
            state.Speed = record.Speed;
            WriteTransitions(state.Transitions, record.Transitions);
        }
        WriteTransitions(*controller.GetTransitions(AnimatorController::NoIndex), mStateMachine.AnyStateTransitions);
        controller.SetDefaultState(mStateMachine.DefaultState); // Out of range without states, which changes nothing
        controller.MarkChanged();
    }

    ControllerRecord::StateMachineRecord ControllerRecord::ReadStateMachine(const AnimatorController& controller)
    {
        StateMachineRecord record;
        record.Name = controller.GetName();
        record.Parameters = controller.GetParameters();
        for (const AnimatorState& state : controller.GetStates())
        {
            record.States.push_back(
                {state.Id, state.Name, state.Clip, state.Speed, ReadTransitions(state.Transitions)}
            );
        }
        record.AnyStateTransitions = ReadTransitions(controller.GetAnyStateTransitions());
        record.DefaultState = controller.GetDefaultState();
        return record;
    }

    std::vector<ControllerRecord::TransitionRecord> ControllerRecord::ReadTransitions(
        const std::vector<AnimatorTransition>& transitions
    )
    {
        std::vector<TransitionRecord> records;
        for (const AnimatorTransition& transition : transitions)
        {
            TransitionRecord& record = records.emplace_back();
            record.TargetState = transition.TargetState;
            record.Id = transition.Id;
            record.Duration = transition.Duration;
            record.HasExitTime = transition.HasExitTime;
            record.ExitTime = transition.ExitTime;
            for (const Unique<IAnimatorCondition>& condition : transition.GetConditions())
            {
                record.Conditions.push_back(
                    {condition->GetSpec(), condition->GetParameter(), condition->GetThreshold()}
                );
            }
        }
        return records;
    }

    void ControllerRecord::WriteTransitions(
        std::vector<AnimatorTransition>& transitions, const std::vector<TransitionRecord>& records
    )
    {
        transitions.clear();
        for (const TransitionRecord& record : records)
        {
            AnimatorTransition& transition = transitions.emplace_back(record.TargetState);
            transition.Id = record.Id; // As for a state: the controller goes on counting from the last it gave
            transition.Duration = record.Duration;
            transition.HasExitTime = record.HasExitTime;
            transition.ExitTime = record.ExitTime;
            for (const ConditionRecord& condition : record.Conditions)
            {
                transition.AddCondition(condition.Spec, condition.Parameter, condition.Threshold);
            }
        }
    }
}
