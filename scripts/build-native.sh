#!/usr/bin/env bash
# Builds the portable runtime core, the host proof-of-concept and the unit tests.
# Android builds use native/CMakeLists.txt instead; this script only needs a
# C++17 compiler, so it runs in CI and on a developer machine without the NDK.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
native="$root/native"
build="$root/build/native"
cxx="${CXX:-g++}"
flags=(-std=c++17 -O2 -Wall -Wextra -Wpedantic -I"$native/include")

mkdir -p "$build"

compile() {
  local source="$1" output="$2"
  "$cxx" "${flags[@]}" -c "$source" -o "$output"
}

sources=("$native"/src/*.cpp)
objects=()
for source in "${sources[@]}"; do
  object="$build/$(basename "${source%.cpp}").o"
  compile "$source" "$object"
  objects+=("$object")
done

tests=("$native"/tests/*.cpp)
test_objects=()
for source in "${tests[@]}"; do
  object="$build/test_$(basename "${source%.cpp}").o"
  compile "$source" "$object"
  test_objects+=("$object")
done

"$cxx" "${flags[@]}" "${objects[@]}" "$native/poc/main.cpp" -o "$build/unitydroid-poc"
"$cxx" "${flags[@]}" "${objects[@]}" "${test_objects[@]}" -o "$build/unitydroid-tests"

echo "built: $build/unitydroid-poc $build/unitydroid-tests"
"$build/unitydroid-tests"
