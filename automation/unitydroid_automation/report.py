"""Human-readable reports for scans and compatibility assessments."""

from __future__ import annotations

from unitydroid_automation.compat import ASSESSMENT_LEVELS, CompatibilityAssessment
from unitydroid_automation.project import ProjectScan

_LEVEL_TITLES = {
    "project_open": "Open the project",
    "runtime": "Run the project",
    "editor": "Edit the project",
    "build": "Build the project",
}


def render_markdown(scan: ProjectScan, assessment: CompatibilityAssessment) -> str:
    version = str(scan.unity_version) if scan.unity_version else "unknown"
    lines: list[str] = [
        "# UnityDroid project report",
        "",
        f"- Project: `{scan.root.name}`",
        f"- Unity version: `{version}`",
        f"- Reference safe: {'yes' if scan.is_reference_safe else 'no'}",
        (
            f"- Assets: {scan.asset_files} files, {scan.asset_folders} folders, "
            f"{scan.meta_files} meta files"
        ),
        f"- References checked: {scan.references_checked}",
        "",
        "## Integrity",
        "",
        "| Check | Count |",
        "| --- | --- |",
    ]
    counts = scan.counts_by_code()
    if counts:
        for code, count in counts.items():
            lines.append(f"| {code} | {count} |")
    else:
        lines.append("| no issues | 0 |")

    lines.extend(["", f"## Issues ({len(scan.issues)})", ""])
    if scan.issues:
        lines.extend(["| Severity | Code | Path | Message |", "| --- | --- | --- | --- |"])
        for issue in scan.issues:
            message = issue.message.replace("|", "\\|")
            lines.append(f"| {issue.severity} | {issue.code} | `{issue.path}` | {message} |")
    else:
        lines.append("No issues found.")

    lines.extend(
        [
            "",
            "## Compatibility",
            "",
            "| Level | Status | Notes |",
            "| --- | --- | --- |",
        ]
    )
    for level in ASSESSMENT_LEVELS:
        result = assessment.levels[level]
        notes = "; ".join(result.reasons).replace("|", "\\|")
        lines.append(f"| {_LEVEL_TITLES[level]} | {result.status} | {notes} |")

    if assessment.record is not None:
        tested = ", ".join(assessment.record.tested_versions) or "none recorded"
        lines.extend(["", f"Evidence record: `{assessment.record.source}` (tested: {tested})."])
    else:
        lines.extend(
            [
                "",
                "No compatibility record matched this project. The statuses above are therefore",
                "`unknown`: nothing has been verified for this Unity line yet.",
            ]
        )
    lines.append("")
    return "\n".join(lines)
