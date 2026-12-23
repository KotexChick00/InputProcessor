#include <Systems/Animation/AnimatedValueBackup.hpp>
#include <Systems/Animation/Property/IAnimatableProperty.hpp>
#include <ECS/EntityManager.hpp>
#include <Scene/Node.hpp>
#include <ranges>

namespace CoreEngine
{
    AnimatedValueBackup::TargetID AnimatedValueBackup::GetTargetID(ECS::EntityID entity)
    {
        return {entity, ECS::EntityManager::GetInstance().GetGeneration(entity)};
    }

    Node* AnimatedValueBackup::FindTarget(const TargetID& targetID)
    {
        return GetTargetID(targetID.first) == targetID ? Node::FromEntity(targetID.first) : nullptr;
    }

    Unique<IAnimationTrack> AnimatedValueBackup::Read(const Node& target, const IAnimatableProperty& property)
    {
        Unique<IAnimationTrack> value = property.CreateTrack(std::string());
        return value->RecordKey(target, 0.f, KeyInterpolationSpec::Step) ? std::move(value) : nullptr;
    }

    void AnimatedValueBackup::Keep(const Node& target, const IAnimationTrack& track)
    {
        const IAnimatableProperty& property = track.GetProperty()->GetStored();
        const TargetID targetID = GetTargetID(target.GetEntityID());
        if (mKept.contains({targetID, &property}))
        {
            return;
        }
        if (Unique<IAnimationTrack> value = Read(target, property))
        {
            mValues.push_back({targetID, std::move(value)});
            mKept.emplace(targetID, &property);
        }
    }

    void AnimatedValueBackup::Restore()
    {
        // The oldest last: two properties may be the same value, and the one kept later was read after the other had
        // been animated.
        for (const KeptValue& kept : mValues | std::views::reverse)
        {
            if (Node* target = FindTarget(kept.Target))
            {
                kept.Value->Apply(*target, 0.f);
            }
        }
        mValues.clear();
        mKept.clear();
    }

    void AnimatedValueBackup::Swap()
    {
        // All are read before one is written, and written in the order of Restore, for the same reason.
        std::vector<Unique<IAnimationTrack>> current;
        current.reserve(mValues.size());
        for (const KeptValue& kept : mValues)
        {
            const Node* target = FindTarget(kept.Target);
            current.push_back(target != nullptr ? Read(*target, *kept.Value->GetProperty()) : nullptr);
        }
        for (size_t i = mValues.size(); i-- > 0;)
        {
            if (current[i] != nullptr) // Otherwise there is nothing to write to now; Restore may find it again
            {
                mValues[i].Value->Apply(*FindTarget(mValues[i].Target), 0.f);
                mValues[i].Value = std::move(current[i]);
            }
        }
    }
}
