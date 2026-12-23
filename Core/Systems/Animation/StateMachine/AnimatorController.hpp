#pragma once
#include <pch.h>
#include <Systems/Animation/AnimationClip.hpp>
#include <Systems/Animation/StateMachine/AnimatorParameter.hpp>
#include <Systems/Animation/StateMachine/AnimatorState.hpp>
#include <Systems/Animation/StateMachine/AnimatorTransition.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace CoreEngine
{
    // The state machine of an animated character, shared (Shared<AnimatorController>) by the AnimatorComponents
    // that play it: the parameters, the states (each playing a clip), the transitions between them, the
    // transitions from Any State (checked first, from whatever state) and the library of clips.
    // Each AnimatorComponent keeps its own current state and parameter values. Structural changes (states,
    // parameters, transitions added or removed) bump GetVersion(), and the animators rebind on their next update.
    class CORE_API AnimatorController
    {
    public:
        static constexpr size_t NoIndex = static_cast<size_t>(-1);

        explicit AnimatorController(std::string name = "Animator");

        AnimatorController(const AnimatorController&) = delete;
        AnimatorController& operator=(const AnimatorController&) = delete;

        CORE_FORCE_INLINE const std::string& GetName() const { return mName; }
        CORE_FORCE_INLINE void SetName(std::string name) { mName = std::move(name); }
        CORE_FORCE_INLINE uint64_t GetVersion() const { return mVersion; }
        // Call after changing the structure through a non-const reference (e.g. a state's Transitions vector).
        CORE_FORCE_INLINE void MarkChanged() { ++mVersion; }

        // --- Parameters ---
        // False (logged) when the name is empty or taken.
        bool AddParameter(std::string name, AnimatorParameterValue defaultValue);
        bool AddParameter(std::string name, AnimatorParameterSpec type);
        bool RemoveParameter(std::string_view name);
        // Renames the parameter and the conditions using it; false when the new name is empty or taken.
        bool RenameParameter(size_t index, std::string newName);
        // Changes the default value (and type) of a parameter.
        void SetParameterDefault(size_t index, AnimatorParameterValue defaultValue);
        size_t FindParameter(std::string_view name) const;
        CORE_FORCE_INLINE const std::vector<AnimatorParameter>& GetParameters() const { return mParameters; }

        // --- States ---
        // The first state added becomes the default state. The clip joins the library.
        AnimatorState& AddState(std::string name, Shared<AnimationClip> clip = nullptr);
        // Removes the state and the transitions to it; the indices above it shift down.
        bool RemoveState(size_t index);
        size_t FindState(std::string_view name) const;
        // The index of the state with this AnimatorState::Id, NoIndex when it was removed.
        size_t FindStateById(size_t id) const;
        AnimatorState* GetState(size_t index);
        const AnimatorState* GetState(size_t index) const;
        CORE_FORCE_INLINE std::vector<AnimatorState>& GetStates() { return mStates; }
        CORE_FORCE_INLINE const std::vector<AnimatorState>& GetStates() const { return mStates; }
        CORE_FORCE_INLINE size_t GetDefaultState() const { return mDefaultState; }
        void SetDefaultState(size_t index);

        // --- Transitions ---
        // nullptr when an index is out of range. The reference stays valid until the next structural change.
        AnimatorTransition* AddTransition(size_t fromState, size_t toState);
        AnimatorTransition* AddAnyStateTransition(size_t toState);
        // fromState NoIndex means Any State.
        bool RemoveTransition(size_t fromState, size_t transitionIndex);
        // The transitions leaving fromState (NoIndex: Any State); nullptr when out of range.
        std::vector<AnimatorTransition>* GetTransitions(size_t fromState);
        const std::vector<AnimatorTransition>* GetTransitions(size_t fromState) const;
        CORE_FORCE_INLINE const std::vector<AnimatorTransition>& GetAnyStateTransitions() const { return mAnyStateTransitions; }

        // --- Clips ---
        // Adds a new empty clip to the library.
        Shared<AnimationClip> CreateClip(std::string name, AnimationWrapMode wrapMode = AnimationWrapMode::Loop);
        void AddClip(Shared<AnimationClip> clip);
        // Removes the clip from the library and from the states playing it.
        bool RemoveClip(const AnimationClip* clip);
        Shared<AnimationClip> FindClip(std::string_view name) const;
        CORE_FORCE_INLINE const std::vector<Shared<AnimationClip>>& GetClips() const { return mClips; }

    private:
        std::string mName;
        std::vector<AnimatorParameter> mParameters;
        std::vector<AnimatorState> mStates;
        std::vector<AnimatorTransition> mAnyStateTransitions;
        std::vector<Shared<AnimationClip>> mClips;
        size_t mDefaultState = NoIndex;
        size_t mLastStateId = 0;
        size_t mLastTransitionId = 0;
        uint64_t mVersion = 0;
    };
}
