"""Tests for the Unity scene/prefab reader.

The fixtures are written by hand in the format Unity emits; no Unity project or
binary asset is committed.
"""

from __future__ import annotations

import json
from pathlib import Path

import pytest

from unitydroid_automation.cli import main
from unitydroid_automation.scene import SceneError, parse_scene

HEADER = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"


def _write(tmp_path: Path, body: str, name: str = "Scene.unity") -> Path:
    path = tmp_path / name
    path.write_text(HEADER + body, encoding="utf-8")
    return path


CAMERA_SCENE = """--- !u!29 &1
OcclusionCullingSettings:
  m_ObjectHideFlags: 0
--- !u!1 &100
GameObject:
  m_Component:
  - component: {fileID: 101}
  - component: {fileID: 102}
  m_Name: Player
--- !u!20 &102
Camera:
  m_GameObject: {fileID: 100}
  m_Depth: -1
--- !u!4 &101
Transform:
  m_GameObject: {fileID: 100}
  m_LocalPosition: {x: 1.5, y: 0, z: -3}
  m_Father: {fileID: 0}
  m_Children:
  - {fileID: 201}
--- !u!1 &200
GameObject:
  m_Component:
  - component: {fileID: 201}
  m_Name: "Camera \\"Main\\""
--- !u!4 &201
Transform:
  m_GameObject: {fileID: 200}
  m_LocalPosition: {x: 0, y: 1, z: -10}
  m_Father: {fileID: 101}
"""


def test_hierarchy_components_and_positions(tmp_path: Path) -> None:
    report = parse_scene(_write(tmp_path, CAMERA_SCENE))

    assert report.object_count == 6
    assert report.game_objects == 2
    assert report.issues == ()
    assert [root.name for root in report.roots] == ["Player"]
    assert report.roots[0].components == (101, 102)
    assert report.roots[0].position == (1.5, 0.0, -3.0)
    assert report.roots[0].children == (200,)
    assert "  - Camera \"Main\"" in report.hierarchy_text()


def test_json_export_is_stable(tmp_path: Path) -> None:
    report = parse_scene(_write(tmp_path, CAMERA_SCENE))

    payload = report.as_dict()

    assert payload["game_objects"] == 2
    assert payload["roots"][0]["name"] == "Player"
    assert payload["roots"][0]["position"] == [1.5, 0.0, -3.0]
    assert json.loads(json.dumps(payload)) == payload


def test_dangling_reference_is_reported(tmp_path: Path) -> None:
    body = """--- !u!1 &10
GameObject:
  m_Component:
  - component: {fileID: 999}
  m_Name: Broken
"""
    report = parse_scene(_write(tmp_path, body))

    codes = [issue.code for issue in report.issues]
    assert "dangling_reference" in codes
    assert report.error_count >= 1


def test_duplicate_file_id_is_reported(tmp_path: Path) -> None:
    body = """--- !u!1 &10
GameObject:
  m_Name: First
--- !u!1 &10
GameObject:
  m_Name: Second
"""
    report = parse_scene(_write(tmp_path, body))

    assert any(issue.code == "duplicate_file_id" for issue in report.issues)
    assert report.game_objects == 1


def test_document_without_type_is_reported(tmp_path: Path) -> None:
    body = """--- !u!1 &10
  m_Name: NoType
"""
    report = parse_scene(_write(tmp_path, body))

    assert any(issue.code == "untyped_document" for issue in report.issues)


def test_transform_without_game_object_is_reported(tmp_path: Path) -> None:
    body = """--- !u!4 &50
Transform:
  m_GameObject: {fileID: 0}
  m_LocalPosition: {x: 0, y: 0, z: 0}
"""
    report = parse_scene(_write(tmp_path, body))

    assert any(issue.code == "orphan_transform" for issue in report.issues)


def test_prefab_rect_transform_is_understood(tmp_path: Path) -> None:
    body = """--- !u!1 &1
GameObject:
  m_Component:
  - component: {fileID: 2}
  m_Name: Panel
--- !u!224 &2
RectTransform:
  m_GameObject: {fileID: 1}
  m_LocalPosition: {x: 0, y: 0, z: 0}
  m_Father: {fileID: 0}
  m_Children: []
"""
    report = parse_scene(_write(tmp_path, body, "Panel.prefab"))

    assert report.roots[0].transform == 2
    assert report.roots[0].children == ()
    assert report.issues == ()


def test_cyclic_parents_do_not_recurse_forever(tmp_path: Path) -> None:
    body = """--- !u!1 &1
GameObject:
  m_Component:
  - component: {fileID: 11}
  m_Name: A
--- !u!4 &11
Transform:
  m_GameObject: {fileID: 1}
  m_Father: {fileID: 21}
--- !u!1 &2
GameObject:
  m_Component:
  - component: {fileID: 21}
  m_Name: B
--- !u!4 &21
Transform:
  m_GameObject: {fileID: 2}
  m_Father: {fileID: 11}
"""
    report = parse_scene(_write(tmp_path, body))

    rendered = report.hierarchy_text()
    assert "cycle" in rendered or rendered == ""


def test_binary_scene_is_refused(tmp_path: Path) -> None:
    path = tmp_path / "Scene.unity"
    path.write_bytes(b"\x00UnityFS" + b"\x00" * 32)

    with pytest.raises(SceneError, match="binary"):
        parse_scene(path)


def test_non_utf8_file_is_refused(tmp_path: Path) -> None:
    path = tmp_path / "Scene.unity"
    path.write_bytes(b"%YAML 1.1\n--- !u!1 &1\nGameObject:\n  m_Name: \xff\xfe\n")

    with pytest.raises(SceneError, match="UTF-8"):
        parse_scene(path)


def test_file_without_documents_is_refused(tmp_path: Path) -> None:
    path = tmp_path / "Scene.unity"
    path.write_text("%YAML 1.1\n", encoding="utf-8")

    with pytest.raises(SceneError, match="no Unity YAML documents"):
        parse_scene(path)


def test_missing_file_is_reported(tmp_path: Path) -> None:
    with pytest.raises(SceneError, match="No such file"):
        parse_scene(tmp_path / "absent.unity")


def test_cli_reports_hierarchy_and_exit_codes(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    good = _write(tmp_path, CAMERA_SCENE)
    report_path = tmp_path / "scene.json"

    assert main(["inspect-scene", str(good), "--json", str(report_path)]) == 0
    written = json.loads(report_path.read_text(encoding="utf-8"))
    assert written["game_objects"] == 2

    broken = _write(
        tmp_path,
        """--- !u!1 &10
GameObject:
  m_Component:
  - component: {fileID: 404}
  m_Name: Broken
""",
        "Broken.unity",
    )
    assert main(["inspect-scene", str(broken)]) == 1

    binary = tmp_path / "Binary.unity"
    binary.write_bytes(b"\x00UnityFS")
    assert main(["inspect-scene", str(binary)]) == 2

    captured = capsys.readouterr()
    assert "GameObjects" in captured.out
    assert "cannot read scene" in captured.err


SCRIPT_SCENE = """--- !u!1 &10
GameObject:
  m_Component:
  - component: {fileID: 11}
  - component: {fileID: 12}
  m_Name: Player
--- !u!4 &11
Transform:
  m_GameObject: {fileID: 10}
  m_Father: {fileID: 0}
--- !u!114 &12
MonoBehaviour:
  m_GameObject: {fileID: 10}
  m_Script: {fileID: 11500000, guid: 9f2b1c3d4e5f60718293a4b5c6d7e8f9, type: 3}
  m_Materials:
  - {fileID: 2100000, guid: 11112222333344445555666677778888, type: 2}
  m_Default: {fileID: 10303, guid: 0000000000000000f000000000000000, type: 0}
"""

PREFAB_INSTANCE_SCENE = """--- !u!1 &10
GameObject:
  m_Component:
  - component: {fileID: 11}
  m_Name: Level
--- !u!4 &11
Transform:
  m_GameObject: {fileID: 10}
  m_Father: {fileID: 0}
--- !u!1001 &500
PrefabInstance:
  m_Modification:
    m_TransformParent: {fileID: 11}
    m_Modifications:
    - target: {fileID: 400000, guid: aaaabbbbccccddddeeeeffff00001111, type: 3}
      propertyPath: m_LocalPosition.x
      value: 2
    m_SourcePrefab: {fileID: 100100000, guid: aaaabbbbccccddddeeeeffff00001111, type: 3}
--- !u!4 &501 stripped
Transform:
  m_CorrespondingSourceObject: {fileID: 400000, guid: aaaabbbbccccddddeeeeffff00001111, type: 3}
  m_PrefabInstance: {fileID: 500}
"""


def test_external_references_are_not_local_dangling_references(tmp_path: Path) -> None:
    report = parse_scene(_write(tmp_path, SCRIPT_SCENE))

    assert report.issues == ()
    behaviour = next(item for item in report.objects if item.type_name == "MonoBehaviour")
    guids = {reference.guid for reference in behaviour.external_references}
    assert "9f2b1c3d4e5f60718293a4b5c6d7e8f9" in guids
    assert "0000000000000000f000000000000000" in guids
    # The script file id (11500000) is not an object in this file and must not
    # be checked as one.
    assert all(target != 11500000 for _, target in behaviour.references)


def test_prefab_instances_and_stripped_objects_do_not_report_dangling(tmp_path: Path) -> None:
    report = parse_scene(_write(tmp_path, PREFAB_INSTANCE_SCENE))

    assert report.issues == ()
    assert report.prefab_sources == ("aaaabbbbccccddddeeeeffff00001111",)
    stripped = [item for item in report.objects if item.stripped]
    assert len(stripped) == 1
    assert stripped[0].type_name == "Transform"


def test_utf8_bom_is_tolerated(tmp_path: Path) -> None:
    path = tmp_path / "Bom.unity"
    path.write_bytes(b"\xef\xbb\xbf" + (HEADER + CAMERA_SCENE).encode("utf-8"))

    report = parse_scene(path)

    assert report.game_objects == 2
    assert report.issues == ()


def test_local_reference_without_guid_is_still_checked(tmp_path: Path) -> None:
    body = """--- !u!1 &10
GameObject:
  m_Component:
  - component: {fileID: 77}
  m_Name: Broken
"""
    report = parse_scene(_write(tmp_path, body))

    assert any(issue.code == "dangling_reference" for issue in report.issues)


def test_unknown_fields_are_retained_when_raw_is_requested(tmp_path: Path) -> None:
    scene = """%YAML 1.1
%TAG !u! tag:unity3d.com,2011:
--- !u!1 &100
GameObject:
  m_ObjectHideFlags: 0
  m_Name: Prop
  m_CustomTooling: 42
  m_Nested:
    m_Inner: keep-me
  m_Component:
  - component: {fileID: 400}
  m_IsActive: 1
--- !u!4 &400
Transform:
  m_GameObject: {fileID: 100}
  m_LocalPosition: {x: 1, y: 2, z: 3}
"""
    path = tmp_path / "Main.unity"
    path.write_text(scene, encoding="utf-8")

    report = parse_scene(path, keep_raw=True)
    game_object = next(item for item in report.objects if item.type_name == "GameObject")

    assert "m_CustomTooling: 42" in game_object.raw
    assert "m_Inner: keep-me" in game_object.raw
    assert "m_LocalPosition: {x: 1, y: 2, z: 3}" in next(
        item.raw for item in report.objects if item.type_name == "Transform"
    )


def test_raw_is_not_retained_by_default(tmp_path: Path) -> None:
    scene = """%YAML 1.1
%TAG !u! tag:unity3d.com,2011:
--- !u!1 &100
GameObject:
  m_Name: Bare
  m_Component: []
"""
    path = tmp_path / "Main.unity"
    path.write_text(scene, encoding="utf-8")

    report = parse_scene(path)
    assert all(item.raw == "" for item in report.objects)
    assert "raw" not in report.objects[0].as_dict()


def test_report_exposes_object_detail_only_with_raw(tmp_path: Path) -> None:
    scene = """%YAML 1.1
%TAG !u! tag:unity3d.com,2011:
--- !u!1 &100
GameObject:
  m_Name: Detail
  m_CustomTooling: 7
"""
    path = tmp_path / "Main.unity"
    path.write_text(scene, encoding="utf-8")

    assert "detail" not in parse_scene(path).as_dict()
    detail = parse_scene(path, keep_raw=True).as_dict()["detail"]
    assert detail[0]["raw"].endswith("m_CustomTooling: 7")
