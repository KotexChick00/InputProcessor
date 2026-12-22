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

    static float GetDistanceSquared(const glm::vec3& position, const glm::vec3& viewPosition)
    {
        const glm::vec3 offset = position - viewPosition;
        return glm::dot(offset, offset);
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
        mShadowOverflowLogged = false;
        mPointShadowOverflowLogged = false;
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

    void LightManager::BuildLightBlock(LightBlockData& lightBlock, ShadowCasterList& casters, const glm::vec3& viewPosition)
    {
        lightBlock.Ambient = glm::vec4(mAmbient.Red, mAmbient.Green, mAmbient.Blue, 1.f);
        lightBlock.Counts = glm::ivec4(0);
        casters.Clear();
        const bool shadows = mShadowSettings.Enabled;

        // Directional lights take the atlas tiles first, in component order
        for (const DirectionalLightComponent& light : GetDirectionalLights())
        {
            const glm::vec3 direction = GetLightDirection(GetLightTransform(light));
            const int index = AddDirectionalLight(lightBlock, light, direction);
            if (index < 0 || !shadows || !light.CastShadows)
            {
                continue;
            }
            if (!HasRoom(casters.MapCount, MAX_SHADOW_MAPS, mShadowOverflowLogged, "shadow-casting directional/spot"))
            {
                continue;
            }

            ShadowCaster& caster = casters.Maps[casters.MapCount];
            caster = ShadowCaster();
            caster.Type = ShadowCasterType::Directional;
            caster.Direction = glm::vec3(lightBlock.Directional[index].Direction);
            caster.Slot = casters.MapCount++;
            lightBlock.Directional[index].Shadow.x = static_cast<float>(caster.Slot);
        }

        ShadowCandidate pointCandidates[MAX_POINT_LIGHTS];
        int pointCandidateCount = 0;
        for (const PointLightComponent& light : GetPointLights())
        {
            const glm::vec3 position = GetLightPosition(GetLightTransform(light));
            const int index = AddPointLight(lightBlock, light, position);
            if (index >= 0 && shadows && light.CastShadows)
            {
                pointCandidates[pointCandidateCount++] = {index, GetDistanceSquared(position, viewPosition)};
            }
        }

        ShadowCandidate spotCandidates[MAX_SPOT_LIGHTS];
        int spotCandidateCount = 0;
        for (const SpotLightComponent& light : GetSpotLights())
        {
            const TransformComponent* transform = GetLightTransform(light);
            const glm::vec3 position = GetLightPosition(transform);
            const int index = AddSpotLight(lightBlock, light, position, GetLightDirection(transform));
            if (index >= 0 && shadows && light.CastShadows)
            {
                spotCandidates[spotCandidateCount++] = {index, GetDistanceSquared(position, viewPosition)};
            }
        }

        // The atlas tiles left go to the spot lights nearest to the camera
        AssignNearestSlots(spotCandidates, spotCandidateCount, casters.MapCount, MAX_SHADOW_MAPS, mShadowOverflowLogged, "shadow-casting directional/spot", [&](int index, int slot)
        {
            const SpotLightData& spot = lightBlock.Spot[index];
            ShadowCaster& caster = casters.Maps[slot];
            caster = ShadowCaster();
            caster.Type = ShadowCasterType::Spot;
            caster.Position = glm::vec3(spot.PositionRange);
            caster.Direction = glm::vec3(spot.DirectionCosOuter);
            caster.OuterConeAngle = glm::acos(glm::clamp(spot.DirectionCosOuter.w, -1.f, 1.f));
            caster.Range = spot.PositionRange.w;
            caster.Slot = slot;
            lightBlock.Spot[index].Shadow.x = static_cast<float>(slot);
        });

        // The cubemaps go to the point lights nearest to the camera
        AssignNearestSlots(pointCandidates, pointCandidateCount, casters.PointMapCount, MAX_POINT_SHADOW_MAPS, mPointShadowOverflowLogged, "shadow-casting point", [&](int index, int slot)
        {
            const PointLightData& point = lightBlock.Point[index];
            ShadowCaster& caster = casters.PointMaps[slot];
            caster = ShadowCaster();
            caster.Type = ShadowCasterType::Point;
            caster.Position = glm::vec3(point.PositionRange);
            caster.Range = point.PositionRange.w;
            caster.Slot = slot;
            lightBlock.Point[index].Shadow.x = static_cast<float>(slot);
        });

        const bool hasLights = lightBlock.Counts.x + lightBlock.Counts.y + lightBlock.Counts.z > 0;
        if (!hasLights && mUseDefaultLight)
        {
            AddDirectionalLight(lightBlock, mDefaultLight, mDefaultLightDirection);
        }
    }

    template <typename AssignSlot>
    void LightManager::AssignNearestSlots(ShadowCandidate* candidates, int candidateCount, int& slotCount, int maxSlotCount, bool& overflowLogged, const char* typeName, AssignSlot assign)
    {
        std::sort(candidates, candidates + candidateCount, [](const ShadowCandidate& first, const ShadowCandidate& second) { return first.DistanceSquared < second.DistanceSquared; });
        for (int candidate = 0; candidate < candidateCount; ++candidate)
        {
            if (!HasRoom(slotCount, maxSlotCount, overflowLogged, typeName))
            {
                return;
            }
            assign(candidates[candidate].Index, slotCount++);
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
