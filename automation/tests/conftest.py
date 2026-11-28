from pathlib import Path

import pytest

FIXTURES = Path(__file__).resolve().parent.parent / "fixtures"
REPO_ROOT = Path(__file__).resolve().parents[2]


@pytest.fixture
def sample_project() -> Path:
    return FIXTURES / "sample_project"


@pytest.fixture
def records_dir() -> Path:
    return REPO_ROOT / "compat" / "records"


@pytest.fixture
def clean_project(tmp_path: Path) -> Path:
    """A minimal project with intact metadata."""
    (tmp_path / "ProjectSettings").mkdir()
    (tmp_path / "Assets" / "Scenes").mkdir(parents=True)
    (tmp_path / "ProjectSettings" / "ProjectVersion.txt").write_text(
        "m_EditorVersion: 2022.3.62f3\n"
        "m_EditorVersionWithRevision: 2022.3.62f3 (1234567890ab)\n",
        encoding="utf-8",
    )
    (tmp_path / "ProjectSettings" / "ProjectSettings.asset").write_text(
        "%YAML 1.1\n--- !u!129 &1\nPlayerSettings:\n  productName: Clean\n",
        encoding="utf-8",
    )
    meta = "fileFormatVersion: 2\nguid: {guid}\nDefaultImporter:\n  externalObjects: {{}}\n"
    (tmp_path / "Assets" / "Scenes.meta").write_text(
        meta.format(guid="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"), encoding="utf-8"
    )
    (tmp_path / "Assets" / "Scenes" / "Main.unity").write_text(
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Name: Main\n"
        "  m_Ref: {{fileID: 10303, guid: 0000000000000000f000000000000000, type: 0}}\n",
        encoding="utf-8",
    )
    (tmp_path / "Assets" / "Scenes" / "Main.unity.meta").write_text(
        meta.format(guid="bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"), encoding="utf-8"
    )
    return tmp_path
