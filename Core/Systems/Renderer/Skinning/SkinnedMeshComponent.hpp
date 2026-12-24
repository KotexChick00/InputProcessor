#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/Skinning/Skin.hpp>

namespace CoreEngine
{
    // Makes the MeshComponent of the same entity follow the joints of a skin, by the JointIndices and JointWeights of its
    // MeshData. The entity's own transform then places nothing (as glTF specifies): the joints do.
    class CORE_API SkinnedMeshComponent : public ECS::IComponent
    {
    public:
        SkinnedMeshComponent() = default;
        explicit SkinnedMeshComponent(Shared<const Skin> skin)
            : mSkin(std::move(skin))
        { }

        CORE_FORCE_INLINE const Shared<const Skin>& GetSkin() const { return mSkin; }
        CORE_FORCE_INLINE void SetSkin(Shared<const Skin> skin) { mSkin = std::move(skin); }

    private:
        Shared<const Skin> mSkin;
    };
}
