#pragma once
// Tiny self-contained test harness (no external dependencies).
#include <cmath>
#include <cstdio>
#include <vector>

namespace ophantest {

struct TestCase {
    const char* name;
    void (*fn)();
    bool acceptance;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}
inline int& failures() {
    static int f = 0;
    return f;
}

struct Registrar {
    Registrar(const char* n, void (*f)(), bool acc) { registry().push_back({n, f, acc}); }
};

}  // namespace ophantest

#define OPHAN_CAT2(a, b) a##b
#define OPHAN_CAT(a, b) OPHAN_CAT2(a, b)
#define OPHAN_TEST_IMPL(name, acc)                                                     \
    static void name();                                                                \
    static ophantest::Registrar OPHAN_CAT(reg_, name)(#name, &name, acc);              \
    static void name()
#define TEST(name) OPHAN_TEST_IMPL(name, false)
#define ACCEPTANCE(name) OPHAN_TEST_IMPL(name, true)

#define CHECK(cond)                                                                     \
    do {                                                                                \
        if (!(cond)) {                                                                  \
            std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
            ++ophantest::failures();                                                    \
        }                                                                               \
    } while (0)

#define CHECK_NEAR(a, b, tol)                                                                          \
    do {                                                                                               \
        double va_ = (a), vb_ = (b), vt_ = (tol);                                                      \
        if (!(std::fabs(va_ - vb_) <= vt_)) {                                                          \
            std::printf("    FAIL %s:%d: %s = %.6g, expected %.6g +- %.3g\n", __FILE__, __LINE__, #a, va_, \
                        vb_, vt_);                                                                     \
            ++ophantest::failures();                                                                   \
        }                                                                                              \
    } while (0)
