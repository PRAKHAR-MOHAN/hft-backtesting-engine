#pragma once

#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace bt::test {

struct TestCase {
    std::string name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) {
        registry().push_back(TestCase{name, fn});
    }
};

inline void fail(const char* expr, const char* file, int line, const std::string& extra = "") {
    std::ostringstream oss;
    oss << file << ":" << line << ": assertion failed: " << expr;
    if (!extra.empty()) {
        oss << " (" << extra << ")";
    }
    throw std::runtime_error(oss.str());
}

} // namespace bt::test

#define BT_CONCAT_INNER(a, b) a##b
#define BT_CONCAT(a, b) BT_CONCAT_INNER(a, b)

#define TEST_CASE(name) \
    static void BT_CONCAT(bt_test_fn_, __LINE__)(); \
    static ::bt::test::Registrar BT_CONCAT(bt_test_reg_, __LINE__)(name, &BT_CONCAT(bt_test_fn_, __LINE__)); \
    static void BT_CONCAT(bt_test_fn_, __LINE__)()

#define REQUIRE(cond) \
    do { \
        if (!(cond)) { \
            ::bt::test::fail(#cond, __FILE__, __LINE__); \
        } \
    } while (false)

#define REQUIRE_NEAR(actual, expected, tol) \
    do { \
        const double _a = static_cast<double>(actual); \
        const double _e = static_cast<double>(expected); \
        if (std::fabs(_a - _e) > static_cast<double>(tol)) { \
            std::ostringstream _oss; \
            _oss << "actual=" << _a << ", expected=" << _e << ", tol=" << (tol); \
            ::bt::test::fail(#actual " ~= " #expected, __FILE__, __LINE__, _oss.str()); \
        } \
    } while (false)
