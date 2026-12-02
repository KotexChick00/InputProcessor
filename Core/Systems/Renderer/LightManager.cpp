#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <Logger/Logger.hpp>

namespace CoreEngine
{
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
        mDirectionalOverflowLogged = false;
        mPointOverflowLogged = false;
        mSpotOverflowLogged = false;
    }

    void LightManager::SetDefaultLight(const DirectionalLightComponent& light, const glm::vec3& direction)
    {
        mDefaultLight = light;
        mDefaultLightDirection = direction;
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

    void LightManager::BuildLightBlock(LightBlockData& lightBlock)
    {
        lightBlock.Ambient = glm::vec4(mAmbient.Red, mAmbient.Green, mAmbient.Blue, 1.f);
        lightBlock.Counts = glm::ivec4(0);

        for (const DirectionalLightComponent& light : GetDirectionalLights())
        {
            AddDirectionalLight(lightBlock, light, GetLightDirection(GetLightTransform(light)));
        }
        for (const PointLightComponent& light : GetPointLights())
        {
            AddPointLight(lightBlock, light, GetLightPosition(GetLightTransform(light)));
        }
        for (const SpotLightComponent& light : GetSpotLights())
        {
            const TransformComponent* transform = GetLightTransform(light);
            AddSpotLight(lightBlock, light, GetLightPosition(transform), GetLightDirection(transform));
        }

        const bool hasLights = lightBlock.Counts.x + lightBlock.Counts.y + lightBlock.Counts.z > 0;
        if (!hasLights && mUseDefaultLight)
        {
            AddDirectionalLight(lightBlock, mDefaultLight, mDefaultLightDirection);
        }
    }

    void LightManager::AddDirectionalLight(LightBlockData& lightBlock, const DirectionalLightComponent& light, const glm::vec3& direction)
    {
        if (!HasRoom(lightBlock.Counts.x, MAX_DIRECTIONAL_LIGHTS, mDirectionalOverflowLogged, "directional"))
        {
            return;
        }

        const int index = lightBlock.Counts.x++;
        lightBlock.Directional[index].Direction = glm::vec4(NormalizeDirection(direction), 0.f);
        lightBlock.Directional[index].Color = glm::vec4(light.GetRadiance(), 1.f);
    }

    void LightManager::AddPointLight(LightBlockData& lightBlock, const PointLightComponent& light, const glm::vec3& position)
    {
        if (!HasRoom(lightBlock.Counts.y, MAX_POINT_LIGHTS, mPointOverflowLogged, "point"))
        {
            return;
        }

        const int index = lightBlock.Counts.y++;
        lightBlock.Point[index].PositionRange = glm::vec4(position, light.Range);
        lightBlock.Point[index].Color = glm::vec4(light.GetRadiance(), 1.f);
    }

    void LightManager::AddSpotLight(LightBlockData& lightBlock, const SpotLightComponent& light, const glm::vec3& position, const glm::vec3& direction)
    {
        if (!HasRoom(lightBlock.Counts.z, MAX_SPOT_LIGHTS, mSpotOverflowLogged, "spot"))
        {
            return;
        }

        const int index = lightBlock.Counts.z++;
        lightBlock.Spot[index].PositionRange = glm::vec4(position, light.Range);
        lightBlock.Spot[index].DirectionCosOuter = glm::vec4(NormalizeDirection(direction), glm::cos(light.OuterConeAngle));
        lightBlock.Spot[index].ColorCosInner = glm::vec4(light.GetRadiance(), glm::cos(light.InnerConeAngle));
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
