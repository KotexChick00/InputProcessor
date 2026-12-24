#pragma once
// What the files of this folder share.
#include "../TestHarness.hpp"
#include <Application/Application.hpp>
#include <Event/EventDispatcher.hpp>
#include <Input/Wx/WxKeyboardInput.hpp>
#include <Input/Wx/WxMouseInput.hpp>
#include <Logger/Logger.hpp>
#include <Memory/LinearAllocator.hpp>
#include <Memory/StackAllocator.hpp>
#include <Memory/PoolAllocator.hpp>
#include <Memory/MemoryManager.hpp>
#include <Memory/MemoryChunkManager.hpp>
#include <Time/Time.hpp>
#include <Scene/Node.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <Systems/Script/ScriptComponent.hpp>
#include <Systems/Script/ScriptSystem.hpp>
#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/Environment/BrdfLut.hpp>
#include <Systems/Renderer/Environment/IrradianceSH.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapLayoutChain.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/EquirectangularLayoutHandler.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/HorizontalCrossLayoutHandler.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/PointLightComponent.hpp>
#include <Systems/Renderer/ViewFrustum.hpp>
#include <Systems/Renderer/Shadow/ShadowCascades.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace CoreEngine;

inline bool NearlyEqual(float a, float b, float epsilon = 1e-4f)
{
    return std::fabs(a - b) <= epsilon;
}

// -----------------------------------------------------------------------------
// Scene nodes
// -----------------------------------------------------------------------------

inline bool Vec3Near(const glm::vec3& a, const glm::vec3& b, float epsilon = 1e-4f)
{
    return glm::length(a - b) <= epsilon;
}
