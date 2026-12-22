#include <juce_gui_basics/juce_gui_basics.h>

#include <iostream>

namespace
{
    // JUCE's default logger writes to the debugger on Windows
    // (OutputDebugString), so a failing check would print nothing in a
    // console or in CI. This one writes to standard output everywhere.
    struct ConsoleLogger : juce::Logger
    {
        void logMessage (const juce::String& message) override
        {
            std::cout << message << std::endl;
        }
    };
}

//==============================================================================
// Runs the juce::UnitTest tests in one category, or every category when no
// argument is given. A second argument picks one test by its name. ctest runs one category per test (see CMakeLists.txt).
// Exits non-zero when a check fails or when the category has no tests, so a
// misspelt category can't pass by running nothing.
//==============================================================================
int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juce;

    ConsoleLogger logger;
    juce::Logger::setCurrentLogger (&logger);

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);

    if (argc > 2)
    {
        // One test of a category, by name, so that a slow category's tests
        // can run side by side.
        juce::Array<juce::UnitTest*> named;
        for (auto* test : juce::UnitTest::getTestsInCategory (argv[1]))
            if (test->getName() == argv[2])
                named.add (test);
        runner.runTests (named);
    }
    else if (argc > 1)
        runner.runTestsInCategory (argv[1]);
    else
        runner.runAllTests();

    int failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    juce::Logger::setCurrentLogger (nullptr);

    if (runner.getNumResults() == 0)
    {
        std::cerr << "No tests in category " << (argc > 1 ? argv[1] : "(all)") << "\n";
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
