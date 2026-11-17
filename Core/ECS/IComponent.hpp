#pragma once
#include <pch.h>
#include <ECS/ECSType.hpp>

namespace CoreEngine
{
    namespace ECS
    {
        template <typename T>
        class ComponentContainer;

        // Base of every component. The owner is set when the component is added to an entity.
        // A component starts enabled; a disabled one stays attached to its entity but is skipped
        // by ComponentManager::GetEnabledComponents<T>().
        class CORE_API IComponent
        {
        public:
            virtual ~IComponent() = default;

            CORE_FORCE_INLINE EntityID GetOwner() const { return mOwner; }
            CORE_FORCE_INLINE bool IsEnabled() const { return mEnabled; }

            // Calls OnEnable/OnDisable only when the state actually changes.
            void SetEnabled(bool enabled)
            {
                if (mEnabled == enabled)
                {
                    return;
                }

                mEnabled = enabled;
                if (enabled)
                {
                    OnEnable();
                }
                else
                {
                    OnDisable();
                }
            }

            CORE_FORCE_INLINE void Enable() { SetEnabled(true); }
            CORE_FORCE_INLINE void Disable() { SetEnabled(false); }

        protected:
            virtual void OnEnable() { }
            virtual void OnDisable() { }

        private:
            template <typename T>
            friend class ComponentContainer;

            EntityID mOwner = INVALID_ENTITY_ID;
            bool mEnabled = true;
        };
    }
}
