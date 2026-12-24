#pragma once
#include <Editor/Inspectors/PropertyHelpers.hpp>
#include <Scene/Node.hpp>

namespace Editor
{
    // How the InspectorPanel shows, adds and removes one kind of component. The
    // panel gives every component of the selected node a category (with an Enabled
    // checkbox it handles itself) that Populate fills, and sends each change of
    // those properties to Apply.
    class IComponentInspector
    {
    public:
        virtual ~IComponentInspector() = default;

        // Category title and property name prefix (unique among the inspectors).
        virtual const char* GetName() const = 0;

        virtual bool Has(const CoreEngine::Node& node) const = 0;
        // False for a component that means nothing added by hand: the panel doesn't offer it.
        virtual bool CanAdd() const { return true; }
        // Adds the component with default values.
        virtual void Add(CoreEngine::Node& node) = 0;
        virtual void Remove(CoreEngine::Node& node) = 0;
        // False for a component that nothing turns off: the panel shows no Enabled box.
        virtual bool CanDisable() const { return true; }
        virtual bool IsEnabled(const CoreEngine::Node& node) const = 0;
        virtual void SetEnabled(CoreEngine::Node& node, bool enabled) = 0;

        virtual void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) = 0;
        // True when the inspector must be rebuilt (other fields depend on this one).
        // Never for a choice (AddEnum) field: the rebuild clears the grid while that
        // field's combo box is still alive, and painting it then reads the freed
        // choices (crash in wxPGComboBox::OnDrawItem). Show every field instead and
        // keep them all valid.
        virtual bool Apply(CoreEngine::Node& node, const PropertyChange& change) = 0;
    };

    // The common part for a component type T.
    template <typename T>
    class ComponentInspector : public IComponentInspector
    {
    public:
        bool Has(const CoreEngine::Node& node) const override { return node.HasComponent<T>(); }
        void Remove(CoreEngine::Node& node) override { node.RemoveComponent<T>(); }

        bool IsEnabled(const CoreEngine::Node& node) const override
        {
            const T* component = node.GetComponent<T>();
            return component != nullptr && component->IsEnabled();
        }

        void SetEnabled(CoreEngine::Node& node, bool enabled) override
        {
            if (T* component = node.GetComponent<T>())
            {
                component->SetEnabled(enabled);
            }
        }
    };
}
