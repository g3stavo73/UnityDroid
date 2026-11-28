#include "unitydroid/version.hpp"

namespace unitydroid {
namespace {
constexpr char kVersionString[] = "0.1.0";
}

const char* VersionString() { return kVersionString; }

}  // namespace unitydroid
