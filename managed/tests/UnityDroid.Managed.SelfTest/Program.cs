using UnityDroid.Managed;

// A dependency-free self test: the managed layer must build and behave without
// NuGet access, so CI can run it with a bare `dotnet run`.

var failures = 0;

void Check(string name, bool condition)
{
    Console.WriteLine($"{(condition ? "PASS" : "FAIL")} {name}");
    if (!condition)
    {
        failures++;
    }
}

// Version parsing and ordering.
var version = UnityVersion.Parse("2022.3.62f3");
Check("version parts", version.Major == 2022 && version.Minor == 3 && version.Patch == 62);
Check("version line", version.Line == "2022.3");
Check("version text", version.ToString() == "2022.3.62f3");
Check("alpha sorts before final", UnityVersion.Parse("2022.3.62a1").CompareTo(version) < 0);
Check("next patch sorts later", version.CompareTo(UnityVersion.Parse("2022.3.63f1")) < 0);
Check("same line", version.SameLine(UnityVersion.Parse("2022.3.1f1")));
Check("invalid version rejected", !UnityVersion.TryParse("2022.3", out _));

// Meta parsing.
var meta = AssetMeta.TryParse(
    "Assets/A.mat.meta",
    "fileFormatVersion: 2\nguid: 0123456789abcdef0123456789abcdef\nNativeFormatImporter:\n  externalObjects: {}\n");
Check("meta guid", meta is { Guid: "0123456789abcdef0123456789abcdef" });
Check("meta importer", meta?.Importer == "NativeFormatImporter");
Check("meta guid validity", meta?.HasValidGuid == true);
Check("missing guid returns null", AssetMeta.TryParse("x.meta", "fileFormatVersion: 2\n") is null);

// Project scanning on a temporary tree with seeded defects.
var root = Path.Combine(Path.GetTempPath(), "unitydroid-selftest-" + Guid.NewGuid().ToString("N"));
try
{
    Directory.CreateDirectory(Path.Combine(root, "Assets", "Scenes"));
    Directory.CreateDirectory(Path.Combine(root, "ProjectSettings"));
    File.WriteAllText(
        Path.Combine(root, "ProjectSettings", "ProjectVersion.txt"),
        "m_EditorVersion: 2022.3.62f3\nm_EditorVersionWithRevision: 2022.3.62f3 (1234567890ab)\n");
    File.WriteAllText(
        Path.Combine(root, "Assets", "Scenes.meta"),
        "fileFormatVersion: 2\nguid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\nDefaultImporter:\n  externalObjects: {}\n");
    File.WriteAllText(Path.Combine(root, "Assets", "Scenes", "Main.unity"), "%YAML 1.1\n");
    File.WriteAllText(
        Path.Combine(root, "Assets", "Scenes", "Main.unity.meta"),
        "fileFormatVersion: 2\nguid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\nDefaultImporter:\n  externalObjects: {}\n");

    // A second asset claiming an existing GUID.
    File.WriteAllText(Path.Combine(root, "Assets", "Scenes", "Copy.unity"), "%YAML 1.1\n");
    File.WriteAllText(
        Path.Combine(root, "Assets", "Scenes", "Copy.unity.meta"),
        "fileFormatVersion: 2\nguid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\nDefaultImporter:\n  externalObjects: {}\n");

    var index = ProjectIndex.Scan(root);
    Check("index reads version", index.EditorVersion?.ToString() == "2022.3.62f3");
    Check("index counts assets", index.AssetCount == 2);
    Check("index counts folders", index.FolderCount == 1);
    Check("index counts metas", index.MetaCount == 3);
    Check("duplicate guid detected", index.Issues.Any(issue => issue.Code == "duplicate_guid"));
    Check("duplicate guid breaks reference safety", !index.IsReferenceSafe);
    Check("resolve returns both owners", index.Resolve("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb").Count == 2);
    Check("unknown guid resolves to nothing", index.Resolve("cccccccccccccccccccccccccccccccc").Count == 0);
    Check(
        "meta files are never reported as assets without metadata",
        !index.Issues.Any(issue => issue.Code == "missing_meta" && issue.Path.EndsWith(".meta", StringComparison.Ordinal)));
    Check(
        "meta sidecars do not produce orphan warnings",
        !index.Issues.Any(issue => issue.Code == "orphan_meta"));

    // A well-formed project must scan clean: no issue of any severity.
    var cleanRoot = Path.Combine(Path.GetTempPath(), "unitydroid-selftest-clean-" + Guid.NewGuid().ToString("N"));
    try
    {
        Directory.CreateDirectory(Path.Combine(cleanRoot, "Assets", "Scenes"));
        Directory.CreateDirectory(Path.Combine(cleanRoot, "ProjectSettings"));
        File.WriteAllText(
            Path.Combine(cleanRoot, "ProjectSettings", "ProjectVersion.txt"),
            "m_EditorVersion: 2022.3.62f3\n");
        File.WriteAllText(
            Path.Combine(cleanRoot, "Assets", "Scenes.meta"),
            "fileFormatVersion: 2\nguid: 11111111111111111111111111111111\nDefaultImporter:\n  externalObjects: {}\n");
        File.WriteAllText(Path.Combine(cleanRoot, "Assets", "Scenes", "Main.unity"), "%YAML 1.1\n");
        File.WriteAllText(
            Path.Combine(cleanRoot, "Assets", "Scenes", "Main.unity.meta"),
            "fileFormatVersion: 2\nguid: 22222222222222222222222222222222\nDefaultImporter:\n  externalObjects: {}\n");

        var clean = ProjectIndex.Scan(cleanRoot);
        Check("clean project has no issues", clean.Issues.Count == 0);
        Check("clean project is reference safe", clean.IsReferenceSafe);
        Check("clean project counts one asset", clean.AssetCount == 1);
    }
    finally
    {
        Directory.Delete(cleanRoot, recursive: true);
    }
}
finally
{
    Directory.Delete(root, recursive: true);
}

Console.WriteLine();
Console.WriteLine(failures == 0 ? "managed self test passed" : $"{failures} checks failed");
return failures == 0 ? 0 : 1;
