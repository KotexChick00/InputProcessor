#pragma once
#include <pch.h>

namespace CoreEngine
{
    // How the shadow maps are filtered: the ISoftShadowStrategy the platform creates (IRendererPlatform::CreateSoftShadowStrategy).
    enum class SoftShadowSpec
    {
        Hard, // One comparison per pixel: sharp, aliased edges
        PCF   // Percentage-closer filtering (as in LearnOpenGL): the average of several comparisons around the pixel
    };

    // Scene-wide shadow settings, held by the LightManager (LightManager::SetShadowSettings) and read by the
    // RendererSystem every frame, so they can change at runtime. Only the lights with CastShadows get a shadow.
    struct CORE_API ShadowSettings
    {
        bool Enabled = true;
        SoftShadowSpec SoftShadow = SoftShadowSpec::PCF;
        int PcfKernelRadius = 1;          // PCF of the directional/spot shadows: (2r + 1)^2 samples, 0..3
        float PointPcfDiskRadius = 0.01f; // PCF of the point shadows: radius (about radians) of the 20 samples around the direction
        unsigned int AtlasSize = 4096;    // Directional/spot shadow atlas of up to 4 maps (2x2): 1024, 2048, 4096 or 8192. It grows for more lights, each map stays AtlasSize / 2
        unsigned int PointMapSize = 1024; // Each face of a point shadow cubemap: 256, 512, 1024 or 2048
        float DirectionalDistance = 1000.f; // Farthest view depth (meters) with directional shadows
        int CascadeCount = 4;               // Shadow maps of each directional light, 1..MAX_SHADOW_CASCADES
        float CascadeSplitLambda = .75f;    // Partition of the view among them, 0 (uniform) .. 1 (logarithmic)
    };
}
