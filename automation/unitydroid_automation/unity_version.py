from __future__ import annotations

import re
from dataclasses import dataclass
from functools import total_ordering

_VERSION_RE = re.compile(
    r"^(?P<major>\d{1,4})\.(?P<minor>\d{1,3})\.(?P<patch>\d{1,3})"
    r"(?:(?P<stream>[abcfpx])(?P<revision>\d{1,6}))?$"
)
_CHANNEL_RANK = {"a": 0, "b": 1, "f": 2, "p": 3, "x": 4}


class VersionParseError(ValueError):
    """Raised when a Unity version string cannot be interpreted."""


@total_ordering
@dataclass(frozen=True)
class UnityVersion:
    """A Unity editor version such as ``2022.3.62f3``.

    Unity's public version strings are not semver: the trailing letter names the
    release stream and the number after it is the build revision. Sorting uses
    the stream rank, so an alpha never sorts above the final release of the same
    patch.
    """

    major: int
    minor: int
    patch: int
    stream: str = "f"
    revision: int = 0

    @classmethod
    def parse(cls, text: str) -> UnityVersion:
        match = _VERSION_RE.match(text.strip())
        if match is None:
            raise VersionParseError(f"not a Unity version: {text!r}")
        return cls(
            major=int(match["major"]),
            minor=int(match["minor"]),
            patch=int(match["patch"]),
            stream=match["stream"] or "f",
            revision=int(match["revision"] or 0),
        )

    @property
    def line(self) -> str:
        """The major.minor series; Unity ships patches within a line."""
        return f"{self.major}.{self.minor}"

    @property
    def channel_rank(self) -> int:
        return _CHANNEL_RANK.get(self.stream, 0)

    @property
    def sort_key(self) -> tuple[int, int, int, int, int]:
        return (self.major, self.minor, self.patch, self.channel_rank, self.revision)

    def same_line(self, other: UnityVersion) -> bool:
        return (self.major, self.minor) == (other.major, other.minor)

    def __lt__(self, other: object) -> bool:
        if not isinstance(other, UnityVersion):
            return NotImplemented
        return self.sort_key < other.sort_key

    def __str__(self) -> str:
        return f"{self.major}.{self.minor}.{self.patch}{self.stream}{self.revision}"


@dataclass(frozen=True)
class ProjectVersionFile:
    editor_version: UnityVersion
    revision_hash: str | None = None


def parse_project_version(text: str) -> ProjectVersionFile:
    """Parses ProjectSettings/ProjectVersion.txt.

    Unity writes ``m_EditorVersion`` and, from 2019.3 onwards,
    ``m_EditorVersionWithRevision`` with the changeset hash in parentheses.
    """
    editor: UnityVersion | None = None
    revision: str | None = None
    for raw_line in text.splitlines():
        line = raw_line.strip()
        if not line or ":" not in line:
            continue
        key, _, value = line.partition(":")
        value = value.strip()
        if key == "m_EditorVersion":
            editor = UnityVersion.parse(value)
        elif key == "m_EditorVersionWithRevision":
            match = re.search(r"\(([0-9a-zA-Z]+)\)$", value)
            if match:
                revision = match.group(1)
            else:
                editor = editor or UnityVersion.parse(value.split()[0])
    if editor is None:
        raise VersionParseError("ProjectVersion.txt has no m_EditorVersion")
    return ProjectVersionFile(editor_version=editor, revision_hash=revision)
