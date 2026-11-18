#pragma once
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/BaseRendererCommand.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <Systems/Renderer/Resource/BaseFrameBufferManager.hpp>
#include <ECS/ISystem.hpp>
#include <pch.h>

namespace CoreEngine
{
    // Renderer facade, also an ECS system. The Application owns it (it is not added to the SystemManager)
    // and calls OnUpdate after OnLoopClient, so it draws after the gameplay systems ran.
    // OnUpdate uploads the dirty MeshComponents and draws every enabled one with its own shader
    // (MeshComponent::GetShader), or a built-in default shader when the mesh has none.
    class CORE_API IRendererSystem : public ECS::ISystem
    {
    public:
        IRendererSystem()
            : ISystem(ECS::ESystemPriority::Low)
        {
        }
        virtual ~IRendererSystem() = default;

        virtual void Config(RendererConfiguration configuration) = 0;
        virtual BaseRendererCommand* GetRendererCommand() = 0;
        virtual BaseResourceManager* GetResourceManager() = 0;
        virtual BaseFrameBufferManager* GetFrameBufferManager() = 0;

        virtual void Free() = 0;

        virtual RendererConfiguration GetConfig() = 0;
    };
}
