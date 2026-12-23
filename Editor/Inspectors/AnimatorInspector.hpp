#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>

namespace Editor
{
    // The AnimatorComponent: its controller, speed and Play On Start, and what it plays now. The state machine and
    // the clips are edited in the Animator and Animation panels (View menu).
    class AnimatorInspector : public ComponentInspector<CoreEngine::AnimatorComponent>
    {
    public:
        const char* GetName() const override { return "Animator"; }
        // A new controller with an "Idle" state and its empty clip.
        void Add(CoreEngine::Node& node) override;
        // Stops it first: without the component nothing gives the animated values back.
        void Remove(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
