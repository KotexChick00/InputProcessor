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

    void AnimatedValueBackup::Keep(const Node& target, const IAnimationTrack& track)
    {
        const IAnimatableProperty* property = track.GetProperty();
        const TargetID targetID = GetTargetID(target.GetEntityID());
        if (mKept.contains({targetID, property}) || !property->IsAvailableOn(target))
        {
            return;
        }
        Unique<IAnimationTrack> value = property->CreateTrack(std::string());
        if (value->RecordKey(target, 0.f, KeyInterpolationSpec::Step))
        {
            mValues.push_back({targetID, std::move(value)});
            mKept.emplace(targetID, property);
        }
    }

    void AnimatedValueBackup::Restore()
    {
        // The oldest last: two properties may be the same value (Transform.Rotation and Transform.RotationEuler), and
        // the one kept later was read after the other had been animated.
        for (const KeptValue& kept : mValues | std::views::reverse)
        {
            Node* target = Node::FromEntity(kept.Target.first);
            if (target != nullptr && GetTargetID(kept.Target.first) == kept.Target)
            {
                kept.Value->Apply(*target, 0.f);
            }
        }
        mValues.clear();
        mKept.clear();
    }
}
