#include "CoreTests.hpp"
#include "CoreTestHelpers.hpp"

using namespace CoreEngine;

// Records the callbacks of a script in a shared log.
class RecordingScript : public Script
{
public:
    RecordingScript(std::string name, std::vector<std::string>* log)
        : mName(std::move(name))
        , mLog(log)
    { }

    int Updates = 0;
    std::function<void(RecordingScript&)> OnUpdateAction;

protected:
    void OnCreate() override { mLog->push_back(mName + " create"); }
    void OnFixedUpdate(float) override { mLog->push_back(mName + " fixed"); }
    void OnUpdate(float) override
    {
        ++Updates;
        mLog->push_back(mName + " update");
        if (OnUpdateAction)
        {
            OnUpdateAction(*this);
        }
    }
    void OnDestroy() override { mLog->push_back(mName + " destroy"); }

private:
    std::string mName;
    std::vector<std::string>* mLog;
};

class OtherScript : public Script
{ };

static void TestScripts()
{
    std::vector<std::string> log;
    ScriptSystem system;

    ECS::Actor actor = ECS::CreateActor();
    RecordingScript* first = ScriptComponent::AddTo<RecordingScript>(actor, "A", &log);
    RecordingScript* second = ScriptComponent::AddTo<RecordingScript>(actor, "B", &log);
    ScriptComponent* scripts = actor.GetComponent<ScriptComponent>();
    CHECK(scripts != nullptr && scripts->GetScriptCount() == 2);
    CHECK(first->GetActor() == actor && scripts->GetScript<RecordingScript>() == first);
    CHECK(scripts->GetScript<OtherScript>() == nullptr);
    CHECK(log.empty()); // OnCreate waits for the first update

    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"A create", "A update", "B create", "B update"}));

    // A disabled script is skipped; a disabled ScriptComponent pauses all of its scripts.
    log.clear();
    second->SetEnabled(false);
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"A update"}));
    second->SetEnabled(true);
    scripts->SetEnabled(false);
    system.OnUpdate(0.1f);
    CHECK(first->Updates == 2 && second->Updates == 1);
    scripts->SetEnabled(true);

    // Removing a script while updating: it stops at once and is deleted after the update.
    // A script added while updating starts on the next frame.
    log.clear();
    first->OnUpdateAction = [scripts, &log](RecordingScript& self) {
        self.OnUpdateAction = nullptr;
        scripts->RemoveScript(&self);
        scripts->AddScript<RecordingScript>("C", &log);
    };
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"A update", "A destroy", "B update"}));
    CHECK(scripts->GetScriptCount() == 2);
    log.clear();
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"B update", "C create", "C update"}));

    // A script that never ran gets no OnDestroy.
    ECS::Actor idle = ECS::CreateActor();
    ScriptComponent::AddTo<RecordingScript>(idle, "Idle", &log);
    log.clear();
    ECS::DestroyActor(idle);
    CHECK(log.empty());

    // Destroying the actor destroys its scripts.
    ECS::DestroyActor(actor);
    CHECK((log == std::vector<std::string>{"B destroy", "C destroy"}));

    // FixedUpdate runs before Update; OnCreate runs once, on whichever comes first.
    ECS::Actor fixed = ECS::CreateActor();
    ScriptComponent::AddTo<RecordingScript>(fixed, "E", &log);
    log.clear();
    system.OnFixedUpdate(0.02f);
    system.OnFixedUpdate(0.02f);
    system.OnUpdate(0.01f);
    CHECK((log == std::vector<std::string>{"E create", "E fixed", "E fixed", "E update"}));
    ECS::DestroyActor(fixed);

    // The system's OnDestroy (ECS::Shutdown) runs OnDestroy once, while the components still exist.
    ECS::Actor last = ECS::CreateActor();
    ScriptComponent::AddTo<RecordingScript>(last, "D", &log);
    system.OnUpdate(0.1f);
    log.clear();
    system.OnDestroy();
    CHECK((log == std::vector<std::string>{"D destroy"}));
    ECS::Shutdown();
    CHECK((log == std::vector<std::string>{"D destroy"}));
}

// Two systems recording their updates and destruction in a shared log.
template <int TId>
class RecordingSystem : public ECS::ISystem
{
public:
    explicit RecordingSystem(std::vector<std::string>* log)
        : mLog(log)
    { }

    void OnFixedUpdate(float) override { mLog->push_back("fixed " + std::to_string(TId)); }
    void OnUpdate(float) override { mLog->push_back("update " + std::to_string(TId)); }
    void OnDestroy() override { mLog->push_back("destroy " + std::to_string(TId)); }

private:
    std::vector<std::string>* mLog;
};

static void TestSystemManagerLifecycle()
{
    ECS::SystemManager& systems = ECS::SystemManager::GetInstance();
    std::vector<std::string> log;

    // Init builds the order: 1 depends on 0, so 0 runs first; Shutdown destroys the dependents first.
    systems.AddSystem<RecordingSystem<1>>(&log);
    systems.AddSystem<RecordingSystem<0>>(&log);
    systems.AddDependency<RecordingSystem<1>, RecordingSystem<0>>();
    CHECK(systems.Init() && !systems.HasDependencyCycle());
    systems.FixedUpdate(0.02f);
    systems.Update(0.1f);
    CHECK((log == std::vector<std::string>{"fixed 0", "fixed 1", "update 0", "update 1"}));

    // A disabled system gets neither.
    log.clear();
    systems.GetSystem<RecordingSystem<0>>()->SetEnabled(false);
    systems.FixedUpdate(0.02f);
    systems.Update(0.1f);
    CHECK((log == std::vector<std::string>{"fixed 1", "update 1"}));
    log.clear();
    systems.Shutdown();
    CHECK((log == std::vector<std::string>{"destroy 1", "destroy 0"}));
    CHECK(systems.GetSystemCount() == 0);

    // A dependency cycle makes Init fail; Shutdown still destroys the systems stuck in it.
    log.clear();
    systems.AddSystem<RecordingSystem<0>>(&log);
    systems.AddSystem<RecordingSystem<1>>(&log);
    systems.AddDependency<RecordingSystem<0>, RecordingSystem<1>>();
    systems.AddDependency<RecordingSystem<1>, RecordingSystem<0>>();
    CHECK(!systems.Init() && systems.HasDependencyCycle());
    systems.FixedUpdate(0.02f);
    systems.Update(0.1f);
    CHECK(log.empty());
    systems.Shutdown();
    CHECK(log.size() == 2 && systems.GetSystemCount() == 0);
}

std::vector<TestCase> GetScriptTests()
{
    return {
        {"Scripts", TestScripts},
        {"SystemManagerLifecycle", TestSystemManagerLifecycle},
    };
}
