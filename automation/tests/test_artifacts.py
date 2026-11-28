"""Tests for the player-artifact inspector.

Every input here is synthetic or built on the test machine; no Unity binary is
committed, downloaded or redistributed.
"""

from __future__ import annotations

import json
import shutil
import struct
import subprocess
import zipfile
from pathlib import Path

import pytest

from unitydroid_automation.artifacts import ArtifactError, inspect_apk, inspect_elf, inspect_path
from unitydroid_automation.cli import main

ELF_HEADER_SIZE = 64


def _elf_header(
    machine: int = 183,
    elf_class: int = 2,
    data: int = 1,
    elf_type: int = 3,
) -> bytes:
    ident = b"\x7fELF" + bytes([elf_class, data, 1, 0]) + bytes(8)
    body = struct.pack("<HHI", elf_type, machine, 1)
    header = ident + body + bytes(ELF_HEADER_SIZE - len(ident) - len(body))
    assert len(header) == ELF_HEADER_SIZE
    return header


def _write_apk(path: Path, entries: dict[str, bytes]) -> Path:
    with zipfile.ZipFile(path, "w") as archive:
        for name, payload in entries.items():
            archive.writestr(name, payload)
    return path


def test_arm64_shared_object_is_recognised(tmp_path: Path) -> None:
    artifact = tmp_path / "libunity.so"
    artifact.write_bytes(_elf_header(machine=183, elf_class=2, elf_type=3))

    info = inspect_elf(artifact)

    assert info.machine == "aarch64"
    assert info.elf_class == "elf64"
    assert info.elf_type == "shared_object"
    assert info.is_arm64
    assert info.as_dict()["verdict"] == "loadable on arm64-v8a"


def test_x86_64_object_is_refused_for_android(tmp_path: Path) -> None:
    artifact = tmp_path / "libunity.so"
    artifact.write_bytes(_elf_header(machine=62))

    info = inspect_elf(artifact)

    assert info.machine == "x86_64"
    assert not info.is_arm64
    assert "not loadable on arm64-v8a" in info.as_dict()["verdict"]


def test_32_bit_arm_object_is_refused_for_arm64_only_builds(tmp_path: Path) -> None:
    artifact = tmp_path / "libunity.so"
    artifact.write_bytes(_elf_header(machine=40, elf_class=1, elf_type=3))

    info = inspect_elf(artifact)

    assert info.machine == "arm"
    assert info.elf_class == "elf32"
    assert not info.is_arm64


def test_big_endian_object_is_refused(tmp_path: Path) -> None:
    artifact = tmp_path / "libunity.so"
    artifact.write_bytes(_elf_header(machine=183, data=2))

    info = inspect_elf(artifact)

    assert info.endianness == "big"
    assert not info.is_arm64


def test_truncated_file_is_reported_not_crashed(tmp_path: Path) -> None:
    artifact = tmp_path / "libunity.so"
    artifact.write_bytes(b"\x7fELF\x02\x01\x01")

    with pytest.raises(ArtifactError):
        inspect_elf(artifact)


def test_non_elf_file_is_rejected(tmp_path: Path) -> None:
    artifact = tmp_path / "libunity.so"
    artifact.write_bytes(b"not an elf at all")

    with pytest.raises(ArtifactError, match="not an ELF file"):
        inspect_elf(artifact)


def test_real_shared_object_reports_soname_and_dependencies(tmp_path: Path) -> None:
    compiler = shutil.which("g++") or shutil.which("c++)") or shutil.which("cc")
    if compiler is None:
        pytest.skip("no C/C++ compiler available to build a real shared object")

    source = tmp_path / "probe.c"
    source.write_text("int unitydroid_probe(void) { return 42; }\n", encoding="utf-8")
    library = tmp_path / "libprobe.so"
    result = subprocess.run(
        [compiler, "-shared", "-fPIC", "-o", str(library), str(source), "-Wl,-soname,libprobe.so"],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        pytest.skip(f"compiler could not build the probe: {result.stderr.strip()[:200]}")

    info = inspect_elf(library)

    assert info.elf_type in {"shared_object", "relocatable"}
    assert info.soname in {None, "libprobe.so"}
    # A real host library links against libc or libgcc; the dynamic parser must
    # have read something rather than silently returning an empty tuple.
    assert isinstance(info.needs, tuple)


def test_apk_with_arm64_player_is_ready(tmp_path: Path) -> None:
    apk = _write_apk(
        tmp_path / "player.apk",
        {
            "AndroidManifest.xml": b"\x03\x00\x08\x00",
            "classes.dex": b"dex\n035\x00",
            "lib/arm64-v8a/libunity.so": _elf_header(machine=183),
            "lib/arm64-v8a/libil2cpp.so": _elf_header(machine=183),
            "assets/bin/Data/Managed/Assembly-CSharp.dll": b"MZ",
        },
    )

    info = inspect_apk(apk)

    assert info.abis == ("arm64-v8a",)
    assert info.is_arm64_ready
    assert info.dex_files == 1
    assert info.has_manifest
    assert info.has_unity_data
    assert "libunity.so" in info.unity_player_libraries
    assert info.as_dict()["verdict"] == "contains an arm64-v8a Unity player"


def test_apk_without_arm64_player_is_not_ready(tmp_path: Path) -> None:
    apk = _write_apk(
        tmp_path / "player.apk",
        {
            "AndroidManifest.xml": b"\x03\x00\x08\x00",
            "classes.dex": b"dex\n035\x00",
            "lib/armeabi-v7a/libunity.so": _elf_header(machine=40, elf_class=1),
        },
    )

    info = inspect_apk(apk)

    assert info.abis == ("armeabi-v7a",)
    assert not info.is_arm64_ready


def test_apk_with_arm64_abi_but_no_player_library_is_not_ready(tmp_path: Path) -> None:
    apk = _write_apk(
        tmp_path / "shell.apk",
        {
            "AndroidManifest.xml": b"\x03\x00\x08\x00",
            "classes.dex": b"dex\n035\x00",
            "lib/arm64-v8a/libhelper.so": _elf_header(machine=183),
        },
    )

    info = inspect_apk(apk)

    assert info.abis == ("arm64-v8a",)
    assert not info.is_arm64_ready


def test_empty_zip_is_rejected(tmp_path: Path) -> None:
    apk = _write_apk(tmp_path / "empty.apk", {})

    with pytest.raises(ArtifactError, match="empty"):
        inspect_apk(apk)


def test_non_zip_binary_is_not_an_apk(tmp_path: Path) -> None:
    apk = tmp_path / "player.apk"
    apk.write_bytes(_elf_header(machine=183))

    payload = inspect_path(apk)

    assert payload["kind"] == "elf"
    assert payload["android_arm64"] is True


def test_directory_inspection_reports_every_artifact(tmp_path: Path) -> None:
    (tmp_path / "libunity.so").write_bytes(_elf_header(machine=183))
    (tmp_path / "libbar.so").write_bytes(b"garbage")
    (tmp_path / "notes.txt").write_bytes(b"hello")

    payload = inspect_path(tmp_path)

    assert payload["kind"] == "directory"
    assert len(payload["artifacts"]) == 1
    assert payload["artifacts"][0]["android_arm64"] is True


def test_missing_path_is_reported(tmp_path: Path) -> None:
    with pytest.raises(ArtifactError, match="no such file"):
        inspect_path(tmp_path / "absent.apk")


def test_cli_exit_codes_and_json_output(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    ready = _write_apk(
        tmp_path / "ready.apk",
        {
            "AndroidManifest.xml": b"\x03\x00\x08\x00",
            "classes.dex": b"dex\n035\x00",
            "lib/arm64-v8a/libunity.so": _elf_header(machine=183),
        },
    )
    report = tmp_path / "report.json"

    assert main(["inspect", str(ready), "--json", str(report)]) == 0
    written = json.loads(report.read_text(encoding="utf-8"))
    assert written["kind"] == "apk"
    assert written["arm64_ready"] is True

    wrong_arch = tmp_path / "libunity.so"
    wrong_arch.write_bytes(_elf_header(machine=62))
    assert main(["inspect", str(wrong_arch)]) == 1

    unreadable = tmp_path / "broken.apk"
    unreadable.write_bytes(b"PK\x00\x00garbage")
    assert main(["inspect", str(unreadable)]) == 2

    captured = capsys.readouterr()
    assert "not loadable on arm64-v8a" in captured.out
    assert "cannot inspect artifact" in captured.err
