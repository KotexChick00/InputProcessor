#include <Systems/Animation/Property/AnimatablePropertyRegistry.hpp>
#include <Systems/Animation/Property/BuiltInAnimatableProperties.hpp>
#include <Logger/Logger.hpp>

namespace CoreEngine
{
    AnimatablePropertyRegistry& AnimatablePropertyRegistry::GetInstance()
    {
        static AnimatablePropertyRegistry sInstance;
        return sInstance;
    }

    AnimatablePropertyRegistry::AnimatablePropertyRegistry()
    {
        BuiltInAnimatableProperties::Register(*this);
    }

    const IAnimatableProperty* AnimatablePropertyRegistry::Find(std::string_view name) const
    {
        const auto found = mIndexByName.find(std::string(name));
        return found == mIndexByName.end() ? nullptr : mProperties[found->second].get();
    }

    void AnimatablePropertyRegistry::SetStored(std::string_view name, std::string_view stored)
    {
        const auto found = mIndexByName.find(std::string(name));
        const IAnimatableProperty* target = Find(stored);
        if (found == mIndexByName.end() || target == nullptr)
        {
            IP_ENGINE_WARN("AnimatablePropertyRegistry: '{}' or '{}' isn't registered", name, stored);
            return;
        }
        mProperties[found->second]->mStored = target;
    }

    void AnimatablePropertyRegistry::SetCompanion(std::string_view name, std::string_view companion)
    {
        const auto found = mIndexByName.find(std::string(name));
        const IAnimatableProperty* other = Find(companion);
        if (found == mIndexByName.end() || other == nullptr)
        {
            IP_ENGINE_WARN("AnimatablePropertyRegistry: '{}' or '{}' isn't registered", name, companion);
            return;
        }
        mProperties[found->second]->mCompanion = other;
    }

    bool AnimatablePropertyRegistry::Add(Unique<IAnimatableProperty> property)
    {
        if (mIndexByName.contains(property->GetName()))
        {
            IP_ENGINE_WARN("AnimatablePropertyRegistry: the property '{}' is already registered", property->GetName());
            return false;
        }
        mIndexByName.emplace(property->GetName(), mProperties.size());
        mProperties.push_back(std::move(property));
        return true;
    }
}
