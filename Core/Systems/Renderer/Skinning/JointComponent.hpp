#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/Skinning/Skin.hpp>
#include <vector>

namespace CoreEngine
{
    // That a node is the joint number Index of a skin.
    struct JointBinding
    {
        Shared<const CoreEngine::Skin> Skin;
        unsigned int Index = 0;

        bool operator==(const JointBinding&) const = default;
    };

    // The joints a node is: it may be one of several skins. The mesh follows the node's world matrix, so renaming the node
    // or giving it another parent keeps it bound.
    class CORE_API JointComponent : public ECS::IComponent
    {
    public:
        CORE_FORCE_INLINE const std::vector<JointBinding>& GetBindings() const { return mBindings; }
        CORE_FORCE_INLINE void SetBindings(std::vector<JointBinding> bindings) { mBindings = std::move(bindings); }
        CORE_FORCE_INLINE void AddBinding(JointBinding binding) { mBindings.push_back(std::move(binding)); }

    private:
        std::vector<JointBinding> mBindings;
    };
}
