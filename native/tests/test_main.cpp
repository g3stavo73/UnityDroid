#include <cstdio>

#include "test_harness.hpp"

int main() {
  int failed_tests = 0;
  for (const testing::TestCase& test : testing::Registry()) {
    testing::CurrentTest() = test.name;
    const int before = testing::Failures();
    test.function();
    const int failures = testing::Failures() - before;
    std::printf("%s %s\n", failures == 0 ? "PASS" : "FAIL", test.name);
    if (failures != 0) ++failed_tests;
  }
  std::printf("\n%zu tests, %d failed, %d assertions failed\n", testing::Registry().size(),
              failed_tests, testing::Failures());
  return failed_tests == 0 ? 0 : 1;
}
