# Third-party code and assets

This file records what is included in the repository and under which licence.
It is deliberately short: the project is designed so that no Unity code, no Unity
player and no third-party engine code lives here.

## Current state

No third-party source code, binaries, fonts, images or model files are included.

Runtime dependencies are platform components used through documented interfaces,
not vendored code:

| Component | Provided by | Licence |
| --- | --- | --- |
| Android framework, NDK, bionic, libc++ | Android NDK / device firmware | Apache-2.0 and others (see NDK `NOTICE`) |
| OpenJDK / Gradle / Android Gradle Plugin | Build environment | GPL-2.0-with-classpath-exception, Apache-2.0 |
| Kotlin standard library, AndroidX, kotlinx-coroutines | Maven Central | Apache-2.0 |
| .NET runtime | Build/runtime environment | MIT |
| pytest | PyPI (test only) | MIT |

## Policy

1. No Unity binary, assembly or editor component may be added, in any form.
2. No game asset or extracted game data may be added.
3. Any new dependency needs a licence line in this file and a reason in the pull
   request.
4. Code studied from another project is cited in `docs/` and is not copied into
   the tree without an entry here and a note in the PR.
5. `docs/03-reference-portmaster-unity.md` records what was studied from the
   `portmaster-unity` project. No code from it has been reused.
