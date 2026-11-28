"""Minimal, strict reader for Unity's text scene and prefab serialisation.

Unity stores scenes and prefabs as a stream of YAML documents, one per object::

    --- !u!1 &519420028
    GameObject:
      m_Component:
      - component: {fileID: 519420032}
      m_Name: Main Camera

The class number after ``!u!`` is the object type (1 GameObject, 4 Transform,
20 Camera, 114 MonoBehaviour...), the number after ``&`` is the file-local
identifier that every reference in the same file points at.

This reader extracts the object table, the GameObject/component links and the
Transform hierarchy. It is deliberately not a general YAML implementation: it
reads the subset Unity writes and reports every construct it does not
understand as an issue instead of guessing. Unity also writes binary scenes;
those are refused with a clear error, never half-parsed.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path

DOCUMENT_HEADER = re.compile(r"^--- !u!(\d+) &(-?\d+)(.*)$")
# A Unity object reference is a flow mapping. Local references have no guid;
# external ones carry a 32-hex guid and a type. Matching only "{fileID: N}"
# silently drops every script, material and prefab reference, so the optional
# fields are part of the pattern, not an add-on.
REFERENCE = re.compile(
    r"\{fileID:\s*(-?\d+)(?:,\s*guid:\s*([0-9a-fA-F]{32}))?(?:,\s*type:\s*(\d+))?\}"
)
SCALAR = re.compile(r"^(\s*)([A-Za-z_][\w ]*):\s*(.*)$")

CLASS_TRANSFORM = 4
CLASS_RECT_TRANSFORM = 224
CLASS_GAMEOBJECT = 1
CLASS_PREFAB_INSTANCE = 1001

BINARY_MAGIC = b"\x00UnityFS"
MAX_DOCUMENTS = 1_000_000


class SceneError(ValueError):
    """Raised when a file is not a text Unity scene that can be read."""


@dataclass(frozen=True)
class ExternalReference:
    """A reference that leaves this file: script, material, prefab source..."""

    key: str
    file_id: int
    guid: str
    type_id: int | None

    def as_dict(self) -> dict[str, object]:
        return {"key": self.key, "file_id": self.file_id, "guid": self.guid, "type": self.type_id}


@dataclass(frozen=True)
class SceneObject:
    file_id: int
    class_id: int
    type_name: str
    name: str | None
    references: tuple[tuple[str, int], ...]
    position: tuple[float, float, float] | None = None
    external_references: tuple[ExternalReference, ...] = ()
    stripped: bool = False
    # The document verbatim, including fields this reader does not understand.
    # Retained only on request: a future writer must be able to round-trip them,
    # and dropping them is exactly how an editor corrupts a project.
    raw: str = ""

    def as_dict(self) -> dict[str, object]:
        payload = {
            "file_id": self.file_id,
            "class_id": self.class_id,
            "type": self.type_name,
            "name": self.name,
            "position": list(self.position) if self.position else None,
            "stripped": self.stripped,
            "references": [{"key": key, "target": target} for key, target in self.references],
            "external_references": [item.as_dict() for item in self.external_references],
        }
        if self.raw:
            payload["raw"] = self.raw
        return payload


@dataclass(frozen=True)
class SceneNode:
    game_object: int
    name: str
    components: tuple[int, ...]
    transform: int | None
    parent: int | None
    position: tuple[float, float, float] | None
    children: tuple[int, ...] = field(default=())

    def as_dict(self) -> dict[str, object]:
        return {
            "game_object": self.game_object,
            "name": self.name,
            "components": list(self.components),
            "transform": self.transform,
            "parent": self.parent,
            "position": list(self.position) if self.position else None,
            "children": list(self.children),
        }


@dataclass(frozen=True)
class SceneIssue:
    code: str
    detail: str

    def as_dict(self) -> dict[str, str]:
        return {"code": self.code, "detail": self.detail}


@dataclass(frozen=True)
class SceneReport:
    path: str
    objects: tuple[SceneObject, ...]
    nodes: tuple[SceneNode, ...]
    roots: tuple[SceneNode, ...]
    issues: tuple[SceneIssue, ...]

    @property
    def object_count(self) -> int:
        return len(self.objects)

    @property
    def game_objects(self) -> int:
        return sum(1 for item in self.objects if item.class_id == CLASS_GAMEOBJECT)

    @property
    def error_count(self) -> int:
        return len(self.issues)

    @property
    def external_guids(self) -> tuple[str, ...]:
        """Guids this file points at; the project index decides whether they resolve."""
        return tuple(
            sorted({ref.guid for obj in self.objects for ref in obj.external_references})
        )

    @property
    def prefab_sources(self) -> tuple[str, ...]:
        return tuple(
            sorted(
                {
                    ref.guid
                    for obj in self.objects
                    if obj.class_id == CLASS_PREFAB_INSTANCE
                    for ref in obj.external_references
                    if ref.key == "m_SourcePrefab"
                }
            )
        )

    def as_dict(self) -> dict[str, object]:
        payload: dict[str, object] = {
            "path": self.path,
            "objects": len(self.objects),
            "game_objects": self.game_objects,
            "roots": [node.as_dict() for node in self.roots],
            "external_guids": list(self.external_guids),
            "prefab_sources": list(self.prefab_sources),
            "issues": [issue.as_dict() for issue in self.issues],
        }
        if any(item.raw for item in self.objects):
            # Only present when raw retention was requested; a reader that is
            # meant to rewrite a file needs the untouched documents.
            payload["detail"] = [item.as_dict() for item in self.objects]
        return payload

    def hierarchy_text(self) -> str:
        index = {node.game_object: node for node in self.nodes}
        lines: list[str] = []
        visited: set[int] = set()

        def visit(node: SceneNode, depth: int) -> None:
            if node.game_object in visited:
                lines.append(f"{'  ' * depth}- {node.name} [cycle]")
                return
            visited.add(node.game_object)
            components = ", ".join(str(component) for component in node.components)
            lines.append(f"{'  ' * depth}- {node.name} [{components}]")
            for child_id in node.children:
                child = index.get(child_id)
                if child is not None:
                    visit(child, depth + 1)

        for root in self.roots:
            visit(root, 0)
        return "\n".join(lines)


def _unescape(value: str) -> str:
    if len(value) >= 2 and value.startswith('"') and value.endswith('"'):
        body = value[1:-1]
        return body.replace('\\"', '"').replace("\\\\", "\\").replace("\\n", "\n")
    return value


def _vector(value: str) -> tuple[float, float, float] | None:
    numbers: list[float] = []
    for axis in ("x", "y", "z"):
        match = re.search(rf"{axis}:\s*(-?[\d.eE+]+)", value)
        if match is None:
            return None
        try:
            numbers.append(float(match.group(1)))
        except ValueError:
            return None
    return (numbers[0], numbers[1], numbers[2])


class _Document:
    __slots__ = (
        "class_id",
        "file_id",
        "stripped",
        "type_name",
        "scalars",
        "references",
        "external",
        "lines",
    )

    def __init__(self, class_id: int, file_id: int, stripped: str) -> None:
        self.class_id = class_id
        self.file_id = file_id
        self.stripped = stripped
        self.type_name = ""
        self.scalars: dict[str, str] = {}
        self.references: list[tuple[str, int]] = []
        self.external: list[ExternalReference] = []
        self.lines: list[str] = []


def _record_references(document: _Document, key: str, text: str) -> None:
    for match in REFERENCE.finditer(text):
        file_id = int(match.group(1))
        guid = match.group(2)
        type_id = int(match.group(3)) if match.group(3) else None
        if guid is not None:
            # Recorded as external whether or not it is a built-in asset: the
            # project scan decides what a built-in guid means, and counting it
            # keeps "references checked" comparable with the text pass.
            document.external.append(ExternalReference(key, file_id, guid.lower(), type_id))
        else:
            document.references.append((key, file_id))


def _read_documents(text: str) -> tuple[list[_Document], list[SceneIssue]]:
    documents: list[_Document] = []
    issues: list[SceneIssue] = []
    current: _Document | None = None
    pending_key = ""

    for raw_line in text.splitlines():
        header = DOCUMENT_HEADER.match(raw_line)
        if header is not None:
            class_id = int(header.group(1))
            file_id = int(header.group(2))
            current = _Document(class_id, file_id, header.group(3).strip())
            documents.append(current)
            pending_key = ""
            if len(documents) > MAX_DOCUMENTS:
                raise SceneError("the file has more documents than the reader accepts")
            continue
        if current is None:
            if raw_line.strip() and not raw_line.startswith("%"):
                issues.append(SceneIssue("content_outside_document", raw_line.strip()[:120]))
            continue

        current.lines.append(raw_line)
        stripped = raw_line.strip()
        if not stripped:
            continue

        match = SCALAR.match(raw_line)
        if (
            match is not None
            and not current.type_name
            and match.group(3).strip() == ""
            and not match.group(1)
        ):
            # The object type is written as the root key, at column zero.
            current.type_name = match.group(2)
            pending_key = ""
            continue
        if match and len(match.group(1)) == 2:
            key, value = match.group(2), match.group(3).strip()
            if not current.type_name and value == "" and not key.endswith(":"):
                current.type_name = key
                pending_key = ""
                continue
            if value == "":
                pending_key = key
                continue
            current.scalars.setdefault(key, _unescape(value))
            _record_references(current, key, value)
            pending_key = ""
        elif stripped.startswith("- "):
            _record_references(current, f"{pending_key or 'list'}[]", stripped[2:].strip())
        else:
            # Nested keys (indented deeper than the object's own fields) still
            # name their reference; using the enclosing key would attribute
            # m_SourcePrefab to m_Modifications.
            nested_key = match.group(2) if match is not None else (pending_key or "inline")
            _record_references(current, nested_key, raw_line)

    if current is None and not documents:
        raise SceneError("the file contains no Unity YAML documents")
    return documents, issues


def _object_from(document: _Document, *, keep_raw: bool = False) -> SceneObject | None:
    if not document.type_name:
        return None
    return SceneObject(
        file_id=document.file_id,
        class_id=document.class_id,
        type_name=document.type_name,
        name=document.scalars.get("m_Name"),
        references=tuple(document.references),
        position=_vector(document.scalars.get("m_LocalPosition", "")),
        external_references=tuple(document.external),
        stripped="stripped" in document.stripped,
        raw="\n".join(document.lines) if keep_raw else "",
    )


def parse_scene(path: Path | str, *, keep_raw: bool = False) -> SceneReport:
    path = Path(path)
    try:
        payload = path.read_bytes()
    except OSError as error:
        raise SceneError(f"{path}: {error}") from error
    if payload.startswith(BINARY_MAGIC) or (b"\x00" in payload[:64]):
        raise SceneError(f"{path}: binary scene serialisation is not supported by this reader")
    try:
        # Unity on Windows writes a UTF-8 BOM; utf-8-sig removes it without
        # treating the file as unreadable.
        text = payload.decode("utf-8-sig")
    except UnicodeDecodeError as error:
        raise SceneError(f"{path}: not UTF-8 text: {error}") from error

    documents, issues = _read_documents(text)

    objects: list[SceneObject] = []
    by_id: dict[int, SceneObject] = {}
    for document in documents:
        scene_object = _object_from(document, keep_raw=keep_raw)
        if scene_object is None:
            issues.append(
                SceneIssue("untyped_document", f"&{document.file_id} has no type name")
            )
            continue
        if scene_object.file_id in by_id:
            issues.append(
                SceneIssue("duplicate_file_id", f"&{scene_object.file_id} appears more than once")
            )
            continue
        by_id[scene_object.file_id] = scene_object
        objects.append(scene_object)

    known = set(by_id)
    for scene_object in objects:
        # A stripped object and a PrefabInstance describe objects that live in
        # another file (the source prefab). Their local identifiers belong to
        # that file, so checking them here would report every prefab as broken.
        if scene_object.stripped or scene_object.class_id == CLASS_PREFAB_INSTANCE:
            continue
        for key, target in scene_object.references:
            if target != 0 and target not in known:
                issues.append(
                    SceneIssue(
                        "dangling_reference",
                        f"&{scene_object.file_id}.{key} points at &{target}, which is absent",
                    )
                )

    transforms = {
        scene_object.file_id: scene_object
        for scene_object in objects
        if scene_object.class_id in (CLASS_TRANSFORM, CLASS_RECT_TRANSFORM)
        and not scene_object.stripped
    }
    components: dict[int, list[int]] = {}
    transform_of: dict[int, int] = {}
    for transform_id, transform in transforms.items():
        owner = next(
            (target for key, target in transform.references if key == "m_GameObject"), 0
        )
        if owner == 0 or owner not in by_id:
            issues.append(
                SceneIssue("orphan_transform", f"&{transform_id} has no GameObject in this file")
            )
            continue
        transform_of[transform_id] = owner
        components.setdefault(owner, []).append(transform_id)

    for scene_object in objects:
        if scene_object.class_id == CLASS_GAMEOBJECT:
            listed = [
                target
                for key, target in scene_object.references
                if key.startswith("m_Component[]")
            ]
            bucket = components.setdefault(scene_object.file_id, [])
            for target in listed:
                if target not in bucket:
                    bucket.append(target)

    parent_of: dict[int, int | None] = {}
    children: dict[int, list[int]] = {}
    for transform_id, transform in transforms.items():
        owner = transform_of.get(transform_id)
        if owner is None:
            continue
        father = next((target for key, target in transform.references if key == "m_Father"), 0)
        if father == 0:
            parent_of[owner] = None
            continue
        if father not in transform_of:
            issues.append(
                SceneIssue(
                    "dangling_father",
                    f"&{transform_id} points at father &{father}, which is not a transform here",
                )
            )
            parent_of[owner] = None
            continue
        parent = transform_of[father]
        parent_of[owner] = parent
        children.setdefault(parent, []).append(owner)

    def build(game_object_id: int) -> SceneNode:
        component_ids = components.get(game_object_id, [])
        transform_id = next((item for item in component_ids if item in transforms), None)
        transform = by_id.get(transform_id) if transform_id is not None else None
        return SceneNode(
            game_object=game_object_id,
            name=by_id[game_object_id].name or "",
            components=tuple(components.get(game_object_id, ())),
            transform=transform_id,
            parent=parent_of.get(game_object_id),
            position=transform.position if transform is not None else None,
            children=tuple(children.get(game_object_id, ())),
        )

    nodes = tuple(
        build(scene_object.file_id)
        for scene_object in objects
        if scene_object.class_id == CLASS_GAMEOBJECT
    )
    roots = tuple(node for node in nodes if parent_of.get(node.game_object) is None)

    return SceneReport(
        path=str(path),
        objects=tuple(objects),
        nodes=nodes,
        roots=roots,
        issues=tuple(issues),
    )
