#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/Resource/IShader.hpp>
#include <Systems/Renderer/Material/IMaterialData.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>

namespace CoreEngine
{
    // Material the renderer draws the MeshComponent of the same entity with: a shader and the MaterialData
    // applied to it (IMaterialData::ApplyMaterial) before each draw.
    // A null shader means the renderer's default shader of the MaterialData (IMaterialData::GetDefaultShaderType): Phong for
    // a PhongMaterialData, which the MaterialData starts as, PBR for a PbrMaterialData.
    // A custom shader must declare the uniforms its MaterialData sets: the ones both kinds set (LitShaderUniforms.hpp)
    // and the ones of the kind (PhongShaderUniforms.hpp or PbrShaderUniforms.hpp). An entity without this component (or
    // with it disabled) is drawn with its vertex colors and no material.
    class CORE_API MeshMaterialComponent : public ECS::IComponent
    {
    public:
        MeshMaterialComponent()
            : mMaterialData(std::make_unique<PhongMaterialData>())
        {
        }
        explicit MeshMaterialComponent(IShader* shader, Unique<IMaterialData> materialData = std::make_unique<PhongMaterialData>())
            : mShader(shader)
            , mMaterialData(std::move(materialData))
        {
        }
        explicit MeshMaterialComponent(Unique<IMaterialData> materialData)
            : mMaterialData(std::move(materialData))
        {
        }

        MeshMaterialComponent(const MeshMaterialComponent&) = delete;
        MeshMaterialComponent& operator=(const MeshMaterialComponent&) = delete;

        // The shader is borrowed: it belongs to the resource manager and may be shared. Null = the MaterialData's default.
        CORE_FORCE_INLINE IShader* GetShader() const { return mShader; }
        CORE_FORCE_INLINE void SetShader(IShader* shader) { mShader = shader; }

        // Null when cleared: no material uniforms are set (the default Phong shader then draws black).
        CORE_FORCE_INLINE IMaterialData* GetMaterialData() const { return mMaterialData.get(); }
        CORE_FORCE_INLINE void SetMaterialData(Unique<IMaterialData> materialData) { mMaterialData = std::move(materialData); }

        // Replaces the MaterialData with a new T(args...) and returns it.
        template <typename T, typename... TArgs>
        T& EmplaceMaterialData(TArgs&&... args)
        {
            CORE_STATIC_ASSERT(std::is_base_of_v<IMaterialData, T>, "T must derive from IMaterialData");
            Unique<T> materialData = std::make_unique<T>(std::forward<TArgs>(args)...);
            T& result = *materialData;
            mMaterialData = std::move(materialData);
            return result;
        }

        // The MaterialData as a T, or null when it is another kind (or cleared).
        template <typename T>
        T* GetMaterialDataAs() const
        {
            CORE_STATIC_ASSERT(std::is_base_of_v<IMaterialData, T>, "T must derive from IMaterialData");
            return dynamic_cast<T*>(mMaterialData.get());
        }

    private:
        IShader* mShader = nullptr; // Borrowed, owned by the resource manager
        Unique<IMaterialData> mMaterialData;
    };
}
