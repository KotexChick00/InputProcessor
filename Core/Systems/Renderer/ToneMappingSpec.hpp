#pragma once

namespace CoreEngine
{
    // How the lit colors, which have no upper limit, are brought into the [0, 1] a screen shows. Scene-wide
    // (LightManager::SetToneMapping), after the exposure of the camera (CameraComponent::SetExposure).
    enum class ToneMappingSpec
    {
        None,    // Cut at 1: everything brighter is the same white
        Reinhard // x / (1 + x) per channel: never reaches 1, so bright areas keep their details and their shadows
    };
}
