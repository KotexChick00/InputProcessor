#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <Logger/Logger.hpp>

namespace CoreEngine
{
    // Supported sizes of the shadow maps
    static constexpr unsigned int MIN_ATLAS_SIZE = 1024;
    static constexpr unsigned int MAX_ATLAS_SIZE = 8192;
    static constexpr unsigned int MIN_POINT_MAP_SIZE = 256;
    static constexpr unsigned int MAX_POINT_MAP_SIZE = 2048;
    static constexpr int MAX_PCF_KERNEL_RADIUS = 3;

    // A direction that is safe to normalize (a zero direction points down).
    static glm::vec3 NormalizeDirection(const glm::vec3& direction)
    {
        return glm::dot(direction, direction) > 0.f ? glm::normalize(direction) : glm::vec3(0.f, -1.f, 0.f);
    }

    // The enabled TransformComponent of the light's entity, or null (then the light is at the origin, shining down -Z).
    static const TransformComponent* GetLightTransform(const ECS::IComponent& light)
    {
        const TransformComponent* transform = ECS::ComponentManager::GetInstance().GetComponentByEntityID<TransformComponent>(light.GetOwner());
        return transform != nullptr && transform->IsEnabled() ? transform : nullptr;
    }

    static glm::vec3 GetLightPosition(const TransformComponent* transform)
    {
        return transform != nullptr ? transform->GetWorldPosition() : glm::vec3(0.f);
    }

    static glm::vec3 GetLightDirection(const TransformComponent* transform)
    {
        return transform != nullptr ? transform->GetForward() : glm::vec3(0.f, 0.f, -1.f);
    }

    // size clamped to [minimum, maximum], then rounded down to a power of two.
    static unsigned int ClampPowerOfTwo(unsigned int size, unsigned int minimum, unsigned int maximum)
    {
        size = std::clamp(size, minimum, maximum);
        unsigned int powerOfTwo = minimum;
        while (powerOfTwo * 2 <= size)
        {
            powerOfTwo *= 2;
        }
        return powerOfTwo;
    }

    LightManager& LightManager::GetInstance()
    {
        static LightManager sInstance;
        return sInstance;
    }

    LightManager::LightManager()
    {
        Clear();
    }

    void LightManager::Clear()
    {
        mAmbient = ColorRGBA(.2f, .2f, .2f);
        mUseDefaultLight = true;
        SetDefaultLight(DirectionalLightComponent(ColorRGBA(1.f, 1.f, 1.f), .8f), glm::vec3(-.2f, -1.f, -.3f));
        mShadowSettings = ShadowSettings();
        mToneMapping = ToneMappingSpec::None;
        mDirectionalOverflowLogged = false;
        mPointOverflowLogged = false;
        mSpotOverflowLogged = false;
    }

    void LightManager::SetDefaultLight(const DirectionalLightComponent& light, const glm::vec3& direction)
    {
        mDefaultLight = light;
        mDefaultLightDirection = direction;
    }

    void LightManager::SetShadowSettings(const ShadowSettings& settings)
    {
        mShadowSettings = settings;
        mShadowSettings.PcfKernelRadius = std::clamp(settings.PcfKernelRadius, 0, MAX_PCF_KERNEL_RADIUS);
        mShadowSettings.PointPcfDiskRadius = std::clamp(settings.PointPcfDiskRadius, 0.f, 1.f);
        mShadowSettings.AtlasSize = ClampPowerOfTwo(settings.AtlasSize, MIN_ATLAS_SIZE, MAX_ATLAS_SIZE);
        mShadowSettings.PointMapSize = ClampPowerOfTwo(settings.PointMapSize, MIN_POINT_MAP_SIZE, MAX_POINT_MAP_SIZE);
        mShadowSettings.DirectionalDistance = std::max(settings.DirectionalDistance, 1.f);
        mShadowSettings.CascadeCount = std::clamp(settings.CascadeCount, 1, MAX_SHADOW_CASCADES);
        mShadowSettings.CascadeSplitLambda = std::clamp(settings.CascadeSplitLambda, 0.f, 1.f);
    }

    ECS::ComponentView<DirectionalLightComponent> LightManager::GetDirectionalLights() const
    {
        return ECS::ComponentManager::GetInstance().GetEnabledComponents<DirectionalLightComponent>();
    }

    ECS::ComponentView<PointLightComponent> LightManager::GetPointLights() const
    {
        return ECS::ComponentManager::GetInstance().GetEnabledComponents<PointLightComponent>();
    }

    ECS::ComponentView<SpotLightComponent> LightManager::GetSpotLights() const
    {
        return ECS::ComponentManager::GetInstance().GetEnabledComponents<SpotLightComponent>();
    }

    void LightManager::BuildLightBlock(LightBlockData& lightBlock, ShadowCasterList& casters)
    {
        lightBlock.Ambient = glm::vec4(mAmbient.Red, mAmbient.Green, mAmbient.Blue, 0.f);
        lightBlock.Counts = glm::ivec4(0);
        casters.Clear();
        const bool shadows = mShadowSettings.Enabled;

        // Every light of the block has room for its shadow maps: the slots follow the component order, directional lights
        // (a tile per cascade) before the spot lights
        for (const DirectionalLightComponent& light : GetDirectionalLights())
        {
            const int index = AddDirectionalLight(lightBlock, light, GetLightDirection(GetLightTransform(light)));
            if (index < 0 || !shadows || !light.CastShadows)
            {
                continue;
            }

            DirectionalLightData& directional = lightBlock.Directional[index];
            ShadowCaster& caster = casters.Maps[casters.MapCount];
            caster = ShadowCaster();
            caster.Type = ShadowCasterType::Directional;
            caster.Direction = glm::vec3(directional.Direction);
            caster.Slot = casters.TileCount;
            caster.TileCount = mShadowSettings.CascadeCount;
            casters.TileCount += caster.TileCount;
            ++casters.MapCount;
            directional.Shadow.x = static_cast<float>(caster.Slot);
            directional.Shadow.z = static_cast<float>(caster.TileCount);
        }

        for (const PointLightComponent& light : GetPointLights())
        {
            const int index = AddPointLight(lightBlock, light, GetLightPosition(GetLightTransform(light)));
            if (index < 0 || !shadows || !light.CastShadows)
            {
                continue;
            }

            PointLightData& point = lightBlock.Point[index];
            ShadowCaster& caster = casters.PointMaps[casters.PointMapCount];
            caster = ShadowCaster();
            caster.Type = ShadowCasterType::Point;
            caster.Position = glm::vec3(point.PositionRange);
            caster.Range = point.PositionRange.w;
            caster.Slot = casters.PointMapCount++;
            point.Shadow.x = static_cast<float>(caster.Slot);
        }

        for (const SpotLightComponent& light : GetSpotLights())
        {
            const TransformComponent* transform = GetLightTransform(light);
            const int index = AddSpotLight(lightBlock, light, GetLightPosition(transform), GetLightDirection(transform));
            if (index < 0 || !shadows || !light.CastShadows)
            {
                continue;
            }

            SpotLightData& spot = lightBlock.Spot[index];
            ShadowCaster& caster = casters.Maps[casters.MapCount];
            caster = ShadowCaster();
            caster.Type = ShadowCasterType::Spot;
            caster.Position = glm::vec3(spot.PositionRange);
            caster.Direction = glm::vec3(spot.DirectionCosOuter);
            caster.OuterConeAngle = glm::acos(glm::clamp(spot.DirectionCosOuter.w, -1.f, 1.f));
            caster.Range = spot.PositionRange.w;
            caster.Slot = casters.TileCount++;
            ++casters.MapCount;
            spot.Shadow.x = static_cast<float>(caster.Slot);
        }

        // A light that is turned off is a light of the scene all the same: the default one stands in only where there
        // is none, so that turning the only lamp off leaves the scene dark.
        const ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
        const bool hasLights = components.GetComponentCount<DirectionalLightComponent>() +
                components.GetComponentCount<PointLightComponent>() +
                components.GetComponentCount<SpotLightComponent>() >
            0;
        if (!hasLights && mUseDefaultLight)
        {
            AddDirectionalLight(lightBlock, mDefaultLight, mDefaultLightDirection);
            lightBlock.Ambient.w = 1.f;
        }
    }

    int LightManager::AddDirectionalLight(LightBlockData& lightBlock, const DirectionalLightComponent& light, const glm::vec3& direction)
    {
        if (!HasRoom(lightBlock.Counts.x, MAX_DIRECTIONAL_LIGHTS, mDirectionalOverflowLogged, "directional"))
        {
            return -1;
        }

        const int index = lightBlock.Counts.x++;
        lightBlock.Directional[index].Direction = glm::vec4(NormalizeDirection(direction), 0.f);
        lightBlock.Directional[index].Color = glm::vec4(light.GetRadiance(), 1.f);
        lightBlock.Directional[index].Shadow = glm::vec4(NO_SHADOW_SLOT, light.ShadowBias, 0.f, 0.f);
        return index;
    }

    int LightManager::AddPointLight(LightBlockData& lightBlock, const PointLightComponent& light, const glm::vec3& position)
    {
        if (!HasRoom(lightBlock.Counts.y, MAX_POINT_LIGHTS, mPointOverflowLogged, "point"))
        {
            return -1;
        }

        const int index = lightBlock.Counts.y++;
        lightBlock.Point[index].PositionRange = glm::vec4(position, light.Range);
        lightBlock.Point[index].Color = glm::vec4(light.GetRadiance(), 1.f);
        lightBlock.Point[index].Shadow = glm::vec4(NO_SHADOW_SLOT, light.ShadowBias, 0.f, 0.f);
        return index;
    }

    int LightManager::AddSpotLight(LightBlockData& lightBlock, const SpotLightComponent& light, const glm::vec3& position, const glm::vec3& direction)
    {
        if (!HasRoom(lightBlock.Counts.z, MAX_SPOT_LIGHTS, mSpotOverflowLogged, "spot"))
        {
            return -1;
        }

        const int index = lightBlock.Counts.z++;
        lightBlock.Spot[index].PositionRange = glm::vec4(position, light.Range);
        lightBlock.Spot[index].DirectionCosOuter = glm::vec4(NormalizeDirection(direction), glm::cos(light.OuterConeAngle));
        lightBlock.Spot[index].ColorCosInner = glm::vec4(light.GetRadiance(), glm::cos(light.InnerConeAngle));
        lightBlock.Spot[index].Shadow = glm::vec4(NO_SHADOW_SLOT, light.ShadowBias, 0.f, 0.f);
        return index;
    }

    bool LightManager::HasRoom(int count, int maxCount, bool& overflowLogged, const char* typeName)
    {
        if (count < maxCount)
        {
            return true;
        }

        if (!overflowLogged)
        {
            IP_ENGINE_WARN("LightManager: more than {} {} lights, the extra ones are ignored", maxCount, typeName);
            overflowLogged = true;
        }
        return false;
    }
}
