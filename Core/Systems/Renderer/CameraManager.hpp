#pragma once
#include <pch.h>
#include <ECS/ECSType.hpp>
#include <ECS/ComponentManager.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>

namespace CoreEngine
{
    // Keeps track of the CameraComponents and which one is the main camera (the one the renderer draws with).
    // The cameras themselves live in the ComponentManager; this only stores the main camera's entity.
    class CORE_API CameraManager
    {
    public:
        static CameraManager& GetInstance();

        CameraManager(const CameraManager&) = delete;
        CameraManager& operator=(const CameraManager&) = delete;

        // The entity must have a CameraComponent by the time the renderer draws, else the fallback is used.
        // ECS::INVALID_ENTITY_ID clears the choice.
        CORE_FORCE_INLINE void SetMainCamera(ECS::EntityID entityID) { mMainCameraID = entityID; }
        CORE_FORCE_INLINE ECS::EntityID GetMainCameraID() const { return mMainCameraID; }

        // The main camera's component when it exists and is enabled, else the first enabled CameraComponent,
        // else null (the renderer then draws with identity View/Projection).
        CameraComponent* GetMainCamera() const;

        // Every enabled camera.
        ECS::ComponentView<CameraComponent> GetCameras() const;

        // Forgets the main camera (Application::Shutdown, after the components are destroyed).
        CORE_FORCE_INLINE void Clear() { mMainCameraID = ECS::INVALID_ENTITY_ID; }

    private:
        CameraManager() = default;
        ~CameraManager() = default;

    private:
        ECS::EntityID mMainCameraID = ECS::INVALID_ENTITY_ID;
    };
}
