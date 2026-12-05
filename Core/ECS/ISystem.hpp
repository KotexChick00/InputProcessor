#pragma once
#include <pch.h>
#include <ECS/ECSType.hpp>
#include <string>

namespace CoreEngine
{
    namespace ECS
    {
        class SystemManager;

        // Base of every system. Systems are created and run by the SystemManager.
        class CORE_API ISystem
        {
        public:
            explicit ISystem(ESystemPriority priority = ESystemPriority::Medium)
                : mPriority(priority)
            {
            }
            virtual ~ISystem() = default;

            virtual void OnCreate() { }
            // Every frame the Application runs OnFixedUpdate zero or more times with the fixed step
            // (ApplicationConfiguration::FixedDeltaTime) until it catches up with the real time, then OnUpdate
            // once with the frame's real time (Time::GetDeltaTime()).
            virtual void OnFixedUpdate(float fixedDeltaTime) = 0;
            virtual void OnUpdate(float deltaTime) = 0;
            virtual void OnDestroy() { }

            CORE_FORCE_INLINE ESystemPriority GetPriority() const { return mPriority; }
            CORE_FORCE_INLINE SystemTypeID GetTypeID() const { return mTypeID; }
            CORE_FORCE_INLINE const std::string& GetName() const { return mName; }
            CORE_FORCE_INLINE bool IsEnabled() const { return mEnabled; }
            CORE_FORCE_INLINE void SetEnabled(bool enabled) { mEnabled = enabled; }

        private:
            friend class SystemManager;

            ESystemPriority mPriority = ESystemPriority::Medium;
            SystemTypeID mTypeID = 0;
            size_t mRegistrationIndex = 0;
            std::string mName;
            bool mEnabled = true;
        };
    }
}
