#pragma once
#include <pch.h>
#include <ECS/ComponentManager.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <Systems/Renderer/ToneMappingSpec.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Shadow/ShadowCaster.hpp>
#include <Systems/Renderer/Shadow/ShadowSettings.hpp>

namespace CoreEngine
{
    // Gathers the enabled DirectionalLightComponents, PointLightComponents and SpotLightComponents into the LightBlock
    // the RendererSystem uploads every frame, and holds the scene settings that aren't a light of their own (the
    // ambient, the shadow settings, the tone mapping). The lights themselves live in the ComponentManager.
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

        // Shadows of the lights with CastShadows, read by the RendererSystem every frame. The values are clamped to
        // the supported ones (sizes rounded down to a power of two in their range, PcfKernelRadius 0..3).
        void SetShadowSettings(const ShadowSettings& settings);
        CORE_FORCE_INLINE const ShadowSettings& GetShadowSettings() const { return mShadowSettings; }

        // How the lit colors are brought into the displayed range (None by default), read by the RendererSystem every frame.
        CORE_FORCE_INLINE void SetToneMapping(ToneMappingSpec toneMapping) { mToneMapping = toneMapping; }
        CORE_FORCE_INLINE ToneMappingSpec GetToneMapping() const { return mToneMapping; }

        // Every enabled light of each type.
        ECS::ComponentView<DirectionalLightComponent> GetDirectionalLights() const;
        ECS::ComponentView<PointLightComponent> GetPointLights() const;
        ECS::ComponentView<SpotLightComponent> GetSpotLights() const;

        // Fills the LightBlock from the enabled lights, placed by their entity's TransformComponent.
        // The lights beyond MAX_*_LIGHTS are dropped (logged once per type).
        // When the shadows are enabled, the lights with CastShadows get a shadow map (their Shadow.x slot, listed in
        // casters): the directional lights first, then the spot lights nearest to viewPosition share the
        // MAX_SHADOW_MAPS atlas tiles; the point lights nearest to viewPosition get the MAX_POINT_SHADOW_MAPS cubemaps.
        // The others are lit without a shadow (logged once). The default light never casts a shadow.
        // The ShadowRenderer fills ShadowMatrices/ShadowTiles and Counts.w afterwards.
        void BuildLightBlock(LightBlockData& lightBlock, ShadowCasterList& casters, const glm::vec3& viewPosition);

        // Back to the default settings (Application::Shutdown).
        void Clear();

    private:
        LightManager();
        ~LightManager() = default;

        // A light waiting for a shadow map: its index in the LightBlock and its squared distance to the camera.
        struct ShadowCandidate
        {
            int Index;
            float DistanceSquared;
        };

        // direction: where the light travels (normalized when it is uploaded). Each returns the light's index in the
        // LightBlock, or -1 when there is no room (its Shadow starts without a slot).
        int AddDirectionalLight(LightBlockData& lightBlock, const DirectionalLightComponent& light, const glm::vec3& direction);
        int AddPointLight(LightBlockData& lightBlock, const PointLightComponent& light, const glm::vec3& position);
        int AddSpotLight(LightBlockData& lightBlock, const SpotLightComponent& light, const glm::vec3& position, const glm::vec3& direction);
        // Sorts the candidates from the nearest and gives them the free slots through assign(index, slot); the others
        // are logged once through overflowLogged.
        template <typename AssignSlot>
        static void AssignNearestSlots(ShadowCandidate* candidates, int candidateCount, int& slotCount, int maxSlotCount, bool& overflowLogged, const char* typeName, AssignSlot assign);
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
        ShadowSettings mShadowSettings;
        ToneMappingSpec mToneMapping = ToneMappingSpec::None;
        bool mShadowOverflowLogged = false;
        bool mPointShadowOverflowLogged = false;
    };
}
