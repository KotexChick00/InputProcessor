#pragma once
#include <pch.h>
#include <ECS/ComponentManager.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>

namespace CoreEngine
{
    // Gathers the enabled DirectionalLightComponents, PointLightComponents and SpotLightComponents into the LightBlock
    // the RendererSystem uploads every frame, and holds the scene settings that aren't a light of their own (the
    // ambient). The lights themselves live in the ComponentManager.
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
        // The default light has no entity, so its direction is given here.
        void SetDefaultLight(const DirectionalLightComponent& light, const glm::vec3& direction);
        CORE_FORCE_INLINE const DirectionalLightComponent& GetDefaultLight() const { return mDefaultLight; }

        // Every enabled light of each type.
        ECS::ComponentView<DirectionalLightComponent> GetDirectionalLights() const;
        ECS::ComponentView<PointLightComponent> GetPointLights() const;
        ECS::ComponentView<SpotLightComponent> GetSpotLights() const;

        // Fills the LightBlock from the enabled lights, placed by their entity's TransformComponent.
        // The lights beyond MAX_*_LIGHTS are dropped (logged once per type).
        void BuildLightBlock(LightBlockData& lightBlock);

        // Back to the default settings (Application::Shutdown).
        void Clear();

    private:
        LightManager();
        ~LightManager() = default;

        // direction: where the light travels (normalized when it is uploaded).
        void AddDirectionalLight(LightBlockData& lightBlock, const DirectionalLightComponent& light, const glm::vec3& direction);
        void AddPointLight(LightBlockData& lightBlock, const PointLightComponent& light, const glm::vec3& position);
        void AddSpotLight(LightBlockData& lightBlock, const SpotLightComponent& light, const glm::vec3& position, const glm::vec3& direction);
        // False when count already reached maxCount (logged once through overflowLogged).
        static bool HasRoom(int count, int maxCount, bool& overflowLogged, const char* typeName);

    private:
        ColorRGBA mAmbient;
        bool mUseDefaultLight = true;
        DirectionalLightComponent mDefaultLight;
        glm::vec3 mDefaultLightDirection = glm::vec3(0.f, -1.f, 0.f);
        bool mDirectionalOverflowLogged = false;
        bool mPointOverflowLogged = false;
        bool mSpotOverflowLogged = false;
    };
}
