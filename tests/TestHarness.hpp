#pragma once
// The test harness of test_core, test_animation and test_editor: CHECK counts and goes on, RunTests runs the tests of
// every file and reports.

#ifdef NDEBUG
    #undef NDEBUG
#endif

#include <exception>
#include <initializer_list>
#include <iostream>
#include <string_view>
#include <vector>

struct TestCase
{
    const char* Name;
    void (*Run)();
};

inline int sChecks = 0;
inline int sFailures = 0;

#define CHECK(expr)                                                                                                    \
    do                                                                                                                 \
    {                                                                                                                  \
        ++sChecks;                                                                                                     \
        if (!(expr))                                                                                                   \
        {                                                                                                              \
            ++sFailures;                                                                                               \
            std::cerr << "    FAILED: " #expr " (" << __FILE__ << ":" << __LINE__ << ")\n";                            \
        }                                                                                                              \
    } while (0)

#define CHECK_THROWS(ExceptionType, expr)                                                                              \
    do                                                                                                                 \
    {                                                                                                                  \
        bool thrown = false;                                                                                           \
        try                                                                                                            \
        {                                                                                                              \
            expr;                                                                                                      \
        }                                                                                                              \
        catch (const ExceptionType&)                                                                                   \
        {                                                                                                              \
            thrown = true;                                                                                             \
        }                                                                                                              \
        ++sChecks;                                                                                                     \
        if (!thrown)                                                                                                   \
        {                                                                                                              \
            ++sFailures;                                                                                               \
            std::cerr << "    FAILED: expected " #ExceptionType " from " #expr << " (" << __FILE__ << ":" << __LINE__  \
                      << ")\n";                                                                                        \
        }                                                                                                              \
    } while (0)

// Runs the tests whose name contains the first argument (all without one). 1 when a check failed or nothing matched.
inline int RunTests(std::initializer_list<std::vector<TestCase> (*)()> files, int argc, char** argv)
{
    const std::string_view filter = argc > 1 ? argv[1] : "";
    int ran = 0;
    for (const auto getTests : files)
    {
        for (const TestCase& test : getTests())
        {
            if (!filter.empty() && std::string_view(test.Name).find(filter) == std::string_view::npos)
            {
                continue;
            }

            const int failuresBefore = sFailures;
            std::cout << "[ RUN  ] " << test.Name << "\n";
            try
            {
                test.Run();
            }
            catch (const std::exception& e)
            {
                ++sFailures;
                std::cerr << "    FAILED: unexpected exception: " << e.what() << "\n";
            }
            std::cout << (sFailures == failuresBefore ? "[  OK  ] " : "[ FAIL ] ") << test.Name << "\n";
            ++ran;
        }
    }

    if (ran == 0)
    {
        std::cerr << "No test matches filter '" << filter << "'\n";
        return 1;
    }

    std::cout << "\n" << ran << " test(s), " << sChecks << " check(s), " << sFailures << " failure(s)\n";
    return sFailures == 0 ? 0 : 1;
}
