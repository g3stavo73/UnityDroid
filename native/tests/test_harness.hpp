#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace testing {

struct TestCase {
  const char* name;
  void (*function)();
};

inline std::vector<TestCase>& Registry() {
  static std::vector<TestCase> registry;
  return registry;
}

inline int& Failures() {
  static int failures = 0;
  return failures;
}

inline const char*& CurrentTest() {
  static const char* current = "";
  return current;
}

struct Registrar {
  Registrar(const char* name, void (*function)()) { Registry().push_back(TestCase{name, function}); }
};

inline void ReportFailure(const char* file, int line, const std::string& message) {
  ++Failures();
  std::fprintf(stderr, "  %s:%d: %s\n", file, line, message.c_str());
}

}  // namespace testing

#define TEST(name)                                                     \
  void name();                                                         \
  static ::testing::Registrar registrar_##name(#name, &name);          \
  void name()

#define CHECK(condition)                                                              \
  do {                                                                                \
    if (!(condition)) ::testing::ReportFailure(__FILE__, __LINE__, "CHECK(" #condition ")"); \
  } while (false)

#define CHECK_EQ(actual, expected)                                                           \
  do {                                                                                       \
    const auto actual_value = (actual);                                                      \
    const auto expected_value = (expected);                                                  \
    if (!(actual_value == expected_value)) {                                                 \
      ::testing::ReportFailure(__FILE__, __LINE__,                                           \
                               std::string("CHECK_EQ(" #actual ", " #expected ")"));         \
    }                                                                                        \
  } while (false)

#define CHECK_NEAR(actual, expected, epsilon)                                              \
  do {                                                                                     \
    const double actual_value = static_cast<double>(actual);                                \
    const double expected_value = static_cast<double>(expected);                            \
    if (!(std::abs(actual_value - expected_value) <= (epsilon))) {                           \
      ::testing::ReportFailure(__FILE__, __LINE__,                                          \
                               std::string("CHECK_NEAR(" #actual ", " #expected ")"));       \
    }                                                                                      \
  } while (false)
