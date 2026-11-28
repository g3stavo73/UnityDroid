#!/usr/bin/env bash
# Installs the Android SDK packages this project builds against.
#
# The runner image is not assumed to ship an SDK: sdkmanager is located, and if
# it is absent the official command-line tools are downloaded and pinned by
# checksum. Intended for CI, usable locally:
#
#   scripts/install-android-sdk.sh [package ...]
#
# SDK root: $ANDROID_SDK_ROOT, else $ANDROID_HOME, else $RUNNER_TEMP/android-sdk,
# else $HOME/android-sdk.
set -euo pipefail

CMDLINE_TOOLS_BUILD="11076708"
CMDLINE_TOOLS_SHA256="2d2d50857e4eb553af5a6dc3ad507a17adf43d115264b1afc116f95c92e5e258"
# Overridable for air-gapped or offline runs; the checksum is still enforced.
CMDLINE_TOOLS_URL="${ANDROID_CMDLINE_TOOLS_URL:-https://dl.google.com/android/repository/commandlinetools-linux-${CMDLINE_TOOLS_BUILD}_latest.zip}"

DEFAULT_PACKAGES=(
  "platform-tools"
  "platforms;android-35"
  "build-tools;35.0.0"
  "ndk;27.0.12077973"
  "cmake;3.22.1"
)

log() { printf '%s\n' "$*"; }
fail() { printf 'error: %s\n' "$*" >&2; exit 1; }

sdk_root="${ANDROID_SDK_ROOT:-${ANDROID_HOME:-${RUNNER_TEMP:-$HOME}/android-sdk}}"
packages=("$@")
if [ "${#packages[@]}" -eq 0 ]; then
  packages=("${DEFAULT_PACKAGES[@]}")
fi

mkdir -p "$sdk_root"

find_sdkmanager() {
  local candidate
  candidate="$(command -v sdkmanager 2>/dev/null || true)"
  if [ -n "$candidate" ] && [ -x "$candidate" ]; then
    printf '%s' "$candidate"
    return 0
  fi
  for candidate in \
    "$sdk_root/cmdline-tools/latest/bin/sdkmanager" \
    "$sdk_root"/cmdline-tools/*/bin/sdkmanager \
    /usr/local/lib/android/sdk/cmdline-tools/latest/bin/sdkmanager \
    /opt/android-sdk/cmdline-tools/latest/bin/sdkmanager; do
    if [ -f "$candidate" ] && [ -x "$candidate" ]; then
      printf '%s' "$candidate"
      return 0
    fi
  done
  return 1
}

install_cmdline_tools() {
  if ! command -v curl >/dev/null 2>&1; then
    fail "curl is required to download the Android command-line tools"
  fi
  if ! command -v unzip >/dev/null 2>&1; then
    fail "unzip is required to unpack the Android command-line tools"
  fi

  local archive="$sdk_root/.cmdline-tools.zip"
  local scratch="$sdk_root/.cmdline-tools-extract"
  log "No sdkmanager found; downloading command-line tools ${CMDLINE_TOOLS_BUILD} into $sdk_root"
  curl -fsSL --retry 3 --retry-delay 2 "$CMDLINE_TOOLS_URL" -o "$archive"

  local actual
  actual="$(sha256sum "$archive" | cut -d' ' -f1)"
  if [ "$actual" != "$CMDLINE_TOOLS_SHA256" ]; then
    rm -f "$archive"
    fail "command-line tools checksum mismatch: expected $CMDLINE_TOOLS_SHA256, got $actual"
  fi

  rm -rf "$scratch"
  mkdir -p "$scratch"
  unzip -q "$archive" -d "$scratch"
  mkdir -p "$sdk_root/cmdline-tools"
  rm -rf "$sdk_root/cmdline-tools/latest"
  mv "$scratch/cmdline-tools" "$sdk_root/cmdline-tools/latest"
  rm -rf "$scratch" "$archive"
}

sdkmanager_bin="$(find_sdkmanager || true)"
if [ -z "$sdkmanager_bin" ]; then
  install_cmdline_tools
  sdkmanager_bin="$sdk_root/cmdline-tools/latest/bin/sdkmanager"
fi
[ -x "$sdkmanager_bin" ] || fail "sdkmanager is not executable: $sdkmanager_bin"

export ANDROID_SDK_ROOT="$sdk_root"
export ANDROID_HOME="$sdk_root"

log "sdkmanager: $sdkmanager_bin"
log "SDK root:   $sdk_root"
"$sdkmanager_bin" --sdk_root="$sdk_root" --version

# `yes` exits with SIGPIPE once sdkmanager stops reading; that is not a failure.
( set +o pipefail; yes | "$sdkmanager_bin" --sdk_root="$sdk_root" --licenses >/dev/null 2>&1 ) || true

log "Installing: ${packages[*]}"
"$sdkmanager_bin" --sdk_root="$sdk_root" --install "${packages[@]}" </dev/null

log "Installed packages:"
"$sdkmanager_bin" --sdk_root="$sdk_root" --list_installed | sed 's/^/  /'

missing=()
for package in "${packages[@]}"; do
  case "$package" in
    platforms\;*) path="$sdk_root/platforms/${package#platforms;}" ;;
    build-tools\;*) path="$sdk_root/build-tools/${package#build-tools;}" ;;
    ndk\;*) path="$sdk_root/ndk/${package#ndk;}" ;;
    cmake\;*) path="$sdk_root/cmake/${package#cmake;}" ;;
    platform-tools) path="$sdk_root/platform-tools" ;;
    *) path="$sdk_root/${package//;//}" ;;
  esac
  [ -d "$path" ] || missing+=("$package ($path)")
done
if [ "${#missing[@]}" -gt 0 ]; then
  fail "packages reported installed but absent: ${missing[*]}"
fi

if [ -n "${GITHUB_ENV:-}" ]; then
  {
    echo "ANDROID_SDK_ROOT=$sdk_root"
    echo "ANDROID_HOME=$sdk_root"
  } >>"$GITHUB_ENV"
fi
if [ -n "${GITHUB_PATH:-}" ]; then
  {
    echo "$sdk_root/cmdline-tools/latest/bin"
    echo "$sdk_root/platform-tools"
  } >>"$GITHUB_PATH"
fi

log "Android SDK ready at $sdk_root"
