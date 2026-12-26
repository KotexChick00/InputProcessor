#include "../CoreTests.hpp"
#include "../CoreTestHelpers.hpp"

using namespace CoreEngine;

// -----------------------------------------------------------------------------
// EventDispatcher
// -----------------------------------------------------------------------------

static void TestEventDispatcher()
{
    EventDispatcher dispatcher;

    // Notifying an event type nobody listens to is a no-op.
    dispatcher.Notify(MouseScrollEventContext(1.0, 2.0));

    std::vector<std::string> calls;
    dispatcher.AddEventListener<WindowResizeEventContext>([&](const WindowResizeEventContext& e) {
        calls.push_back("resize:" + std::to_string(e.GetWidth()) + "x" + std::to_string(e.GetHeight()));
        return false;
    });
    dispatcher.AddEventListener<WindowResizeEventContext>([&](const WindowResizeEventContext&) {
        calls.push_back("resize-second");
        return false;
    });

    dispatcher.Notify(WindowResizeEventContext(640, 480));
    CHECK(calls.size() == 2);
    CHECK(calls.size() == 2 && calls[0] == "resize:640x480");
    CHECK(calls.size() == 2 && calls[1] == "resize-second");

    // A listener returning true stops propagation to the following listeners.
    int keyFirst = 0, keySecond = 0;
    dispatcher.AddEventListener<KeyBoardKeyEventContext>([&](const KeyBoardKeyEventContext& e) {
        ++keyFirst;
        return e.GetKey() == KeyboardKey::Escape;
    });
    dispatcher.AddEventListener<KeyBoardKeyEventContext>([&](const KeyBoardKeyEventContext&) {
        ++keySecond;
        return false;
    });

    dispatcher.Notify(KeyBoardKeyEventContext(KeyboardKey::A, KeyboardKeyState::Pressed));
    CHECK(keyFirst == 1 && keySecond == 1);
    dispatcher.Notify(KeyBoardKeyEventContext(KeyboardKey::Escape, KeyboardKeyState::Pressed));
    CHECK(keyFirst == 2 && keySecond == 1);

    // Events of different types are routed independently.
    calls.clear();
    dispatcher.Notify(MouseButtonEventContext(MouseButton::ButtonLeft, MouseButtonState::Pressed));
    CHECK(calls.empty());
    CHECK(keyFirst == 2);
}

// -----------------------------------------------------------------------------
// Logger
// -----------------------------------------------------------------------------

struct LogRecord
{
    LogLevel Level;
    std::string Message;
};

class CaptureLogger : public ILoggerImplentation
{
public:
    explicit CaptureLogger(std::vector<LogRecord>* records)
        : mRecords(records)
    { }

    void Log(LogLevel level, std::string_view message, const std::source_location&) override
    {
        mRecords->push_back({level, std::string(message)});
    }

private:
    std::vector<LogRecord>* mRecords;
};

static void TestLogger()
{
    // Logging without an implementation must be a silent no-op.
    Logger::SetEngineImplementation(nullptr);
    Logger::SetClientImplementation(nullptr);
    IP_ENGINE_ERROR("nobody listens {}", 1);
    IP_CLIENT_ERROR("nobody listens {}", 2);

    std::vector<LogRecord> engineRecords;
    std::vector<LogRecord> clientRecords;
    Logger::SetEngineImplementation(new CaptureLogger(&engineRecords));
    Logger::SetClientImplementation(new CaptureLogger(&clientRecords));

    IP_ENGINE_WARN("value = {}, name = {}", 42, "core");
    IP_ENGINE_CRITICAL("fatal");
    IP_CLIENT_ERROR("client {}", 3.5);

    CHECK(engineRecords.size() == 2);
    CHECK(clientRecords.size() == 1);
    if (engineRecords.size() == 2)
    {
        CHECK(engineRecords[0].Level == LogLevel::Warning);
        CHECK(engineRecords[0].Message == "value = 42, name = core");
        CHECK(engineRecords[1].Level == LogLevel::Critical);
    }
    if (clientRecords.size() == 1)
    {
        CHECK(clientRecords[0].Level == LogLevel::Error);
        CHECK(clientRecords[0].Message == "client 3.5");
    }

    // TRACE/DEBUG are active in this build because NDEBUG is undefined.
    IP_ENGINE_TRACE("trace");
    IP_ENGINE_DEBUG("debug");
    CHECK(engineRecords.size() == 4);

    Logger::SetEngineImplementation(nullptr);
    Logger::SetClientImplementation(nullptr);
}

// -----------------------------------------------------------------------------
// Time
// -----------------------------------------------------------------------------

static void TestTime()
{
    Time* time = Time::GetInstance();
    CHECK(time == Time::GetInstance());

    time->SetTimeNow(12.5f);
    time->SetDeltaTime(0.016f);
    time->SetTimeScale(0.5f);
    CHECK(NearlyEqual(time->GetTimeNow(), 12.5f));
    CHECK(NearlyEqual(time->GetDeltaTime(), 0.016f));
    CHECK(NearlyEqual(time->GetTimeScale(), 0.5f));

    time->SetTimeScale(1.0f);

    // Fixed steps: FixedUpdate runs until the fixed time catches up; what is left is GetFixedRemainder. The delta
    // time of Update is the frame's real time, set by the Application: StepFixed leaves it alone.
    std::vector<float> steps;
    auto record = [&steps](float fixedDeltaTime) {
        steps.push_back(fixedDeltaTime);
    };
    time->SetFixedDeltaTime(0.02f);
    time->SetFixedTime(0.f);
    time->SetDeltaTime(0.05f);

    time->SetTimeNow(0.05f);
    CHECK(time->StepFixed(0.3333f, record) == 2);
    CHECK(steps.size() == 2 && NearlyEqual(steps[0], 0.02f) && NearlyEqual(steps[1], 0.02f));
    CHECK(NearlyEqual(time->GetFixedTime(), 0.04f, 1e-5f));
    CHECK(NearlyEqual(time->GetFixedRemainder(), 0.01f, 1e-5f));
    CHECK(NearlyEqual(time->GetDeltaTime(), 0.05f, 1e-5f));

    // The remainder carries over to the next frame.
    time->SetTimeNow(0.065f);
    CHECK(time->StepFixed(0.3333f, record) == 1);
    CHECK(NearlyEqual(time->GetFixedRemainder(), 0.005f, 1e-5f));

    // A frame shorter than the step: no FixedUpdate, the remainder grows.
    time->SetTimeNow(0.07f);
    CHECK(time->StepFixed(0.3333f, record) == 0);
    CHECK(NearlyEqual(time->GetFixedRemainder(), 0.01f, 1e-5f));

    // A long stall catches up at most maxFrameDeltaTime (16 steps), not the whole second (50 steps).
    time->SetTimeNow(1.07f);
    CHECK(time->StepFixed(0.3333f, record) == 16);
    CHECK(time->GetFixedRemainder() >= 0.f && time->GetFixedRemainder() < 0.02f);
    CHECK(NearlyEqual(time->GetDeltaTime(), 0.05f, 1e-5f));

    time->SetTimeNow(0.f);
    time->SetFixedTime(0.f);
    time->SetDeltaTime(0.f);
    time->SetFixedRemainder(0.f);
}

// A listener added while its event is dispatched hears the next one, not this one.
static void TestEventListenerAddedDuringNotify()
{
    EventDispatcher dispatcher;
    std::vector<std::string> calls;
    bool added = false;
    dispatcher.AddEventListener<MouseScrollEventContext>([&](const MouseScrollEventContext&) {
        calls.emplace_back("first");
        if (!added)
        {
            added = true;
            // Enough of them that the listener list has to grow.
            for (int i = 0; i < 8; ++i)
            {
                dispatcher.AddEventListener<MouseScrollEventContext>([&](const MouseScrollEventContext&) {
                    calls.emplace_back("late");
                    return false;
                });
            }
        }
        return false;
    });

    dispatcher.Notify(MouseScrollEventContext(0.0, 1.0));
    CHECK((calls == std::vector<std::string>{"first"}));
    calls.clear();
    dispatcher.Notify(MouseScrollEventContext(0.0, 1.0));
    CHECK(calls.size() == 9 && calls.front() == "first" && calls.back() == "late");
}

// Fixed steps right at the step and at the catch-up limit (times that floats hold exactly).
static void TestTimeStepBoundaries()
{
    Time* time = Time::GetInstance();
    float stepped = 0.f;
    const auto add = [&stepped](float fixedDeltaTime) {
        stepped += fixedDeltaTime;
    };
    time->SetFixedDeltaTime(0.25f);
    time->SetFixedTime(0.f);

    time->SetTimeNow(0.25f); // Exactly one step
    CHECK(time->StepFixed(1.f, add) == 1 && time->GetFixedRemainder() == 0.f && stepped == 0.25f);
    CHECK(time->StepFixed(1.f, add) == 0 && time->GetFixedRemainder() == 0.f);

    // 10 s stalled: only the last second is caught up, and the fixed time reaches now.
    time->SetTimeNow(10.25f);
    CHECK(time->StepFixed(1.f, add) == 4);
    CHECK(time->GetFixedTime() == 10.25f && time->GetFixedRemainder() == 0.f);

    time->SetTimeNow(10.375f);
    CHECK(time->StepFixed(1.f, add) == 0 && time->GetFixedRemainder() == 0.125f);
    time->SetTimeNow(10.5f); // The two halves make one step
    CHECK(time->StepFixed(1.f, add) == 1 && time->GetFixedRemainder() == 0.f);

    time->SetTimeNow(11.5f); // Exactly the limit: nothing is dropped
    CHECK(time->StepFixed(1.f, add) == 4 && time->GetFixedTime() == 11.5f);
    CHECK(stepped == 2.5f);

    time->SetFixedDeltaTime(0.02f);
    time->SetTimeNow(0.f);
    time->SetFixedTime(0.f);
    time->SetFixedRemainder(0.f);
}

std::vector<TestCase> GetServiceTests()
{
    return {
        {"EventDispatcher", TestEventDispatcher},
        {"Logger", TestLogger},
        {"Time", TestTime},
        {"EventListenerAddedDuringNotify", TestEventListenerAddedDuringNotify},
        {"TimeStepBoundaries", TestTimeStepBoundaries},
    };
}
