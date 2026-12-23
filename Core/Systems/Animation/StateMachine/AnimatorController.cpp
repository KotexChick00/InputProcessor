#include <Systems/Animation/StateMachine/AnimatorController.hpp>
#include <Logger/Logger.hpp>

namespace CoreEngine
{
    AnimatorController::AnimatorController(std::string name)
        : mName(std::move(name))
    {
    }

    bool AnimatorController::AddParameter(std::string name, AnimatorParameterValue defaultValue)
    {
        if (name.empty() || FindParameter(name) != NoIndex)
        {
            IP_ENGINE_WARN("AnimatorController '{}': can't add the parameter '{}' (empty or already used)", mName, name);
            return false;
        }
        mParameters.push_back({std::move(name), defaultValue});
        ++mVersion;
        return true;
    }

    bool AnimatorController::AddParameter(std::string name, AnimatorParameterSpec type)
    {
        AnimatorParameterValue value;
        value.Type = type;
        return AddParameter(std::move(name), value);
    }

    bool AnimatorController::RemoveParameter(std::string_view name)
    {
        const size_t index = FindParameter(name);
        if (index == NoIndex)
        {
            return false;
        }
        mParameters.erase(mParameters.begin() + static_cast<std::ptrdiff_t>(index));
        ++mVersion;
        return true;
    }

    bool AnimatorController::RenameParameter(size_t index, std::string newName)
    {
        if (index >= mParameters.size() || newName.empty() || FindParameter(newName) != NoIndex)
        {
            return false;
        }

        const std::string oldName = mParameters[index].Name;
        const auto renameIn = [&](std::vector<AnimatorTransition>& transitions) {
            for (AnimatorTransition& transition : transitions)
            {
                for (const Unique<IAnimatorCondition>& condition : transition.GetConditions())
                {
                    if (condition->GetParameter() == oldName)
                    {
                        condition->SetParameter(newName);
                    }
                }
            }
        };
        renameIn(mAnyStateTransitions);
        for (AnimatorState& state : mStates)
        {
            renameIn(state.Transitions);
        }

        mParameters[index].Name = std::move(newName);
        ++mVersion;
        return true;
    }

    void AnimatorController::SetParameterDefault(size_t index, AnimatorParameterValue defaultValue)
    {
        if (index < mParameters.size())
        {
            mParameters[index].DefaultValue = defaultValue;
            ++mVersion;
        }
    }

    size_t AnimatorController::FindParameter(std::string_view name) const
    {
        for (size_t i = 0; i < mParameters.size(); ++i)
        {
            if (mParameters[i].Name == name)
            {
                return i;
            }
        }
        return NoIndex;
    }

    AnimatorState& AnimatorController::AddState(std::string name, Shared<AnimationClip> clip)
    {
        AddClip(clip); // The library holds every clip of the states
        AnimatorState state;
        state.Id = ++mLastStateId;
        state.Name = std::move(name);
        state.Clip = std::move(clip);
        mStates.push_back(std::move(state));
        if (mDefaultState == NoIndex)
        {
            mDefaultState = 0;
        }
        ++mVersion;
        return mStates.back();
    }

    bool AnimatorController::RemoveState(size_t index)
    {
        if (index >= mStates.size())
        {
            return false;
        }

        // Drops the transitions to the state and shifts the indices above it.
        const auto fixTransitions = [index](std::vector<AnimatorTransition>& transitions) {
            std::erase_if(transitions, [index](const AnimatorTransition& transition) { return transition.TargetState == index; });
            for (AnimatorTransition& transition : transitions)
            {
                if (transition.TargetState > index)
                {
                    --transition.TargetState;
                }
            }
        };

        mStates.erase(mStates.begin() + static_cast<std::ptrdiff_t>(index));
        fixTransitions(mAnyStateTransitions);
        for (AnimatorState& state : mStates)
        {
            fixTransitions(state.Transitions);
        }

        if (mStates.empty())
        {
            mDefaultState = NoIndex;
        }
        else if (mDefaultState == index)
        {
            mDefaultState = 0;
        }
        else if (mDefaultState > index)
        {
            --mDefaultState;
        }
        ++mVersion;
        return true;
    }

    size_t AnimatorController::FindState(std::string_view name) const
    {
        for (size_t i = 0; i < mStates.size(); ++i)
        {
            if (mStates[i].Name == name)
            {
                return i;
            }
        }
        return NoIndex;
    }

    size_t AnimatorController::FindStateById(size_t id) const
    {
        const auto found = std::ranges::find(mStates, id, &AnimatorState::Id);
        return found != mStates.end() ? static_cast<size_t>(found - mStates.begin()) : NoIndex;
    }

    AnimatorState* AnimatorController::GetState(size_t index)
    {
        return index < mStates.size() ? &mStates[index] : nullptr;
    }

    const AnimatorState* AnimatorController::GetState(size_t index) const
    {
        return index < mStates.size() ? &mStates[index] : nullptr;
    }

    void AnimatorController::SetDefaultState(size_t index)
    {
        if (index < mStates.size())
        {
            mDefaultState = index;
            ++mVersion;
        }
    }

    AnimatorTransition* AnimatorController::AddTransition(size_t fromState, size_t toState)
    {
        if (fromState >= mStates.size() || toState >= mStates.size())
        {
            return nullptr;
        }
        mStates[fromState].Transitions.emplace_back(toState).Id = ++mLastTransitionId;
        ++mVersion;
        return &mStates[fromState].Transitions.back();
    }

    AnimatorTransition* AnimatorController::AddAnyStateTransition(size_t toState)
    {
        if (toState >= mStates.size())
        {
            return nullptr;
        }
        mAnyStateTransitions.emplace_back(toState).Id = ++mLastTransitionId;
        ++mVersion;
        return &mAnyStateTransitions.back();
    }

    bool AnimatorController::RemoveTransition(size_t fromState, size_t transitionIndex)
    {
        std::vector<AnimatorTransition>* transitions = GetTransitions(fromState);
        if (transitions == nullptr || transitionIndex >= transitions->size())
        {
            return false;
        }
        transitions->erase(transitions->begin() + static_cast<std::ptrdiff_t>(transitionIndex));
        ++mVersion;
        return true;
    }

    std::vector<AnimatorTransition>* AnimatorController::GetTransitions(size_t fromState)
    {
        if (fromState == NoIndex)
        {
            return &mAnyStateTransitions;
        }
        return fromState < mStates.size() ? &mStates[fromState].Transitions : nullptr;
    }

    const std::vector<AnimatorTransition>* AnimatorController::GetTransitions(size_t fromState) const
    {
        if (fromState == NoIndex)
        {
            return &mAnyStateTransitions;
        }
        return fromState < mStates.size() ? &mStates[fromState].Transitions : nullptr;
    }

    Shared<AnimationClip> AnimatorController::CreateClip(std::string name, AnimationWrapMode wrapMode)
    {
        Shared<AnimationClip> clip = std::make_shared<AnimationClip>(std::move(name), wrapMode);
        mClips.push_back(clip);
        return clip;
    }

    void AnimatorController::AddClip(Shared<AnimationClip> clip)
    {
        if (clip != nullptr && std::find(mClips.begin(), mClips.end(), clip) == mClips.end())
        {
            mClips.push_back(std::move(clip));
        }
    }

    bool AnimatorController::RemoveClip(const AnimationClip* clip)
    {
        const auto found = std::find_if(mClips.begin(), mClips.end(), [clip](const Shared<AnimationClip>& c) { return c.get() == clip; });
        if (found == mClips.end())
        {
            return false;
        }
        for (AnimatorState& state : mStates)
        {
            if (state.Clip.get() == clip)
            {
                state.Clip = nullptr;
            }
        }
        mClips.erase(found);
        ++mVersion;
        return true;
    }

    Shared<AnimationClip> AnimatorController::FindClip(std::string_view name) const
    {
        for (const Shared<AnimationClip>& clip : mClips)
        {
            if (clip->GetName() == name)
            {
                return clip;
            }
        }
        return nullptr;
    }
}
