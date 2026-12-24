#pragma once
#include <Systems/Animation/Property/ComponentProperty.hpp>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace CoreEngine
{
    // Every property animations can drive, by name. It owns the properties for the whole program, so tracks keep
    // plain pointers to them. The engine's properties are registered when the registry is first used
    // (BuiltInAnimatableProperties); a client registers the properties of its own components with Register.
    class CORE_API AnimatablePropertyRegistry
    {
    public:
        static AnimatablePropertyRegistry& GetInstance();

        AnimatablePropertyRegistry(const AnimatablePropertyRegistry&) = delete;
        AnimatablePropertyRegistry& operator=(const AnimatablePropertyRegistry&) = delete;

        // Registers the property name ("Component.Field") of type T, stored in the component TComponent:
        // getter is T(const TComponent&), setter void(TComponent&, const T&). condition, when given, tells whether a node
        // with the component has the property at all (IsAvailableOn).
        // Returns it, or nullptr (logged) when the name is already taken.
        template <typename TComponent, typename T, typename TGetter, typename TSetter>
        const TypedAnimatableProperty<T>* Register(
            std::string name,
            TGetter&& getter,
            TSetter&& setter,
            ComponentProperty<TComponent, T>::Condition condition = {}
        )
        {
            using Property = ComponentProperty<TComponent, T>;
            Unique<Property> property = std::make_unique<Property>(
                std::move(name),
                typename Property::Getter(std::forward<TGetter>(getter)),
                typename Property::Setter(std::forward<TSetter>(setter)),
                std::move(condition)
            );
            const Property* added = property.get();
            return Add(std::move(property)) ? added : nullptr;
        }

        // The property name is another form of the value the component stores as the property stored, like the angles of
        // a quaternion. Reading one and writing it back changes the last digits, so whoever keeps a value keeps the
        // stored one (IAnimatableProperty::GetStored). Both are registered already.
        void SetStored(std::string_view name, std::string_view stored);
        // The companion is kept and given back with the stored property name (IAnimatableProperty::GetCompanion).
        // Both are registered already.
        void SetCompanion(std::string_view name, std::string_view companion);

        // nullptr when no property has that name.
        const IAnimatableProperty* Find(std::string_view name) const;

        // The property as a TypedAnimatableProperty<T>; nullptr when missing or of another type.
        template <typename T>
        const TypedAnimatableProperty<T>* FindAs(std::string_view name) const
        {
            return dynamic_cast<const TypedAnimatableProperty<T>*>(Find(name));
        }

        // In registration order.
        CORE_FORCE_INLINE const std::vector<Unique<IAnimatableProperty>>& GetAll() const { return mProperties; }

    private:
        AnimatablePropertyRegistry();

        bool Add(Unique<IAnimatableProperty> property);

    private:
        std::vector<Unique<IAnimatableProperty>> mProperties;
        std::unordered_map<std::string, size_t> mIndexByName;
    };
}
