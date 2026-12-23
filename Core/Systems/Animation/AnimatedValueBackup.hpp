#pragma once
#include <pch.h>
#include <ECS/ECSType.hpp>
#include <Systems/Animation/IAnimationTrack.hpp>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

namespace CoreEngine
{
    // The values properties had before an animation wrote to them, to give them back when it stops. The backups that
    // hold the same property of a node share its value, the one read before any of them wrote to it.
    class CORE_API AnimatedValueBackup
    {
    public:
        AnimatedValueBackup() = default;
        AnimatedValueBackup(const AnimatedValueBackup&) = delete;
        AnimatedValueBackup& operator=(const AnimatedValueBackup&) = delete;

        // Call before track writes to target. Keeps the current value of its property (and of that one's companion),
        // unless this backup or another one keeps one already.
        void Keep(const Node& target, const IAnimationTrack& track);
        // Gives back every value no other backup holds and forgets them all. A node destroyed since is left out.
        void Restore();
        // Exchanges the values the animation wrote with the kept ones, which then are the animated ones. Called twice,
        // everything is as it was. For reading the scene as it is without the animation, in the middle of it. A shared
        // value is exchanged once, however many backups are swapped.
        void Swap();
        CORE_FORCE_INLINE bool IsEmpty() const { return mValues.empty(); }

    private:
        // The node of a target: its entity's id and generation. The node may be gone, and its id another node's.
        using TargetID = std::pair<ECS::EntityID, uint32_t>;

        // A property of a node.
        using KeptKey = std::pair<TargetID, const IAnimatableProperty*>;

        struct KeptValue
        {
            TargetID Target;
            Unique<IAnimationTrack> Value; // One key
            uint32_t TakenOff = 0;         // How many backups holding it have taken the pose off
        };

        void KeepProperty(const Node& target, const IAnimatableProperty& property);
        static TargetID GetTargetID(ECS::EntityID entity);
        // Null when the node is gone.
        static Node* FindTarget(const TargetID& targetID);
        // The value there is now, null when the node lacks the component.
        static Unique<IAnimationTrack> Read(const Node& target, const IAnimatableProperty& property);

        std::vector<Shared<KeptValue>> mValues; // In the order they were kept
        std::set<KeptKey> mKept;
        bool mTakenOff = false; // Swap has been called an odd number of times
    };
}
