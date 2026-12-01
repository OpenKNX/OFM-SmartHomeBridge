// Minimal test harness: no dependency, one translation unit per test file.
#pragma once
#include <cstdio>
#include <cstring>
#include <functional>
#include <vector>

namespace mini
{
    struct Case
    {
        const char* name;
        std::function<void()> fn;
    };
    inline std::vector<Case>& cases()
    {
        static std::vector<Case> c;
        return c;
    }
    inline int& failures()
    {
        static int f = 0;
        return f;
    }
    struct Register
    {
        Register(const char* n, std::function<void()> f) { cases().push_back({n, f}); }
    };
    inline int run()
    {
        int failedCases = 0;
        for (auto& c : cases())
        {
            const int before = failures();
            c.fn();
            const bool ok = failures() == before;
            if (!ok) failedCases++;
            printf("%s  %s\n", ok ? "PASS" : "FAIL", c.name);
        }
        printf("\n%zu tests, %d failed\n", cases().size(), failedCases);
        return failedCases ? 1 : 0;
    }
} // namespace mini

#define MINI_CAT2(a, b) a##b
#define MINI_CAT(a, b) MINI_CAT2(a, b)
#define TEST(name)                                                    \
    static void name();                                               \
    static mini::Register MINI_CAT(reg_, name)(#name, name);          \
    static void name()

#define CHECK(cond)                                                                  \
    do                                                                               \
    {                                                                                \
        if (!(cond))                                                                 \
        {                                                                            \
            printf("    %s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond);      \
            mini::failures()++;                                                      \
        }                                                                            \
    } while (0)

#define CHECK_EQ(a, b)                                                                                  \
    do                                                                                                  \
    {                                                                                                   \
        auto _a = (a);                                                                                  \
        auto _b = (b);                                                                                  \
        if (!(_a == _b))                                                                                \
        {                                                                                               \
            printf("    %s:%d: CHECK_EQ(%s, %s) failed: %lld != %lld\n", __FILE__, __LINE__, #a, #b,  \
                   (long long)_a, (long long)_b);                                                       \
            mini::failures()++;                                                                         \
        }                                                                                               \
    } while (0)
