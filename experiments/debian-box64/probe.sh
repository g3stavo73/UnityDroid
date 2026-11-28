#!/usr/bin/env bash
# Read-only probe of the facts that decide whether a Debian userspace plus Box64
# is worth attempting on this device. It changes nothing and needs no root.
#
#   experiments/debian-box64/probe.sh [--json]
#
# The output is the "environment" half of RESULTS.md. Nothing here proves that
# the Unity Editor runs; it only records what the device is.
set -uo pipefail

json=false
if [ "${1:-}" = "--json" ]; then json=true; fi

kernel="$(uname -r)"
machine="$(uname -m)"
android_release="$(getprop ro.build.version.release 2>/dev/null || echo unknown)"
android_sdk="$(getprop ro.build.version.sdk 2>/dev/null || echo unknown)"
abi="$(getprop ro.product.cpu.abi 2>/dev/null || echo unknown)"
abis="$(getprop ro.product.cpu.abilist 2>/dev/null || echo unknown)"
soc="$(getprop ro.soc.model 2>/dev/null || echo unknown)"
mem_kb="$(awk '/MemTotal/ {print $2}' /proc/meminfo 2>/dev/null || echo 0)"
cpu_flags="$(awk -F': ' '/^Features/ {print $2; exit}' /proc/cpuinfo 2>/dev/null || echo unknown)"
glibc="$(getconf GNU_LIBC_VERSION 2>/dev/null || echo bionic)"
box64="$(command -v box64 2>/dev/null || echo absent)"
proot="$(command -v proot 2>/dev/null || echo absent)"
rootfs="$( [ -d /data/data/com.termux/files/usr/var/lib/proot-distro/debian-arm64 ] && echo present || echo absent )"

if $json; then
  printf '{"kernel":"%s","machine":"%s","androidRelease":"%s","androidSdk":"%s","abi":"%s","abilist":"%s","soc":"%s","memTotalKb":%s,"cpuFlags":"%s","libc":"%s","box64":"%s","proot":"%s","debianRootfs":"%s"}\n' \
    "$kernel" "$machine" "$android_release" "$android_sdk" "$abi" "$abis" "$soc" "${mem_kb:-0}" "$cpu_flags" "$glibc" "$box64" "$proot" "$rootfs"
  exit 0
fi

printf 'Debian + Box64 feasibility probe\n'
printf '  kernel         %s\n' "$kernel"
printf '  machine        %s\n' "$machine"
printf '  Android        %s (SDK %s)\n' "$android_release" "$android_sdk"
printf '  ABI            %s\n' "$abi"
printf '  ABIs           %s\n' "$abis"
printf '  SoC            %s\n' "$soc"
printf '  memory         %s kB\n' "${mem_kb:-0}"
printf '  libc           %s\n' "$glibc"
printf '  cpu flags      %s\n' "$cpu_flags"
printf '  box64          %s\n' "$box64"
printf '  proot          %s\n' "$proot"
printf '  Debian rootfs  %s\n' "$rootfs"
printf '\nWhat this does not tell you: whether the Linux Unity Editor starts.\n'
printf 'Record the first failure verbatim in RESULTS.md; a missing symbol or a\n'
printf 'licensing prompt are different blockers with different answers.\n'
