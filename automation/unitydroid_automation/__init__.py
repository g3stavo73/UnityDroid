"""Development automation for UnityDroid.

These tools never run as part of the Android runtime. They inspect Unity
projects, verify that asset metadata stays intact, and record which Unity
versions have been tested.
"""

from unitydroid_automation.compat import (
    ASSESSMENT_LEVELS,
    CompatibilityAssessment,
    Records,
)
from unitydroid_automation.project import Issue, ProjectScan, scan_project
from unitydroid_automation.unity_version import UnityVersion, VersionParseError

__all__ = [
    "ASSESSMENT_LEVELS",
    "CompatibilityAssessment",
    "Issue",
    "ProjectScan",
    "Records",
    "UnityVersion",
    "VersionParseError",
    "scan_project",
]
