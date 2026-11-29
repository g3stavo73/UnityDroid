#!/usr/bin/env bash
# Runs every check this machine can run and names the checks it cannot.
set -uo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
failures=0
skipped=()

step() {
  local name="$1"
  shift
  echo
  echo "== $name"
  if "$@"; then
    echo "-- $name: pass"
  else
    echo "-- $name: FAIL"
    failures=$((failures + 1))
  fi
}

skip_if_missing() {
  local tool="$1" name="$2"
  if ! command -v "$tool" >/dev/null 2>&1; then
    skipped+=("$name (missing $tool)")
    return 1
  fi
  return 0
}

step "native core, tests and proof of concept" bash "$root/scripts/build-native.sh"

if skip_if_missing python3 "python tests"; then
  step "python linter" bash -c "cd '$root/automation' && python3 -m ruff check ."
  step "python validator suite" bash -c "cd '$root/automation' && python3 -m pytest -q"
fi

if skip_if_missing dotnet "managed self test"; then
  step "managed self test" dotnet run --project "$root/managed/tests/UnityDroid.Managed.SelfTest" -v quiet
fi

step "experiment probe (Debian + Box64)" bash -c "'$root/experiments/debian-box64/probe.sh' --json > /dev/null"

if skip_if_missing gradle "android build"; then
  step "android unit tests" bash -c "cd '$root' && gradle :app:testDebugUnitTest --console=plain"
  step "android build" bash -c "cd '$root' && gradle :app:assembleDebug --console=plain"
fi

echo
if [ "${#skipped[@]}" -gt 0 ]; then
  echo "SKIPPED (not run on this machine):"
  printf '  - %s\n' "${skipped[@]}"
fi
if [ "$failures" -ne 0 ]; then
  echo "$failures check(s) failed"
  exit 1
fi
echo "all runnable checks passed"
