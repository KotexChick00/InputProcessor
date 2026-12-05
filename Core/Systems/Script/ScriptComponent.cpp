#include <Systems/Script/ScriptComponent.hpp>
#include <algorithm>

namespace CoreEngine
{
    ScriptComponent::~ScriptComponent()
    {
        DestroyScripts();
    }

    void ScriptComponent::RemoveScript(Script* script)
    {
        auto found = std::find_if(mScripts.begin(), mScripts.end(), [script](const Unique<Script>& owned) { return owned.get() == script; });
        if (script == nullptr || found == mScripts.end() || script->mDestroyed)
        {
            return;
        }

        script->mDestroyed = true;
        if (script->mCreated)
        {
            script->OnDestroy();
        }

        // While updating, the update loop still indexes mScripts: it erases the script when it is done.
        if (!mUpdating)
        {
            EraseDestroyedScripts();
        }
    }

    size_t ScriptComponent::GetScriptCount() const
    {
        return std::count_if(mScripts.begin(), mScripts.end(), [](const Unique<Script>& script) { return !script->mDestroyed; });
    }

    void ScriptComponent::FixedUpdateScripts(float fixedDeltaTime)
    {
        RunScripts(&Script::OnFixedUpdate, fixedDeltaTime);
    }

    void ScriptComponent::UpdateScripts(float deltaTime)
    {
        RunScripts(&Script::OnUpdate, deltaTime);
    }

    void ScriptComponent::RunScripts(void (Script::*callback)(float), float deltaTime)
    {
        mUpdating = true;

        // Index loop: a script may add scripts (appended, they start next frame) or remove some while updating.
        const size_t count = mScripts.size();
        for (size_t index = 0; index < count; ++index)
        {
            Script* script = mScripts[index].get();
            if (script->mDestroyed || !script->mEnabled)
            {
                continue;
            }

            if (!script->mCreated)
            {
                script->mCreated = true;
                script->OnCreate();
                if (script->mDestroyed || !script->mEnabled)
                {
                    continue;
                }
            }

            (script->*callback)(deltaTime);
        }

        mUpdating = false;
        EraseDestroyedScripts();
    }

    void ScriptComponent::DestroyScripts()
    {
        for (const Unique<Script>& script : mScripts)
        {
            if (script->mDestroyed)
            {
                continue;
            }

            script->mDestroyed = true;
            if (script->mCreated)
            {
                script->OnDestroy();
            }
        }
    }

    void ScriptComponent::EraseDestroyedScripts()
    {
        std::erase_if(mScripts, [](const Unique<Script>& script) { return script->mDestroyed; });
    }
}
