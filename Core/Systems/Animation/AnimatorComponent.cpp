#include <Systems/Animation/AnimatorComponent.hpp>
#include <Time/Time.hpp>
#include <Scene/Node.hpp>
#include <Logger/Logger.hpp>

namespace CoreEngine
{
    AnimatorComponent::AnimatorComponent(Shared<AnimatorController> controller)
        : mController(std::move(controller))
    {
    }

    void AnimatorComponent::SetController(Shared<AnimatorController> controller)
    {
        mController = std::move(controller);
        mBound = false;
        mParameterNames.clear();
        mParameterValues.clear();
        mCurrent = StatePlayback();
        CancelTransition();
        SyncController(); // Rebind: default state, default values
    }

    // ------------------------------------------------------------------------------------------------------------
    // Playback
    // ------------------------------------------------------------------------------------------------------------

    void AnimatorComponent::Play()
    {
        mStarted = true;
        mPlaying = true;
    }

    void AnimatorComponent::Pause()
    {
        mStarted = true;
        mPlaying = false;
    }

    void AnimatorComponent::Stop()
    {
        mStarted = true;
        mPlaying = false;
        CancelTransition();
        SyncController();
        ResetParameters();
        mCurrent = StartState(mController != nullptr ? mController->GetDefaultState() : NoIndex);
        mBackup.Restore();
        mNeedsSample = false;
    }

    bool AnimatorComponent::Play(std::string_view stateName)
    {
        const size_t state = SyncController() ? mController->FindState(stateName) : NoIndex;
        if (state == NoIndex)
        {
            IP_ENGINE_WARN("AnimatorComponent: no state named '{}'", stateName);
            return false;
        }
        CancelTransition();
        mCurrent = StartState(state);
        mStarted = true;
        mPlaying = true;
        mNeedsSample = true;
        return true;
    }

    bool AnimatorComponent::CrossFade(std::string_view stateName, float duration)
    {
        const size_t state = SyncController() ? mController->FindState(stateName) : NoIndex;
        if (state == NoIndex)
        {
            IP_ENGINE_WARN("AnimatorComponent: no state named '{}'", stateName);
            return false;
        }
        StartTransition(state, duration, NoIndex, NoIndex);
        mStarted = true;
        mPlaying = true;
        return true;
    }

    void AnimatorComponent::SetTime(float time)
    {
        mCurrent.Time = std::max(time, 0.f);
        mNeedsSample = true;
    }

    // ------------------------------------------------------------------------------------------------------------
    // Parameters
    // ------------------------------------------------------------------------------------------------------------

    bool AnimatorComponent::SetFloat(std::string_view name, float value)
    {
        AnimatorParameterValue* parameter = FindParameterValue(name, AnimatorParameterSpec::Float);
        if (parameter != nullptr)
        {
            parameter->Float = value;
        }
        return parameter != nullptr;
    }

    bool AnimatorComponent::SetInt(std::string_view name, int value)
    {
        AnimatorParameterValue* parameter = FindParameterValue(name, AnimatorParameterSpec::Int);
        if (parameter != nullptr)
        {
            parameter->Int = value;
        }
        return parameter != nullptr;
    }

    bool AnimatorComponent::SetBool(std::string_view name, bool value)
    {
        AnimatorParameterValue* parameter = FindParameterValue(name, AnimatorParameterSpec::Bool);
        if (parameter != nullptr)
        {
            parameter->Bool = value;
        }
        return parameter != nullptr;
    }

    bool AnimatorComponent::SetTrigger(std::string_view name)
    {
        AnimatorParameterValue* parameter = FindParameterValue(name, AnimatorParameterSpec::Trigger);
        if (parameter != nullptr)
        {
            parameter->Bool = true;
        }
        return parameter != nullptr;
    }

    bool AnimatorComponent::ResetTrigger(std::string_view name)
    {
        AnimatorParameterValue* parameter = FindParameterValue(name, AnimatorParameterSpec::Trigger);
        if (parameter != nullptr)
        {
            parameter->Bool = false;
        }
        return parameter != nullptr;
    }

    bool AnimatorComponent::SetParameter(std::string_view name, const AnimatorParameterValue& value)
    {
        AnimatorParameterValue* parameter = FindParameterValue(name, value.Type);
        if (parameter != nullptr)
        {
            *parameter = value;
        }
        return parameter != nullptr;
    }

    float AnimatorComponent::GetFloat(std::string_view name) const
    {
        const AnimatorParameterValue* parameter = FindParameterValue(name, AnimatorParameterSpec::Float);
        return parameter != nullptr ? parameter->Float : 0.f;
    }

    int AnimatorComponent::GetInt(std::string_view name) const
    {
        const AnimatorParameterValue* parameter = FindParameterValue(name, AnimatorParameterSpec::Int);
        return parameter != nullptr ? parameter->Int : 0;
    }

    bool AnimatorComponent::GetBool(std::string_view name) const
    {
        const AnimatorParameterValue* parameter = FindParameterValue(name, AnimatorParameterSpec::Bool, true);
        return parameter != nullptr && parameter->Bool;
    }

    size_t AnimatorComponent::FindParameterIndex(std::string_view name) const
    {
        for (size_t i = 0; i < mParameterNames.size(); ++i)
        {
            if (mParameterNames[i] == name)
            {
                return i;
            }
        }
        return NoIndex;
    }

    AnimatorParameterValue* AnimatorComponent::FindParameterValue(std::string_view name, AnimatorParameterSpec type, bool acceptTrigger)
    {
        SyncController();
        return const_cast<AnimatorParameterValue*>(static_cast<const AnimatorComponent*>(this)->FindParameterValue(name, type, acceptTrigger));
    }

    const AnimatorParameterValue* AnimatorComponent::FindParameterValue(std::string_view name, AnimatorParameterSpec type, bool acceptTrigger) const
    {
        const size_t index = FindParameterIndex(name);
        if (index == NoIndex)
        {
            IP_ENGINE_WARN("AnimatorComponent: no parameter named '{}'", name);
            return nullptr;
        }
        const AnimatorParameterValue& value = mParameterValues[index];
        if (value.Type != type && !(acceptTrigger && value.Type == AnimatorParameterSpec::Trigger))
        {
            IP_ENGINE_WARN("AnimatorComponent: the parameter '{}' has another type", name);
            return nullptr;
        }
        return &value;
    }

    void AnimatorComponent::ResetParameters()
    {
        mParameterNames.clear();
        mParameterValues.clear();
        if (mController == nullptr)
        {
            return;
        }
        for (const AnimatorParameter& parameter : mController->GetParameters())
        {
            mParameterNames.push_back(parameter.Name);
            mParameterValues.push_back(parameter.DefaultValue);
        }
    }

    // ------------------------------------------------------------------------------------------------------------
    // State
    // ------------------------------------------------------------------------------------------------------------

    std::string AnimatorComponent::GetCurrentStateName() const
    {
        const AnimatorState* state = mController != nullptr ? mController->GetState(mCurrent.State) : nullptr;
        return state != nullptr ? state->Name : std::string();
    }

    float AnimatorComponent::GetCurrentStateNormalizedTime() const
    {
        return GetNormalizedTime(mCurrent);
    }

    float AnimatorComponent::GetTransitionProgress() const
    {
        if (!IsInTransition() || mTransitionDuration <= 0.f)
        {
            return 0.f;
        }
        return std::clamp(mTransitionTime / mTransitionDuration, 0.f, 1.f);
    }

    const AnimationClip* AnimatorComponent::GetClip(size_t state) const
    {
        const AnimatorState* data = mController != nullptr ? mController->GetState(state) : nullptr;
        return data != nullptr ? data->Clip.get() : nullptr;
    }

    float AnimatorComponent::GetNormalizedTime(const StatePlayback& playback) const
    {
        const AnimationClip* clip = GetClip(playback.State);
        const float duration = clip != nullptr ? clip->GetDuration() : 0.f;
        return duration > 0.f ? playback.Time / duration : 1.f;
    }

    Node* AnimatorComponent::GetNode() const
    {
        return Node::FromEntity(GetOwner());
    }

    AnimatorComponent::StatePlayback AnimatorComponent::StartState(size_t index) const
    {
        const AnimatorState* state = mController != nullptr ? mController->GetState(index) : nullptr;
        return state != nullptr ? StatePlayback{index, state->Id, 0.f} : StatePlayback();
    }

    bool AnimatorComponent::SyncController()
    {
        if (mController == nullptr)
        {
            mCurrent = StatePlayback();
            return false;
        }
        if (!mBound || mBoundVersion != mController->GetVersion())
        {
            Rebind();
        }
        return true;
    }

    void AnimatorComponent::Rebind()
    {
        if (mController == nullptr)
        {
            return;
        }

        // Keep the current state, the crossfade and the parameter values whose name and type survived. The controller
        // has already changed: the index of a state may be another state now, only its id still finds it.
        const size_t current = mBound ? mController->FindStateById(mCurrent.StateId) : NoIndex;
        const size_t next = mBound && IsInTransition() ? mController->FindStateById(mNext.StateId) : NoIndex;
        const std::vector<std::string> oldNames = std::move(mParameterNames);
        const std::vector<AnimatorParameterValue> oldValues = std::move(mParameterValues);
        ResetParameters();
        for (size_t i = 0; i < oldNames.size(); ++i)
        {
            const size_t index = FindParameterIndex(oldNames[i]);
            if (index != NoIndex && mParameterValues[index].Type == oldValues[i].Type)
            {
                mParameterValues[index] = oldValues[i];
            }
        }

        if (next != NoIndex)
        {
            mNext.State = next;
            if (current != NoIndex)
            {
                mCurrent.State = current;
                RebindTransition();
            }
            else
            {
                FinishTransition(); // Only the state it leads to is left
            }
        }
        else
        {
            CancelTransition();
            if (current != NoIndex)
            {
                mCurrent.State = current;
            }
            else
            {
                mCurrent = StartState(mController->GetDefaultState());
            }
        }

        mBound = true;
        mBoundVersion = mController->GetVersion();
        mNeedsSample = mNeedsSample || IsPosing(); // Not a stopped one, which shows nothing of its clips
    }

    void AnimatorComponent::PreviewClip(const AnimationClip& clip, float time)
    {
        if (Node* root = GetNode())
        {
            SampleClip(*root, clip, time);
        }
    }

    void AnimatorComponent::SampleClip(Node& root, const AnimationClip& clip, float time)
    {
        for (const Unique<IAnimationTrack>& track : clip.GetTracks())
        {
            // A track without keys writes nothing, so there is no value to keep: Stop must not give one back.
            if (track->GetKeyCount() == 0)
            {
                continue;
            }
            if (Node* target = AnimationClip::ResolveTarget(root, track->GetTargetPath()))
            {
                mBackup.Keep(*target, *track);
                track->Apply(*target, time);
            }
        }
    }

    // ------------------------------------------------------------------------------------------------------------
    // State machine (AnimationSystem)
    // ------------------------------------------------------------------------------------------------------------

    void AnimatorComponent::FixedStep(float fixedDeltaTime)
    {
        if (!SyncController())
        {
            return;
        }
        if (!mStarted)
        {
            mStarted = true;
            mPlaying = mPlayOnStart;
        }
        if (!mPlaying || mCurrent.State == NoIndex)
        {
            return;
        }

        const float step = fixedDeltaTime * mSpeed;
        const float previousNormalizedTime = GetNormalizedTime(mCurrent);
        mCurrent.Time += step * mController->GetState(mCurrent.State)->Speed;
        const float normalizedTime = GetNormalizedTime(mCurrent);

        if (IsInTransition())
        {
            mNext.Time += step * mController->GetState(mNext.State)->Speed;
            mTransitionTime += step;
            if (mTransitionTime >= mTransitionDuration)
            {
                FinishTransition();
            }
        }
        else
        {
            TryStartTransition(previousNormalizedTime, normalizedTime);
        }
    }

    void AnimatorComponent::TryStartTransition(float previousNormalizedTime, float normalizedTime)
    {
        const AnimationClip* clip = GetClip(mCurrent.State);
        // A clip of one pose (length 0) is always at its end (GetNormalizedTime), so it has no loop to cross.
        const bool looping = clip != nullptr && clip->IsLooping() && clip->GetDuration() > 0.f;

        const auto fire = [this](const AnimatorTransition& transition, size_t source, size_t index) {
            // Triggers are consumed by the transition that used them.
            for (const Unique<IAnimatorCondition>& condition : transition.GetConditions())
            {
                const size_t parameter = FindParameterIndex(condition->GetParameter());
                if (parameter != NoIndex && mParameterValues[parameter].Type == AnimatorParameterSpec::Trigger)
                {
                    mParameterValues[parameter].Bool = false;
                }
            }
            StartTransition(transition.TargetState, transition.Duration, source, index);
        };

        // Any State first; it doesn't restart the state it leads to.
        const std::vector<AnimatorTransition>& anyState = mController->GetAnyStateTransitions();
        for (size_t i = 0; i < anyState.size(); ++i)
        {
            if (anyState[i].TargetState != mCurrent.State && anyState[i].CanFire(*mController, mParameterValues, previousNormalizedTime, normalizedTime, looping))
            {
                fire(anyState[i], NoIndex, i);
                return;
            }
        }

        const std::vector<AnimatorTransition>& transitions = mController->GetState(mCurrent.State)->Transitions;
        for (size_t i = 0; i < transitions.size(); ++i)
        {
            if (transitions[i].CanFire(*mController, mParameterValues, previousNormalizedTime, normalizedTime, looping))
            {
                fire(transitions[i], mCurrent.State, i);
                return;
            }
        }
    }

    void AnimatorComponent::StartTransition(size_t targetState, float duration, size_t source, size_t index)
    {
        const bool interrupted = IsInTransition();
        if (interrupted)
        {
            // Writes the mix as of now, the pose the new crossfade starts from, before its two states are dropped.
            mNeedsSample = true;
            SampleFrame(Time::GetInstance()->GetFixedRemainder());
            FinishTransition();
        }
        if (duration <= 0.f || mCurrent.State == NoIndex)
        {
            mCurrent = StartState(targetState);
            mNeedsSample = true;
            return;
        }

        mNext = StartState(targetState);
        mTransitionTime = 0.f;
        mTransitionDuration = duration;
        mTransitionSource = source;
        mTransitionIndex = index;
        mFromPose = interrupted;
        BuildBlendPairs();
    }

    void AnimatorComponent::FinishTransition()
    {
        mCurrent = mNext;
        CancelTransition();
        mNeedsSample = true;
    }

    void AnimatorComponent::CancelTransition()
    {
        mNext = StatePlayback();
        mTransitionTime = 0.f;
        mTransitionDuration = 0.f;
        mTransitionSource = NoIndex;
        mTransitionIndex = NoIndex;
        mFromPose = false;
        mBlendPairs.clear();
    }

    void AnimatorComponent::RebindTransition()
    {
        // It started from the current state or from Any State. Its index may be another transition by now, or none: then
        // the crossfade goes on like one of a CrossFade call.
        if (mTransitionSource != NoIndex)
        {
            mTransitionSource = mCurrent.State;
        }
        const std::vector<AnimatorTransition>& transitions = *mController->GetTransitions(mTransitionSource);
        if (mTransitionIndex >= transitions.size() || transitions[mTransitionIndex].TargetState != mNext.State)
        {
            mTransitionSource = NoIndex;
            mTransitionIndex = NoIndex;
        }
        BuildBlendPairs(); // The clip of a state may be gone, with the tracks of its pairs
    }

    void AnimatorComponent::BuildBlendPairs()
    {
        // The snapshots of this transition stay: recorded again halfway, they would hold a value that is already mixed.
        std::vector<Unique<IAnimationTrack>> snapshots;
        for (TrackBlendPair& pair : mBlendPairs)
        {
            if (pair.Snapshot != nullptr)
            {
                snapshots.push_back(std::move(pair.Snapshot));
            }
        }
        const auto takeSnapshot = [&snapshots](const IAnimationTrack& track) {
            const auto found = std::ranges::find_if(snapshots, [&track](const Unique<IAnimationTrack>& snapshot) {
                return snapshot != nullptr && snapshot->GetProperty() == track.GetProperty() &&
                    snapshot->GetTargetPath() == track.GetTargetPath();
            });
            return found != snapshots.end() ? std::move(*found) : nullptr;
        };

        mBlendPairs.clear();
        const AnimationClip* current = GetClip(mCurrent.State);
        // From a frozen pose every track of the destination fades from a snapshot, and nothing else is written.
        const AnimationClip* from = mFromPose ? nullptr : current;
        const AnimationClip* to = GetClip(mNext.State);
        mBlendFromVersion = current != nullptr ? current->GetVersion() : 0;
        mBlendToVersion = to != nullptr ? to->GetVersion() : 0;
        Node* root = GetNode();

        if (to != nullptr)
        {
            for (const Unique<IAnimationTrack>& track : to->GetTracks())
            {
                TrackBlendPair pair;
                pair.To = track.get();
                pair.From = from != nullptr ? from->FindTrack(track->GetTargetPath(), track->GetProperty()) : nullptr;
                if (pair.From == nullptr && root != nullptr && track->GetKeyCount() > 0)
                {
                    // Only the destination animates it: fade from the value it had at the start, which is now for a
                    // new pair.
                    pair.Snapshot = takeSnapshot(*track);
                    if (pair.Snapshot == nullptr)
                    {
                        const Node* target = AnimationClip::ResolveTarget(*root, track->GetTargetPath());
                        Unique<IAnimationTrack> snapshot = track->GetProperty()->CreateTrack(track->GetTargetPath());
                        if (target != nullptr && snapshot->RecordKey(*target, 0.f, KeyInterpolationSpec::Step))
                        {
                            pair.Snapshot = std::move(snapshot);
                        }
                    }
                    pair.From = pair.Snapshot.get();
                }
                mBlendPairs.push_back(std::move(pair));
            }
        }

        if (from != nullptr)
        {
            for (const Unique<IAnimationTrack>& track : from->GetTracks())
            {
                if (to == nullptr || to->FindTrack(track->GetTargetPath(), track->GetProperty()) == nullptr)
                {
                    TrackBlendPair pair;
                    pair.From = track.get();
                    mBlendPairs.push_back(std::move(pair));
                }
            }
        }
    }

    void AnimatorComponent::SampleFrame(float remainder)
    {
        if (!SyncController() || (!mPlaying && !mNeedsSample))
        {
            return;
        }
        mNeedsSample = false;

        Node* root = GetNode();
        const AnimatorState* current = mController->GetState(mCurrent.State);
        if (root == nullptr || current == nullptr)
        {
            return;
        }

        // The fixed steps stopped up to remainder seconds ago: show the time in between.
        const float extra = mPlaying ? remainder * mSpeed : 0.f;
        const AnimationClip* currentClip = current->Clip.get();
        const float currentTime = currentClip != nullptr ? currentClip->WrapTime(mCurrent.Time + extra * current->Speed) : 0.f;

        if (!IsInTransition())
        {
            if (currentClip != nullptr)
            {
                SampleClip(*root, *currentClip, currentTime);
            }
            return;
        }

        const AnimatorState* next = mController->GetState(mNext.State);
        const AnimationClip* nextClip = next->Clip.get();
        const float nextTime = nextClip != nullptr ? nextClip->WrapTime(mNext.Time + extra * next->Speed) : 0.f;
        if ((currentClip != nullptr ? currentClip->GetVersion() : 0) != mBlendFromVersion || (nextClip != nullptr ? nextClip->GetVersion() : 0) != mBlendToVersion)
        {
            BuildBlendPairs(); // A track was added or removed (Editor)
        }

        const float weight = std::clamp((mTransitionTime + extra) / mTransitionDuration, 0.f, 1.f);
        for (const TrackBlendPair& pair : mBlendPairs)
        {
            const IAnimationTrack* track = pair.To != nullptr ? pair.To : pair.From;
            Node* target = AnimationClip::ResolveTarget(*root, track->GetTargetPath());
            const bool writes = (pair.To != nullptr && pair.To->GetKeyCount() > 0) ||
                (pair.From != nullptr && pair.From->GetKeyCount() > 0);
            if (target == nullptr || !writes)
            {
                continue;
            }

            mBackup.Keep(*target, *track);
            if (pair.To != nullptr && pair.From != nullptr)
            {
                pair.To->ApplyBlended(*target, *pair.From, pair.Snapshot != nullptr ? 0.f : currentTime, nextTime, weight);
            }
            else if (pair.To != nullptr)
            {
                pair.To->Apply(*target, nextTime);
            }
            else
            {
                pair.From->Apply(*target, currentTime);
            }
        }
    }
}
