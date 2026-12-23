#pragma once
#include <pch.h>
#include <string>

namespace CoreEngine
{
    class Node;
    class IAnimationTrack;

    // A value of a component that animations can drive, known by a unique name "Component.Field"
    // (e.g. "Transform.Position"). Registered in the AnimatablePropertyRegistry, which owns it for the whole
    // program; TypedAnimatableProperty<T> adds the typed Get/Set.
    class CORE_API IAnimatableProperty
    {
    public:
        virtual ~IAnimatableProperty() = default;

        CORE_FORCE_INLINE const std::string& GetName() const { return mName; }

        // The property to read when a value is kept to be given back: this one, unless it shows the value of another
        // property in a form that loses digits (AnimatablePropertyRegistry::SetStored).
        CORE_FORCE_INLINE const IAnimatableProperty& GetStored() const { return mStored != nullptr ? *mStored : *this; }

        // A second value kept and given back with this stored one, because writing the other form changes it too
        // (AnimatablePropertyRegistry::SetCompanion). Null: none.
        CORE_FORCE_INLINE const IAnimatableProperty* GetCompanion() const { return mCompanion; }

        // True when node has the component holding this property.
        virtual bool IsAvailableOn(const Node& node) const = 0;
        // Factory method: an empty track of the right value type (AnimationTrack<T>) for this property on the
        // node at targetPath, so callers don't need to know the type.
        virtual Unique<IAnimationTrack> CreateTrack(std::string targetPath) const = 0;

    protected:
        explicit IAnimatableProperty(std::string name)
            : mName(std::move(name))
        {
        }

    private:
        friend class AnimatablePropertyRegistry;

        std::string mName;
        const IAnimatableProperty* mStored = nullptr; // Null: itself
        const IAnimatableProperty* mCompanion = nullptr;
    };
}
