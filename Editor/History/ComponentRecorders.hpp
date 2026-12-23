#pragma once
#include <pch.h>
#include <Scene/Node.hpp>
#include <string_view>
#include <vector>

namespace Editor
{
    // The values of one component at one moment. It never changes, so any number of steps can share it.
    class IComponentRecord
    {
    public:
        virtual ~IComponentRecord() = default;
    };

    // Takes and gives back the values of one kind of component, which is all the history knows of it. Every kind the
    // Inspector edits has one.
    class IComponentRecorder
    {
    public:
        virtual ~IComponentRecorder() = default;

        // The one of its IComponentInspector.
        virtual const char* GetName() const = 0;
        // Null when the node has no such component.
        virtual Shared<const IComponentRecord> Capture(const CoreEngine::Node& node) const = 0;
        // Whether the node is as in the record: for a null one, without the component. The record is one of this
        // recorder's own.
        virtual bool Matches(const CoreEngine::Node& node, const IComponentRecord* record) const = 0;
        // Makes the node match. Adds the component when it is missing; a null record removes it.
        virtual void Apply(CoreEngine::Node& node, const IComponentRecord* record) const = 0;
    };

    class ComponentRecorders
    {
    public:
        static const std::vector<Unique<IComponentRecorder>>& GetAll();
        // Null when there is none of that name.
        static const IComponentRecorder* Find(std::string_view name);
    };
}
