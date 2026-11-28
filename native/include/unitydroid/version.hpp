#pragma once

namespace unitydroid {

inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 1;
inline constexpr int kVersionPatch = 0;

// Identifies the native ABI that the Kotlin layer links against. Bump it when
// the signature or the semantics of a JNI entry point change.
inline constexpr int kBridgeApiVersion = 2;

const char* VersionString();

}  // namespace unitydroid
