import pytest

from unitydroid_automation.unity_version import (
    UnityVersion,
    VersionParseError,
    parse_project_version,
)


def test_parses_release_version():
    version = UnityVersion.parse("2022.3.62f3")
    assert (version.major, version.minor, version.patch) == (2022, 3, 62)
    assert version.stream == "f"
    assert version.revision == 3
    assert str(version) == "2022.3.62f3"
    assert version.line == "2022.3"


def test_parses_version_without_stream():
    version = UnityVersion.parse("2019.4.40")
    assert version.stream == "f"
    assert version.revision == 0


@pytest.mark.parametrize("text", ["", "not-a-version", "2022", "2022.3.62.1", "2022.x.1f0"])
def test_rejects_invalid_versions(text):
    with pytest.raises(VersionParseError):
        UnityVersion.parse(text)


def test_orders_by_stream_rank_before_revision():
    alpha = UnityVersion.parse("2022.3.62a1")
    final = UnityVersion.parse("2022.3.62f1")
    patch = UnityVersion.parse("2022.3.62f2")
    assert alpha < final < patch
    assert UnityVersion.parse("2022.3.62f1") < UnityVersion.parse("2022.3.63f0")
    assert UnityVersion.parse("2021.3.45f2") < UnityVersion.parse("2022.3.0f1")


def test_same_line_compares_major_and_minor():
    assert UnityVersion.parse("2022.3.1f1").same_line(UnityVersion.parse("2022.3.62f3"))
    assert not UnityVersion.parse("2022.2.1f1").same_line(UnityVersion.parse("2022.3.1f1"))


def test_parses_project_version_file_with_revision():
    parsed = parse_project_version(
        "m_EditorVersion: 2022.3.62f3\n"
        "m_EditorVersionWithRevision: 2022.3.62f3 (1234567890ab)\n"
    )
    assert str(parsed.editor_version) == "2022.3.62f3"
    assert parsed.revision_hash == "1234567890ab"


def test_parses_project_version_file_without_revision():
    parsed = parse_project_version("m_EditorVersion: 5.6.7f1\n")
    assert str(parsed.editor_version) == "5.6.7f1"
    assert parsed.revision_hash is None


def test_project_version_requires_editor_version():
    with pytest.raises(VersionParseError):
        parse_project_version("m_EditorVersionWithRevision: 2022.3.62f3 (abc)\n")
