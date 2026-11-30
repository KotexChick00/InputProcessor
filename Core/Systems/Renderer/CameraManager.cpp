#include <Systems/Renderer/CameraManager.hpp>

namespace CoreEngine
{
    CameraManager& CameraManager::GetInstance()
    {
        static CameraManager sInstance;
        return sInstance;
    }

    CameraComponent* CameraManager::GetMainCamera() const
    {
        ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
        if (mMainCameraID != ECS::INVALID_ENTITY_ID)
        {
            CameraComponent* camera = components.GetComponentByEntityID<CameraComponent>(mMainCameraID);
            if (camera != nullptr && camera->IsEnabled())
            {
                return camera;
            }
        }

        ECS::ComponentView<CameraComponent> cameras = components.GetEnabledComponents<CameraComponent>();
        ECS::ComponentView<CameraComponent>::Iterator first = cameras.begin();
        return first != cameras.end() ? &*first : nullptr;
    }

    ECS::ComponentView<CameraComponent> CameraManager::GetCameras() const
    {
        return ECS::ComponentManager::GetInstance().GetEnabledComponents<CameraComponent>();
    }
}
