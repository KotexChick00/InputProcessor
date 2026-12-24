#pragma once
#include <pch.h>

namespace CoreEngine
{
    // Scene-wide settings of the lighting from the scene's skybox on the PBR materials, held by the LightManager
    // (LightManager::SetEnvironmentSettings) and read by the RendererSystem every frame.
    struct CORE_API EnvironmentSettings
    {
        bool Enabled = true;   // Off, or without a skybox: the PBR materials get the scene's ambient instead
        float Intensity = 1.f; // Factor on the sky's light, >= 0
    };
}
