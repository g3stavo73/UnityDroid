# Third-party code and assets

This file records what is included in the repository and under which licence. It
is deliberately short, because the project is designed so that no Unity code, no
Unity player and no third-party engine code lives here.

## Current inventory

**No third-party source code, binaries, fonts, images or model files are
included.** Everything in this repository is covered by the project's Apache-2.0
licence.

Dependencies are platform components used through documented interfaces, not
vendored code:

| Component | Provided by | Licence |
| --- | --- | --- |
| Android framework, NDK, bionic, libc++ | Android NDK and device firmware | Apache-2.0 and others; see the NDK `NOTICE` |
| OpenJDK, Gradle, Android Gradle Plugin | Build environment | GPL-2.0 with classpath exception, Apache-2.0 |
| Kotlin standard library, AndroidX, kotlinx-coroutines | Maven Central | Apache-2.0 |
| .NET runtime | Build environment | MIT |
| pytest, Ruff | PyPI, tests and CI only | MIT |

## Policy

1. No Unity binary, assembly or editor component may be added, in any form.
2. No game asset or extracted game data may be added.
3. No vendored dependency without a row in the inventory, its licence text where
   required, and a reason in the pull request.
4. Code studied from another project is cited in `docs/` and is not copied into
   the tree without an inventory entry and a note in the pull request.
5. A dependency that is only used by tests or CI must say so in the table.

## Unity notice

Unity, the Unity logo, the Unity Editor, the Unity Player, IL2CPP and related
components are the property of Unity Technologies. This project does not
redistribute them and does not grant any rights to them. Nothing in this
repository should be read as a licence to use Unity software outside the terms
the user has agreed to with Unity.

## Process for adding a dependency

1. State what the dependency provides and why the standard library or an existing
   dependency cannot.
2. Add a row to the inventory with the licence.
3. If the licence is not permissive, stop and open an issue instead of merging.
4. Confirm CI still passes on a clean checkout with no pre-installed packages.
5. Note the dependency in the pull request and, if it is architectural, in an ADR.

`docs/03-reference-portmaster-unity.md` records the design study of the
`portmaster-unity` project. No code from it has been reused; if that changes, it
must appear in the inventory above.
