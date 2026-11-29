"""Inspection of user-supplied Unity player artifacts.

UnityDroid never downloads, bundles or redistributes Unity binaries. What it can
do is tell a developer, before anything is loaded, whether an artifact they built
and are licensed to use can run on this device: is it a shared object for
arm64-v8a, which libraries does it need, and does an APK actually contain an
ARM64 player instead of only the Java shell?

This module answers those questions from bytes on disk. It makes no claim about
whether Unity grants a licence for the artifact; that is the developer's
responsibility and is recorded separately in ``compat/records``.
"""

from __future__ import annotations

import struct
import zipfile
from dataclasses import dataclass
from pathlib import Path

ELF_MAGIC = b"\x7fELF"

ELF_CLASSES = {1: "elf32", 2: "elf64"}
ELF_ENDIANNESS = {1: "little", 2: "big"}
ELF_TYPES = {1: "relocatable", 2: "executable", 3: "shared_object", 4: "core"}
ELF_MACHINES = {
    3: "x86",
    8: "mips",
    20: "ppc",
    21: "ppc64",
    40: "arm",
    62: "x86_64",
    183: "aarch64",
    243: "riscv",
}

SHT_DYNAMIC = 6
DT_NEEDED = 1
DT_SONAME = 14

ANDROID_ABIS = ("arm64-v8a", "armeabi-v7a", "x86", "x86_64")
UNITY_PLAYER_LIBRARIES = ("libunity.so", "libil2cpp.so", "libmonobdwgc-2.0.so")
MAX_APK_ENTRIES = 200_000


class ArtifactError(ValueError):
    """Raised when a file is not an ELF object or a readable APK."""


@dataclass(frozen=True)
class ElfInfo:
    path: str
    elf_class: str
    endianness: str
    machine: str
    machine_id: int
    elf_type: str
    soname: str | None
    needs: tuple[str, ...]

    @property
    def is_arm64(self) -> bool:
        return (
            self.machine == "aarch64"
            and self.elf_class == "elf64"
            and self.endianness == "little"
            and self.elf_type in {"shared_object", "executable"}
        )

    def as_dict(self) -> dict[str, object]:
        return {
            "path": self.path,
            "class": self.elf_class,
            "endianness": self.endianness,
            "machine": self.machine,
            "machine_id": self.machine_id,
            "type": self.elf_type,
            "soname": self.soname,
            "needs": list(self.needs),
            "android_arm64": self.is_arm64,
            "verdict": (
                "loadable on arm64-v8a"
                if self.is_arm64
                else f"not loadable on arm64-v8a ({self.machine} {self.elf_class})"
            ),
        }


@dataclass(frozen=True)
class ApkInfo:
    path: str
    abis: tuple[str, ...]
    native_libraries: dict[str, tuple[str, ...]]
    dex_files: int
    has_manifest: bool
    has_unity_data: bool
    unity_player_libraries: tuple[str, ...]

    @property
    def is_arm64_ready(self) -> bool:
        libraries = self.native_libraries.get("arm64-v8a", ())
        return "arm64-v8a" in self.abis and any(
            library in libraries for library in UNITY_PLAYER_LIBRARIES
        )

    def as_dict(self) -> dict[str, object]:
        return {
            "path": self.path,
            "abis": list(self.abis),
            "native_libraries": {abi: list(names) for abi, names in self.native_libraries.items()},
            "dex_files": self.dex_files,
            "has_manifest": self.has_manifest,
            "has_unity_data": self.has_unity_data,
            "unity_player_libraries": list(self.unity_player_libraries),
            "arm64_ready": self.is_arm64_ready,
            "verdict": (
                "contains an arm64-v8a Unity player"
                if self.is_arm64_ready
                else "no arm64-v8a Unity player in this package"
            ),
        }


def _read_at(handle, offset: int, size: int) -> bytes:
    handle.seek(offset)
    data = handle.read(size)
    if len(data) != size:
        raise ArtifactError(f"unexpected end of file at offset {offset}")
    return data


def _read_c_string(table: bytes, offset: int) -> str:
    if offset < 0 or offset >= len(table):
        return ""
    end = table.find(b"\x00", offset)
    if end < 0:
        end = len(table)
    return table[offset:end].decode("utf-8", errors="replace")


def _parse_dynamic(
    handle, is_64: bool, endian: str, sections: list[tuple[int, int, int, int, int]]
) -> tuple[str | None, tuple[str, ...]]:
    """Returns (soname, needed) taken from .dynamic and its linked string table."""
    dynamic = next((section for section in sections if section[1] == SHT_DYNAMIC), None)
    if dynamic is None:
        return None, ()
    link = dynamic[4]
    if link >= len(sections):
        return None, ()
    _, _, string_offset, string_size, _ = sections[link]
    if string_size == 0 or string_size > 64 * 1024 * 1024:
        return None, ()
    strings = _read_at(handle, string_offset, string_size)

    entry_format = endian + ("qQ" if is_64 else "iI")
    entry_size = struct.calcsize(entry_format)
    _, _, dynamic_offset, dynamic_size, _ = dynamic
    if entry_size == 0 or dynamic_size % entry_size != 0:
        return None, ()

    soname: str | None = None
    needs: list[str] = []
    for index in range(dynamic_size // entry_size):
        tag, value = struct.unpack(
            entry_format, _read_at(handle, dynamic_offset + index * entry_size, entry_size)
        )
        if tag == 0:
            break
        if tag == DT_NEEDED:
            needs.append(_read_c_string(strings, value))
        elif tag == DT_SONAME:
            soname = _read_c_string(strings, value)
    return soname, tuple(needs)


def _parse_sections(handle, is_64: bool, endian: str) -> list[tuple[int, int, int, int, int]]:
    """Returns (type, offset, size, link, name_offset) for every section header."""
    if is_64:
        shoff = struct.unpack(endian + "Q", _read_at(handle, 40, 8))[0]
        shentsize = struct.unpack(endian + "H", _read_at(handle, 58, 2))[0]
        shnum = struct.unpack(endian + "H", _read_at(handle, 60, 2))[0]
    else:
        shoff = struct.unpack(endian + "I", _read_at(handle, 32, 4))[0]
        shentsize = struct.unpack(endian + "H", _read_at(handle, 46, 2))[0]
        shnum = struct.unpack(endian + "H", _read_at(handle, 48, 2))[0]

    if shoff == 0 or shnum == 0:
        return []
    if shentsize < (64 if is_64 else 40):
        raise ArtifactError("section header entry is smaller than the ELF specification allows")

    sections: list[tuple[int, int, int, int, int]] = []
    for index in range(shnum):
        header = _read_at(handle, shoff + index * shentsize, shentsize)
        if is_64:
            header_format, header_bytes = endian + "IIQQQQI", 44
        else:
            header_format, header_bytes = endian + "IIIIIII", 28
        name, section_type, _, _, offset, size, link = struct.unpack(
            header_format, header[:header_bytes]
        )
        sections.append((name, section_type, offset, size, link))
    return sections


def inspect_elf(path: Path | str) -> ElfInfo:
    path = Path(path)
    try:
        handle = path.open("rb")
    except OSError as error:
        raise ArtifactError(f"{path}: {error}") from error

    with handle:
        ident = _read_at(handle, 0, 16)
        if ident[:4] != ELF_MAGIC:
            raise ArtifactError(f"{path}: not an ELF file")
        elf_class = ELF_CLASSES.get(ident[4])
        endianness = ELF_ENDIANNESS.get(ident[5])
        if elf_class is None or endianness is None:
            raise ArtifactError(f"{path}: unsupported ELF class or byte order")
        is_64 = ident[4] == 2
        endian = "<" if ident[5] == 1 else ">"
        elf_type_id = struct.unpack(endian + "H", _read_at(handle, 16, 2))[0]
        machine_id = struct.unpack(endian + "H", _read_at(handle, 18, 2))[0]

        sections = _parse_sections(handle, is_64, endian)
        soname, needs = _parse_dynamic(handle, is_64, endian, sections)

    return ElfInfo(
        path=str(path),
        elf_class=elf_class,
        endianness=endianness,
        machine=ELF_MACHINES.get(machine_id, f"unknown({machine_id})"),
        machine_id=machine_id,
        elf_type=ELF_TYPES.get(elf_type_id, f"unknown({elf_type_id})"),
        soname=soname,
        needs=needs,
    )


def _classify_entry(name: str) -> tuple[str, str] | None:
    """Splits ``lib/<abi>/<file>`` into (abi, file), or returns None."""
    parts = name.split("/")
    if len(parts) != 3 or parts[0] != "lib" or not parts[2]:
        return None
    return parts[1], parts[2]


def inspect_apk(path: Path | str) -> ApkInfo:
    path = Path(path)
    try:
        archive = zipfile.ZipFile(path)
    except (OSError, zipfile.BadZipFile) as error:
        raise ArtifactError(f"{path}: not a readable APK: {error}") from error

    libraries: dict[str, list[str]] = {}
    dex_files = 0
    has_manifest = False
    has_unity_data = False
    player_libraries: set[str] = set()

    with archive:
        entries = archive.infolist()
        if len(entries) > MAX_APK_ENTRIES:
            raise ArtifactError(f"{path}: {len(entries)} entries exceeds the inspection limit")
        for entry in entries:
            name = entry.filename
            if name.endswith("/"):
                continue
            if name == "AndroidManifest.xml":
                has_manifest = True
            elif name.startswith("classes") and name.endswith(".dex"):
                dex_files += 1
            elif name.startswith("assets/bin/Data/"):
                has_unity_data = True
            classified = _classify_entry(name)
            if classified is not None:
                abi, library = classified
                if library.endswith(".so"):
                    libraries.setdefault(abi, []).append(library)
                    if library in UNITY_PLAYER_LIBRARIES:
                        player_libraries.add(library)

    if not entries:
        raise ArtifactError(f"{path}: the package is empty")

    return ApkInfo(
        path=str(path),
        abis=tuple(sorted(libraries)),
        native_libraries={abi: tuple(sorted(names)) for abi, names in sorted(libraries.items())},
        dex_files=dex_files,
        has_manifest=has_manifest,
        has_unity_data=has_unity_data,
        unity_player_libraries=tuple(sorted(player_libraries)),
    )


def inspect_path(path: Path | str) -> dict[str, object]:
    """Inspects an APK, an ELF object or a directory of ELF objects."""
    path = Path(path)
    if not path.exists():
        raise ArtifactError(f"{path}: no such file or directory")
    if path.is_dir():
        artifacts: list[dict[str, object]] = []
        for child in sorted(path.iterdir()):
            if not child.is_file():
                continue
            try:
                result = inspect_path(child)
            except ArtifactError:
                continue  # unreadable or unrelated files are not artifacts
            if result.get("kind") != "unknown":
                artifacts.append(result)
        return {"path": str(path), "kind": "directory", "artifacts": artifacts}
    if zipfile.is_zipfile(path):
        info = inspect_apk(path)
        return {"kind": "apk", **info.as_dict()}
    try:
        info = inspect_elf(path)
    except ArtifactError as error:
        if str(error).endswith("not an ELF file"):
            return {"path": str(path), "kind": "unknown", "verdict": "not an APK or ELF artifact"}
        raise
    return {"kind": "elf", **info.as_dict()}
