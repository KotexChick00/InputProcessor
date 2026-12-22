#pragma once
#include <pch.h>

namespace CoreEngine
{
    class AnimatablePropertyRegistry;

    // The engine's animatable properties, registered when the AnimatablePropertyRegistry is created:
    // Transform.Position/Rotation/RotationEuler/Scale, DirectionalLight.Color/Intensity,
    // PointLight.Color/Intensity/Range, SpotLight.Color/Intensity/Range/InnerConeAngle/OuterConeAngle,
    // Material.Ambient/Diffuse/Specular/Shininess (PhongMaterialData) and Camera.FovY.
    class CORE_API BuiltInAnimatableProperties
    {
    public:
        static void Register(AnimatablePropertyRegistry& registry);
    };
}
