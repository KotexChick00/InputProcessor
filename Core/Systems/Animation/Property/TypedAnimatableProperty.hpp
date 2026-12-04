#pragma once
#include <Systems/Animation/Property/IAnimatableProperty.hpp>

namespace CoreEngine
{
    // An animatable property holding a value of type T (AnimationValueTraits<T> must exist).
    // CreateTrack is defined in AnimationTrack.hpp, after AnimationTrack<T>.
    template <typename T>
    class TypedAnimatableProperty : public IAnimatableProperty
    {
    public:
        using ValueType = T;

        // Reads the value on node; false when node lacks the component.
        virtual bool Get(const Node& node, T& value) const = 0;
        // Writes the value on node; false when node lacks the component.
        virtual bool Set(Node& node, const T& value) const = 0;

        Unique<IAnimationTrack> CreateTrack(std::string targetPath) const override;

    protected:
        explicit TypedAnimatableProperty(std::string name)
            : IAnimatableProperty(std::move(name))
        {
        }
    };
}
