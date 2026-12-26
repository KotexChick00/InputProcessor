#include "../CoreTests.hpp"
#include "../CoreTestHelpers.hpp"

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

// A RecordingScript that runs an action in its OnCreate.
class CreatingScript : public RecordingScript
{
public:
    CreatingScript(std::string name, std::vector<std::string>* log, std::function<void(Script&)> action)
        : RecordingScript(std::move(name), log)
        , mAction(std::move(action))
    { }

protected:
    void OnCreate() override
    {
        RecordingScript::OnCreate();
        mAction(*this);
    }

private:
    std::function<void(Script&)> mAction;
};

// Scripts removed or disabled by another script, or by their own OnCreate.
static void TestScriptRemovalAndDisableEdges()
{
    std::vector<std::string> log;
    ScriptSystem system;
    const ECS::Actor actor = ECS::CreateActor();
    RecordingScript* first = ScriptComponent::AddTo<RecordingScript>(actor, "A", &log);
    ScriptComponent::AddTo<RecordingScript>(actor, "B", &log);
    RecordingScript* last = ScriptComponent::AddTo<RecordingScript>(actor, "C", &log);
    ScriptComponent* scripts = actor.GetComponent<ScriptComponent>();

    // A later script removed before it ever ran gets no callback at all.
    first->OnUpdateAction = [scripts, last](RecordingScript& self) {
        self.OnUpdateAction = nullptr;
        scripts->RemoveScript(last);
        scripts->RemoveScript(last); // Twice: nothing more
    };
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"A create", "A update", "B create", "B update"}));
    CHECK(scripts->GetScriptCount() == 2);

    // Another actor's component leaves a script it doesn't hold alone.
    ECS::Actor other = ECS::CreateActor();
    CreatingScript* sleeper = ScriptComponent::AddTo<CreatingScript>(other, "S", &log, [](Script& self) {
        self.SetEnabled(false);
    });
    other.GetComponent<ScriptComponent>()->RemoveScript(first);
    CHECK(scripts->GetScriptCount() == 2 && other.GetComponent<ScriptComponent>()->GetScriptCount() == 1);
    scripts->SetEnabled(false);

    // Disabled by its own OnCreate: no update that frame, and no second OnCreate once enabled.
    log.clear();
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"S create"}));
    sleeper->SetEnabled(true);
    log.clear();
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"S update"}));
    ECS::DestroyActor(other);

    // Removed by its own OnCreate: destroyed, never updated.
    ECS::Actor brief = ECS::CreateActor();
    log.clear();
    ScriptComponent::AddTo<CreatingScript>(brief, "R", &log, [&brief](Script& self) {
        brief.GetComponent<ScriptComponent>()->RemoveScript(&self);
    });
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"R create", "R destroy"}));
    CHECK(brief.GetComponent<ScriptComponent>()->GetScriptCount() == 0);
    ECS::Shutdown();
}

// A script added while updating starts on the next frame, also on a new actor that got the id of one destroyed in the
// same update (a projectile destroys its target and spawns debris).
static void TestScriptSpawnedOnReusedId()
{
    ECS::Shutdown(); // No other id waits to be used again
    std::vector<std::string> log;
    ScriptSystem system;
    const ECS::Actor killer = ECS::CreateActor();
    ECS::Actor victim = ECS::CreateActor();
    RecordingScript* hunter = ScriptComponent::AddTo<RecordingScript>(killer, "Killer", &log);
    ScriptComponent::AddTo<RecordingScript>(victim, "Victim", &log);
    system.OnUpdate(0.1f);

    const ECS::EntityID victimID = victim.GetID();
    ECS::Actor spawned;
    hunter->OnUpdateAction = [&](RecordingScript& self) {
        self.OnUpdateAction = nullptr;
        ECS::DestroyActor(victim);
        spawned = ECS::CreateActor();
        ScriptComponent::AddTo<RecordingScript>(spawned, "Spawned", &log);
    };
    log.clear();
    system.OnUpdate(0.1f);
    CHECK(spawned.GetID() == victimID);
    CHECK((log == std::vector<std::string>{"Killer update", "Victim destroy"}));

    log.clear();
    system.OnUpdate(0.1f);
    CHECK((log == std::vector<std::string>{"Killer update", "Spawned create", "Spawned update"}));
    ECS::Shutdown();
}

// A system with a priority, which may act while it updates.
template <int TId>
class PrioritySystem : public ECS::ISystem
{
public:
    PrioritySystem(std::vector<std::string>* log, ECS::ESystemPriority priority)
        : ISystem(priority)
        , mLog(log)
    { }

    std::function<void()> Action;

    void OnFixedUpdate(float) override { }
    void OnUpdate(float) override
    {
        mLog->push_back("update " + std::to_string(TId));
        if (Action)
        {
            Action();
        }
    }
    void OnDestroy() override { mLog->push_back("destroy " + std::to_string(TId)); }

private:
    std::vector<std::string>* mLog;
};

// Order without and with dependencies, dependencies kept across removal, and removal during an update.
static void TestSystemOrderAndRemoval()
{
    ECS::SystemManager& systems = ECS::SystemManager::GetInstance();
    systems.Shutdown();
    std::vector<std::string> log;
    auto* low = systems.AddSystem<PrioritySystem<0>>(&log, ECS::ESystemPriority::Low);
    auto* medium = systems.AddSystem<PrioritySystem<1>>(&log, ECS::ESystemPriority::Medium);
    systems.AddSystem<PrioritySystem<2>>(&log, ECS::ESystemPriority::High);
    systems.AddSystem<PrioritySystem<3>>(&log, ECS::ESystemPriority::Medium);
    CHECK(systems.AddSystem<PrioritySystem<0>>(&log, ECS::ESystemPriority::High) == low);
    CHECK(systems.GetSystemCount() == 4);

    // By priority, equal ones by registration.
    systems.Update(0.1f);
    CHECK((log == std::vector<std::string>{"update 2", "update 1", "update 3", "update 0"}));

    // A dependency wins over the priority. One on itself or on a system that isn't added changes nothing.
    systems.AddDependency<PrioritySystem<2>, PrioritySystem<0>>();
    systems.AddDependency<PrioritySystem<3>, PrioritySystem<3>>();
    systems.AddDependency<PrioritySystem<1>, PrioritySystem<4>>();
    CHECK(systems.Init());
    log.clear();
    systems.Update(0.1f);
    CHECK((log == std::vector<std::string>{"update 1", "update 3", "update 0", "update 2"}));

    // Without the dependency the dependent runs by its priority; added again, it waits for it again.
    systems.RemoveSystem<PrioritySystem<0>>();
    log.clear();
    systems.Update(0.1f);
    CHECK((log == std::vector<std::string>{"update 2", "update 1", "update 3"}));
    systems.AddSystem<PrioritySystem<0>>(&log, ECS::ESystemPriority::Low);
    log.clear();
    systems.Update(0.1f);
    CHECK((log == std::vector<std::string>{"update 1", "update 3", "update 0", "update 2"}));

    // A system removed by an earlier one doesn't run in that update.
    medium->Action = [&systems] {
        systems.RemoveSystem<PrioritySystem<3>>();
    };
    log.clear();
    systems.Update(0.1f);
    CHECK((log == std::vector<std::string>{"update 1", "destroy 3", "update 0", "update 2"}));
    systems.Shutdown();
}

std::vector<TestCase> GetScriptTests()
{
    return {
        {"Scripts", TestScripts},
        {"SystemManagerLifecycle", TestSystemManagerLifecycle},
        {"ScriptRemovalAndDisableEdges", TestScriptRemovalAndDisableEdges},
        {"ScriptSpawnedOnReusedId", TestScriptSpawnedOnReusedId},
        {"SystemOrderAndRemoval", TestSystemOrderAndRemoval},
    };
}
