#pragma once
#include <Systems/Animation/AnimationTrack.hpp>
#include <Scene/Node.hpp>
#include <functional>

namespace CoreEngine
{
    // A TypedAnimatableProperty<T> stored in the component TComponent of the node, read and written through a
    // getter and a setter (lambdas given to AnimatablePropertyRegistry::Register).
    template <typename TComponent, typename T>
    class ComponentProperty : public TypedAnimatableProperty<T>
    {
    public:
        using Getter = std::function<T(const TComponent&)>;
        using Setter = std::function<void(TComponent&, const T&)>;
        using Condition = std::function<bool(const TComponent&)>;

        ComponentProperty(std::string name, Getter getter, Setter setter, Condition condition = {})
            : TypedAnimatableProperty<T>(std::move(name))
            , mGetter(std::move(getter))
            , mSetter(std::move(setter))
            , mCondition(std::move(condition))
        {
        }

        bool IsAvailableOn(const Node& node) const override
        {
            const TComponent* component = node.GetComponent<TComponent>();
            return component != nullptr && (!mCondition || mCondition(*component));
        }

        bool Get(const Node& node, T& value) const override
        {
            const TComponent* component = node.GetComponent<TComponent>();
            if (component == nullptr)
            {
                return false;
            }
            value = mGetter(*component);
            return true;
        }

        bool Set(Node& node, const T& value) const override
        {
            TComponent* component = node.GetComponent<TComponent>();
            if (component == nullptr)
            {
                return false;
            }
            mSetter(*component, value);
            return true;
        }

    private:
        Getter mGetter;
        Setter mSetter;
        Condition mCondition;
    };
}
