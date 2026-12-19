// Usage: ophan_tests [--fast | --acceptance | --all] [name-substring]
#include <chrono>
#include <cstring>
#include <string>

#include "test.hpp"

int main(int argc, char** argv) {
    bool runFast = true, runAcc = false;
    std::string filter;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--fast")) { runFast = true; runAcc = false; }
        else if (!std::strcmp(argv[i], "--acceptance")) { runFast = false; runAcc = true; }
        else if (!std::strcmp(argv[i], "--all")) { runFast = true; runAcc = true; }
        else filter = argv[i];
    }
    int run = 0, failedTests = 0;
    for (const auto& t : ophantest::registry()) {
        if (t.acceptance ? !runAcc : !runFast) continue;
        if (!filter.empty() && std::string(t.name).find(filter) == std::string::npos) continue;
        int before = ophantest::failures();
        auto t0 = std::chrono::steady_clock::now();
        std::printf("[ RUN  ] %s\n", t.name);
        std::fflush(stdout);
        t.fn();
        double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        bool ok = ophantest::failures() == before;
        std::printf("[ %s ] %s (%.2f s)\n", ok ? " OK " : "FAIL", t.name, s);
        ++run;
        if (!ok) ++failedTests;
    }
    std::printf("\n%d tests, %d failed\n", run, failedTests);
    return failedTests == 0 && run > 0 ? 0 : 1;
}
