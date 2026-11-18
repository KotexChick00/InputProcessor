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

    static glm::vec3 GetRadiance(const LightComponent& light)
    {
        return glm::vec3(light.Color.Red, light.Color.Green, light.Color.Blue) * light.Intensity;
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
        SetDefaultLight(LightComponent::MakeDirectional(ColorRGBA(1.f, 1.f, 1.f), .8f), glm::vec3(-.2f, -1.f, -.3f));
        for (bool& logged : mOverflowLogged)
        {
            logged = false;
        }
    }

    void LightManager::SetDefaultLight(const LightComponent& light, const glm::vec3& direction, const glm::vec3& position)
    {
        mDefaultLight = light;
        mDefaultLightDirection = direction;
        mDefaultLightPosition = position;
    }

    ECS::ComponentView<LightComponent> LightManager::GetLights() const
    {
        return ECS::ComponentManager::GetInstance().GetEnabledComponents<LightComponent>();
    }

    void LightManager::BuildLightBlock(LightBlockData& lightBlock)
    {
        lightBlock.Ambient = glm::vec4(mAmbient.Red, mAmbient.Green, mAmbient.Blue, 1.f);
        lightBlock.Counts = glm::ivec4(0);

        ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
        for (const LightComponent& light : GetLights())
        {
            // Without (an enabled) TransformComponent: at the origin, shining down -Z.
            const TransformComponent* transform = components.GetComponentByEntityID<TransformComponent>(light.GetOwner());
            if (transform != nullptr && transform->IsEnabled())
            {
                AddLight(lightBlock, light, transform->GetWorldPosition(), transform->GetForward());
            }
            else
            {
                AddLight(lightBlock, light, glm::vec3(0.f), glm::vec3(0.f, 0.f, -1.f));
            }
        }

        const bool hasLights = lightBlock.Counts.x + lightBlock.Counts.y + lightBlock.Counts.z > 0;
        if (!hasLights && mUseDefaultLight)
        {
            AddLight(lightBlock, mDefaultLight, mDefaultLightPosition, mDefaultLightDirection);
        }
    }

    void LightManager::AddLight(LightBlockData& lightBlock, const LightComponent& light, const glm::vec3& position, const glm::vec3& direction)
    {
        const glm::vec3 radiance = GetRadiance(light);
        const size_t typeIndex = static_cast<size_t>(light.Type);
        int* count = nullptr;
        int maxCount = 0;
        switch (light.Type)
        {
        case LightType::Directional:
            count = &lightBlock.Counts.x;
            maxCount = MAX_DIRECTIONAL_LIGHTS;
            break;
        case LightType::Point:
            count = &lightBlock.Counts.y;
            maxCount = MAX_POINT_LIGHTS;
            break;
        case LightType::Spot:
            count = &lightBlock.Counts.z;
            maxCount = MAX_SPOT_LIGHTS;
            break;
        default:
            return;
        }

        if (*count >= maxCount)
        {
            if (!mOverflowLogged[typeIndex])
            {
                IP_ENGINE_WARN("LightManager: more than {} lights of type {}, the extra ones are ignored", maxCount, typeIndex);
                mOverflowLogged[typeIndex] = true;
            }
            return;
        }

        const int index = (*count)++;
        switch (light.Type)
        {
        case LightType::Directional:
            lightBlock.Directional[index].Direction = glm::vec4(NormalizeDirection(direction), 0.f);
            lightBlock.Directional[index].Color = glm::vec4(radiance, 1.f);
            break;
        case LightType::Point:
            lightBlock.Point[index].PositionRange = glm::vec4(position, light.Range);
            lightBlock.Point[index].Color = glm::vec4(radiance, 1.f);
            break;
        case LightType::Spot:
            lightBlock.Spot[index].PositionRange = glm::vec4(position, light.Range);
            lightBlock.Spot[index].DirectionCosOuter = glm::vec4(NormalizeDirection(direction), glm::cos(light.OuterConeAngle));
            lightBlock.Spot[index].ColorCosInner = glm::vec4(radiance, glm::cos(light.InnerConeAngle));
            break;
        default:
            break;
        }
    }
}
