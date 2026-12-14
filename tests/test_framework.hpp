#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace xrtest {

using TestFn = void (*)();

struct TestCase {
    std::string_view m_svSuite;
    std::string_view m_svName;
    TestFn m_fnFn;
};

struct Failure {
    std::string m_strMessage;
    const char* m_pchFile;
    int m_iLine;
};

inline std::vector<TestCase>& Registry()
{
    static std::vector<TestCase> vecRegistry;
    return vecRegistry;
}

struct Registrar {
    Registrar(std::string_view svSuite, std::string_view svName, TestFn fnFn) { Registry().push_back({svSuite, svName, fnFn}); }
};

}

#define XR_TEST(suite, name)                                                                          \
    static void suite##_##name##_impl();                                                              \
    static const ::xrtest::Registrar suite##_##name##_registrar{#suite, #name, &suite##_##name##_impl}; \
    static void suite##_##name##_impl()

#define XR_CHECK(expr)                                                  \
    do {                                                                \
        if (!(expr)) {                                                  \
            throw ::xrtest::Failure{"XR_CHECK(" #expr ")", __FILE__, __LINE__}; \
        }                                                               \
    } while (false)

#define XR_CHECK_NEAR(actual, expected, tolerance)                                                       \
    do {                                                                                                 \
        const double dXr_a = static_cast<double>(actual);                                                \
        const double dXr_e = static_cast<double>(expected);                                              \
        if (!(dXr_a - dXr_e <= (tolerance) && dXr_e - dXr_a <= (tolerance))) {                           \
            throw ::xrtest::Failure{"XR_CHECK_NEAR(" #actual ", " #expected ") got " + std::to_string(dXr_a), \
                                    __FILE__, __LINE__};                                                 \
        }                                                                                                \
    } while (false)
