#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>

namespace Editor
{
    // The skin a mesh follows (read-only). It comes with an imported model and can't be added by hand.
    class SkinnedMeshInspector : public ComponentInspector<CoreEngine::SkinnedMeshComponent>
    {
    public:
        const char* GetName() const override { return "Skinned Mesh"; }
        bool CanAdd() const override { return false; }
        void Add(CoreEngine::Node&) override { }
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node&, const PropertyChange&) override { return false; }
    };

    // The joints a node is (read-only). They come with an imported model and can't be added by hand.
    class JointInspector : public ComponentInspector<CoreEngine::JointComponent>
    {
    public:
        const char* GetName() const override { return "Joint"; }
        bool CanAdd() const override { return false; }
        bool CanDisable() const override { return false; }
        void Add(CoreEngine::Node&) override { }
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node&, const PropertyChange&) override { return false; }
    };
}
