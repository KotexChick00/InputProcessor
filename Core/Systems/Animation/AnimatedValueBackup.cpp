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
        KeepProperty(target, property);
        // Kept after, so given back before: the property's own value has the last word.
        if (const IAnimatableProperty* companion = property.GetCompanion())
        {
            KeepProperty(target, *companion);
        }
    }

    void AnimatedValueBackup::KeepProperty(const Node& target, const IAnimatableProperty& property)
    {
        const KeptKey key{GetTargetID(target.GetEntityID()), &property};
        if (mKept.contains(key))
        {
            return;
        }
        // The values all backups hold, for the next one that writes to the same property.
        static std::map<KeptKey, std::weak_ptr<KeptValue>> sHeld;
        const auto found = sHeld.find(key);
        Shared<KeptValue> kept = found != sHeld.end() ? found->second.lock() : nullptr;
        if (kept == nullptr)
        {
            Unique<IAnimationTrack> value = Read(target, property);
            if (value == nullptr)
            {
                return;
            }
            std::erase_if(sHeld, [](const auto& entry) { return entry.second.expired(); });
            kept = std::make_shared<KeptValue>(KeptValue{key.first, std::move(value)});
            sHeld[key] = kept;
        }
        mValues.push_back(std::move(kept));
        mKept.insert(key);
    }

    void AnimatedValueBackup::Restore()
    {
        // The oldest last: two properties may be the same value, and the one kept later was read after the other had
        // been animated.
        for (const Shared<KeptValue>& kept : mValues | std::views::reverse)
        {
            Node* target = kept.use_count() == 1 ? FindTarget(kept->Target) : nullptr;
            if (target != nullptr)
            {
                kept->Value->Apply(*target, 0.f);
            }
        }
        mValues.clear();
        mKept.clear();
        mTakenOff = false;
    }

    void AnimatedValueBackup::Swap()
    {
        if (mValues.empty())
        {
            return;
        }
        mTakenOff = !mTakenOff;
        // The first backup to take the pose off exchanges a value, the last one to put it on again exchanges it back.
        std::vector<KeptValue*> exchanged;
        for (const Shared<KeptValue>& kept : mValues)
        {
            const bool exchange = mTakenOff ? kept->TakenOff++ == 0 : --kept->TakenOff == 0;
            if (exchange)
            {
                exchanged.push_back(kept.get());
            }
        }
        // All are read before one is written, and written in the order of Restore, for the same reason.
        std::vector<Unique<IAnimationTrack>> current;
        current.reserve(exchanged.size());
        for (const KeptValue* kept : exchanged)
        {
            const Node* target = FindTarget(kept->Target);
            current.push_back(target != nullptr ? Read(*target, *kept->Value->GetProperty()) : nullptr);
        }
        for (size_t i = exchanged.size(); i-- > 0;)
        {
            if (current[i] != nullptr) // Otherwise there is nothing to write to now; Restore may find it again
            {
                exchanged[i]->Value->Apply(*FindTarget(exchanged[i]->Target), 0.f);
                exchanged[i]->Value = std::move(current[i]);
            }
        }
    }
}
