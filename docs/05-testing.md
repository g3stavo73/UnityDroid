# Testing strategy

A claim that is not tested is not a claim. This document lists what runs where,
what each layer proves, and which gaps are known.

## Test layers

| Layer | Command | Environment | Proves | Gate |
| --- | --- | --- | --- | --- |
| Native core | `bash scripts/build-native.sh` | Any C++17 compiler | Lifecycle legality, backend policy, overlay determinism, session accounting | CI, pre-commit |
| Host driver | `build/native/unitydroid-poc --vulkan --gles3` | Same | The full Android callback sequence completes with zero rejected transitions | CI |
| Python tooling | `cd automation && python3 -m pytest` | Python 3.11+ | Project validation, GUID integrity, assessment rules, scene parsing, artifact inspection, reports, exit codes | CI |
| Kotlin unit tests | `gradle :app:testDebugUnitTest` | JDK 17, SDK 35 | Import path policy, import budget and the on-device project summary, without a device | CI |
| Managed model | `dotnet run --project managed/tests/UnityDroid.Managed.SelfTest` | .NET 8 | Version parsing, `.meta` parsing, index and duplicate detection | CI |
| Android compile | `gradle :app:assembleDebug` | JDK 17, SDK 35, NDK 27 | The Kotlin, JNI and CMake build produces an ARM64 APK | CI |
| SDK bootstrap | `scripts/install-android-sdk.sh` | Any Linux host, or CI | Locates `sdkmanager`, otherwise downloads pinned command-line tools; installs and verifies every package | CI, local |
| Device contract | `gradle :app:connectedDebugAndroidTest` | ARM64 device or emulator | JNI resolution, real surface sizes, lifecycle through the platform | Device lab |

`bash scripts/test-all.sh` runs every layer this machine supports and prints the
rest by name. A silent skip is how a project convinces itself it is tested.

Current counts: **69** native tests, **88** Python tests, **38** Kotlin unit tests. Counts are exact and are
updated in the same change that adds or removes a test.

## Coverage map

Each invariant and contract rule has an owning test. If you change one side,
change the other.

| Rule | Source | Test |
| --- | --- | --- |
| I1 missing metadata is an error | `automation/unitydroid_automation/project.py` | `test_missing_meta_points_at_the_asset` |
| I2 duplicate GUIDs are errors and name both owners | `automation/unitydroid_automation/project.py` | `test_duplicate_guid_names_the_other_owner` |
| I2 malformed and absent GUIDs are distinct codes | `automation/unitydroid_automation/project.py` | `test_invalid_and_missing_guids_are_separate_codes` |
| I4 ignored names need no metadata | `automation/unitydroid_automation/project.py` | `test_ignored_asset_names_need_no_meta` |
| I5 built-in GUIDs are not unresolved references | `automation/unitydroid_automation/project.py` | `test_builtin_guids_are_not_reported_as_unresolved` |
| Deterministic scan output | `automation/unitydroid_automation/project.py` | `test_scan_is_deterministic` |
| Lifecycle happy path | `native/src/lifecycle.cpp` | `lifecycle_happy_path` |
| Illegal transitions are rejected and state is unchanged | `native/src/lifecycle.cpp` | `lifecycle_rejects_events_out_of_order` |
| Duplicate Android callbacks are tolerated | `native/src/lifecycle.cpp` | `lifecycle_tolerates_duplicate_android_callbacks` |
| Surface loss returns to `configured` and allows recreation | `native/src/lifecycle.cpp` | `lifecycle_surface_loss_returns_to_configured` |
| `Stop` is terminal | `native/src/lifecycle.cpp` | `lifecycle_stop_is_terminal` |
| Backend policy prefers Vulkan, falls back to GLES3, then none | `native/src/renderer.cpp` | `renderer_prefers_vulkan_when_available`, `renderer_falls_back_to_gles3` |
| Overlay projection maps corners to clip space | `native/src/overlay.cpp` | `overlay_projection_maps_corners_to_clip_space` |
| Overlay output is deterministic and content-sensitive | `native/src/overlay.cpp` | `overlay_checksum_is_deterministic_and_content_sensitive` |
| Frames advance only while running; inactive ticks are counted | `native/src/session.cpp` | `session_runs_the_android_lifecycle` |
| A missing graphics backend fails loudly with a reason | `native/src/session.cpp` | `session_fails_without_graphics_backend` |
| Frames are produced by a thread the loop owns, not the caller | `native/src/render_loop.cpp` | `render_loop_renders_on_a_dedicated_thread` |
| Suspend stops frames and resume continues them | `native/src/render_loop.cpp` | `render_loop_suspend_stops_frames_and_resume_continues` |
| Device loss is recovered and counted | `native/src/render_loop.cpp` | `render_loop_recovers_from_device_loss` |
| A failed recovery or a fatal error stops the loop and keeps the reason | `native/src/render_loop.cpp` | `render_loop_reports_a_failed_recovery`, `render_loop_stops_on_a_fatal_error` |
| One renderer per session, no double attach, no leak on failure | `native/src/render_host.cpp` | `render_host_starts_one_loop_per_session`, `render_host_refuses_a_second_attach`, `render_host_reports_a_failed_attach` |
| Render diagnostics reach the status view | `native/src/render_host.cpp` | `render_host_reports_diagnostics` |
| The GLES device refuses to pretend on non-Android hosts | `native/src/gles_device.cpp` | `gles_device_reports_that_it_is_android_only` |
| The byte budget is enforced before a buffer is written | `app/src/main/java/dev/unitydroid/project/TreeImporter.kt` | `TreeImporterTest` |
| Two names that sanitise together never overwrite each other | `app/src/main/java/dev/unitydroid/project/TreeImporter.kt` | `two_names_that_sanitise_to_the_same_name_are_refused` |
| A provider failure mid-file leaves no partial file | `app/src/main/java/dev/unitydroid/project/TreeImporter.kt` | `a_provider_failure_mid_file_leaves_nothing_behind` |
| Metadata survives byte for byte | `app/src/main/java/dev/unitydroid/project/TreeImporter.kt` | `metadata_is_copied_byte_for_byte_and_digest_verified` |
| Unknown scene fields can be retained verbatim | `automation/unitydroid_automation/scene.py` | `test_unknown_fields_are_retained_when_raw_is_requested` |
| Session reports are byte-identical for identical runs | `native/src/session.cpp` | `session_output_is_deterministic` |
| A claim without evidence is downgraded | `automation/unitydroid_automation/compat.py` | `test_claim_without_evidence_is_downgraded` |
| An assessment never upgrades a level | `automation/unitydroid_automation/compat.py` | `test_assessment_never_upgrades_a_level` |
| Shipped records load and match their file names | `compat/records/` | `test_repository_records_load`, `test_record_file_name_matches_unity_line` |
| Every evidence path in a record exists | `compat/records/` | `test_evidence_paths_exist` |
| A broken project is capped at `partial` | `automation/unitydroid_automation/compat.py` | `test_broken_metadata_caps_the_assessment` |
| CLI exit codes distinguish errors from unreadable input | `automation/unitydroid_automation/cli.py` | `test_cli_writes_reports_and_fails_on_errors`, `test_cli_reports_unreadable_project` |
| Handles are never reused and stale handles resolve to nothing | `native/src/session_registry.cpp` | `registry_never_reuses_handles`, `registry_destroy_is_single_shot` |
| A call that races with destroy cannot touch a freed session | `native/src/session_registry.cpp` | `registry_acquire_extends_lifetime_past_destroy`, `registry_concurrent_acquire_and_destroy` |
| Resume before the surface exists is deferred, never lost | `native/src/session.cpp` | `hardening_resume_before_surface_is_deferred_then_applied` |
| Surface loss while running stops frames and recovery resumes | `native/src/session.cpp` | `hardening_surface_loss_stops_frames_and_recovery_resumes` |
| A rejected call changes no session data | `native/src/session.cpp` | `hardening_rejected_reconfigure_changes_nothing`, `hardening_rejected_surface_events_change_nothing` |
| Non-finite input is refused at the boundary | `native/src/session.cpp`, `native/jni/unitydroid_jni.cpp` | `hardening_non_finite_configuration_is_refused`, `hardening_tick_rejects_bad_clocks`, `hardening_input_validation_rejects_garbage` |
| An APK is reported as arm64-ready only with an ARM64 player library | `automation/unitydroid_automation/artifacts.py`, `test_artifacts.py` | `test_apk_with_arm64_player_is_ready`, `test_apk_with_arm64_abi_but_no_player_library_is_not_ready` |
| Scene hierarchy, components and dangling references are read from Unity YAML | `automation/unitydroid_automation/scene.py`, `test_scene.py` | `test_hierarchy_components_and_positions`, `test_dangling_reference_is_reported` |
| A GUID reference is external, a bare file id is local | `automation/unitydroid_automation/scene.py` | `test_external_references_are_not_local_dangling_references`, `test_local_reference_without_guid_is_still_checked` |
| Prefab instances and stripped objects are not broken references | `automation/unitydroid_automation/scene.py` | `test_prefab_instances_and_stripped_objects_do_not_report_dangling` |
| A UTF-8 BOM does not make a project unreadable | `automation/unitydroid_automation/scene.py`, `project.py` | `test_utf8_bom_is_tolerated` |
| A script reference must resolve to C# source | `automation/unitydroid_automation/project.py` | `test_script_reference_to_a_material_is_a_type_error`, `test_script_reference_to_csharp_resolves` |
| A scene guid is reported once, on the scene | `automation/unitydroid_automation/project.py` | `test_missing_script_is_reported_once_on_the_scene` |
| A binary scene is reported, not guessed at | `automation/unitydroid_automation/project.py` | `test_binary_scene_is_reported_as_unreadable` |
| The device reports the same integrity counts as the validator | `app/src/main/java/dev/unitydroid/project/ProjectSummary.kt` | `ProjectSummaryTest` |
| Provider names cannot escape the import root | `app/src/main/java/dev/unitydroid/project/ProjectPathPolicy.kt` | `ProjectPathPolicyTest.path_separators_cannot_survive_sanitising`, `containment_rejects_siblings_and_parents` |
| An oversized import fails instead of filling the device | `app/src/main/java/dev/unitydroid/project/ProjectPathPolicy.kt` | `ImportBudgetTest.too_many_entries_is_refused`, `too_much_data_is_refused` |

## Determinism as a test tool

The overlay renderer has no GPU dependency, so its output is reproducible:

- the same lifecycle and input produce the same checksum on every machine;
- input changes the image; a different surface size changes it; clearing does not;
- the checksum is included in the session JSON report;
- the instrumented test asserts that two identical runs agree on the device too.

A fixed golden checksum is deliberately not asserted across ABIs: pixel rounding
may differ between x86 and ARM64, and a flaky device test is worse than no device
test. What matters is that the same run on the same platform is stable.

## Device testing rules

1. A test that needs a device is never reported as passing on a host.
2. Every runtime claim in `compat/records/` names the test and the device.
3. Sustained runs, not bursts: thermal throttling invalidates a 30-second
   benchmark. Record at least ten minutes with battery level and thermals.
4. A rejected lifecycle transition is a failure even if the app looks fine,
   because it means the contract and the platform disagree.
5. Vulkan and OpenGL ES 3 are separate runs. A device that advertises Vulkan and
   fails to create a context is a result worth recording.

## Continuous integration

| Job | What it does |
| --- | --- |
| `native` | Builds, runs the 32 tests and the driver on both backend policies; uploads both reports |
| `python` | Lints with Ruff, runs the 46 tests, and asserts that scanning the broken fixture exits `1` |
| `managed` | Builds with warnings as errors and runs the self test |
| `android` | Installs SDK 35, NDK 27 and CMake 3.22, then assembles the debug APK and uploads it |
| `repository-guard` | Fails if a Unity binary, packaged build or generated directory is tracked |

The Android job proves compilation, not behaviour. Behaviour needs the device
lab; an emulator that shares the host's CPU and memory characteristics cannot
substitute for it.

## Known gaps

- No test covers Unity serialisation round-trips, because no serialiser exists.
- No test covers audio, input latency or frame pacing on hardware.
- The 4 MB reference-scan limit is not exercised by a fixture; it is a defensive
  bound and would need a large binary asset.
- There are no Kotlin unit tests because the Kotlin layer owns no logic beyond
  forwarding. When it gains logic (gesture interpretation, for example), it gains
  tests.
- The instrumented suite has never been executed in this environment.

## Adding a test

1. Put the test beside its siblings in `native/tests/` or `automation/tests/`.
2. Use real files and real code paths. Do not mock the module under test.
3. If the test protects an invariant, add a row to the coverage map above.
4. Update the counts in this file, `docs/README.md`, `docs/00-feasibility.md` and
   `docs/roadmap.md`.
5. If the test cannot run locally, add it to the table with its gate so nobody
   mistakes it for a host test.
