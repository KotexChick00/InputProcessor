#pragma once
#include <pch.h>
#include <ECS/ECSType.hpp>
#include <Systems/Animation/IAnimationTrack.hpp>
#include <set>
#include <utility>
#include <vector>

namespace CoreEngine
{
    // The values properties had before an animation wrote to them, to give them back when it stops.
    class CORE_API AnimatedValueBackup
    {
    public:
        AnimatedValueBackup() = default;
        AnimatedValueBackup(const AnimatedValueBackup&) = delete;
        AnimatedValueBackup& operator=(const AnimatedValueBackup&) = delete;

        // Call before track writes to target. Keeps the current value of its property, unless one is kept already.
        void Keep(const Node& target, const IAnimationTrack& track);
        // Gives every value back and forgets them all. A node destroyed since is left out.
        void Restore();
        // Exchanges the values the animation wrote with the kept ones, which then are the animated ones. Called twice,
        // everything is as it was. For reading the scene as it is without the animation, in the middle of it.
        void Swap();
        CORE_FORCE_INLINE bool IsEmpty() const { return mValues.empty(); }

    private:
        // The node of a target: its entity's id and generation. The node may be gone, and its id another node's.
        using TargetID = std::pair<ECS::EntityID, uint32_t>;

        struct KeptValue
        {
            TargetID Target;
            Unique<IAnimationTrack> Value; // One key
        };

        static TargetID GetTargetID(ECS::EntityID entity);
        // Null when the node is gone.
        static Node* FindTarget(const TargetID& targetID);
        // The value there is now, null when the node lacks the component.
        static Unique<IAnimationTrack> Read(const Node& target, const IAnimatableProperty& property);

        std::vector<KeptValue> mValues; // In the order they were kept
        std::set<std::pair<TargetID, const IAnimatableProperty*>> mKept;
    };
}
