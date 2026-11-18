#pragma once
#include <pch.h>
#include <ECS/ComponentManager.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <Systems/Renderer/Components/LightComponent.hpp>

namespace CoreEngine
{
    // Gathers the enabled LightComponents into the LightBlock the RendererSystem uploads every frame, and holds
    // the scene settings that aren't a light of their own (the ambient). The lights themselves live in the
    // ComponentManager.
    class CORE_API LightManager
    {
    public:
        static LightManager& GetInstance();

        LightManager(const LightManager&) = delete;
        LightManager& operator=(const LightManager&) = delete;

        // Scene ambient, added to every lit pixel (times the material's Ambient and base color).
        CORE_FORCE_INLINE void SetAmbient(const ColorRGBA& ambient) { mAmbient = ambient; }
        CORE_FORCE_INLINE const ColorRGBA& GetAmbient() const { return mAmbient; }

        // True (default): a scene without any enabled light is lit by GetDefaultLight(), so it isn't black.
        CORE_FORCE_INLINE void SetUseDefaultLight(bool useDefaultLight) { mUseDefaultLight = useDefaultLight; }
        CORE_FORCE_INLINE bool IsUsingDefaultLight() const { return mUseDefaultLight; }
        CORE_FORCE_INLINE void SetDefaultLight(const LightComponent& light) { mDefaultLight = light; }
        CORE_FORCE_INLINE const LightComponent& GetDefaultLight() const { return mDefaultLight; }

        // Every enabled light.
        ECS::ComponentView<LightComponent> GetLights() const;

        // Fills the LightBlock from the enabled lights, by type. The lights beyond MAX_*_LIGHTS are dropped
        // (logged once per type).
        void BuildLightBlock(LightBlockData& lightBlock);

        // Back to the default settings (Application::Shutdown).
        void Clear();

    private:
        LightManager();
        ~LightManager() = default;

        void AddLight(LightBlockData& lightBlock, const LightComponent& light);

    private:
        ColorRGBA mAmbient;
        bool mUseDefaultLight = true;
        LightComponent mDefaultLight;
        bool mOverflowLogged[3] = {false, false, false}; // Per LightType
    };
}
