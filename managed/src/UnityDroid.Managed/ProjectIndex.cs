namespace UnityDroid.Managed;

public sealed record ProjectIssue(string Code, string Severity, string Path, string Message);

/// <summary>
/// Read-only index of an on-disk Unity project, as the editor sees it.
/// </summary>
/// <remarks>
/// The index never writes. Editing is a separate concern: a component may only
/// save a file after the index has confirmed that the file's meta data exists
/// and that its GUID is unique, because a duplicate GUID silently breaks every
/// reference that points at either asset.
/// </remarks>
public sealed class ProjectIndex
{
    private static readonly HashSet<string> IgnoredNames = new(StringComparer.Ordinal)
    {
        "Library", "Temp", "Logs", "obj", "Obj", "UserSettings", ".git", ".vs", ".idea",
    };

    private readonly Dictionary<string, List<string>> _guids = new(StringComparer.OrdinalIgnoreCase);
    private readonly List<ProjectIssue> _issues = [];

    private ProjectIndex(string root)
    {
        Root = root;
    }

    public string Root { get; }

    public UnityVersion? EditorVersion { get; private set; }

    public IReadOnlyList<ProjectIssue> Issues => _issues;

    public IReadOnlyDictionary<string, IReadOnlyList<string>> GuidIndex =>
        _guids.ToDictionary(
            pair => pair.Key,
            pair => (IReadOnlyList<string>)pair.Value.AsReadOnly(),
            StringComparer.OrdinalIgnoreCase);

    public int AssetCount { get; private set; }

    public int FolderCount { get; private set; }

    public int MetaCount { get; private set; }

    public bool IsReferenceSafe =>
        !_issues.Any(issue => issue.Code is "missing_meta" or "duplicate_guid" or "invalid_guid");

    public static ProjectIndex Scan(string root)
    {
        var fullRoot = Path.GetFullPath(root);
        if (!Directory.Exists(fullRoot))
        {
            throw new DirectoryNotFoundException(fullRoot);
        }

        var index = new ProjectIndex(fullRoot);
        index.ReadVersion();
        var assets = Path.Combine(fullRoot, "Assets");
        if (!Directory.Exists(assets))
        {
            index._issues.Add(new ProjectIssue("missing_assets_directory", "error", "Assets", "Assets/ does not exist"));
            return index;
        }

        var metaFiles = new HashSet<string>(StringComparer.Ordinal);
        foreach (var meta in Directory.EnumerateFiles(assets, "*.meta", SearchOption.AllDirectories))
        {
            if (!IsIgnoredRelative(assets, meta))
            {
                metaFiles.Add(meta);
            }
        }

        foreach (var entry in EnumerateAssets(assets))
        {
            var relative = Relative(fullRoot, entry);
            if (Directory.Exists(entry))
            {
                index.FolderCount++;
            }
            else
            {
                index.AssetCount++;
            }
            if (!metaFiles.Contains(entry + ".meta"))
            {
                index._issues.Add(new ProjectIssue(
                    "missing_meta",
                    "error",
                    relative,
                    "asset has no .meta file; Unity will assign a new GUID and break references"));
            }
        }

        foreach (var metaFile in metaFiles.OrderBy(path => path, StringComparer.Ordinal))
        {
            var relative = Relative(fullRoot, metaFile);
            var expectedAsset = metaFile[..^".meta".Length];
            if (!File.Exists(expectedAsset) && !Directory.Exists(expectedAsset))
            {
                index._issues.Add(new ProjectIssue("orphan_meta", "warning", relative, "meta file has no matching asset"));
            }

            var text = File.ReadAllText(metaFile);
            var meta = AssetMeta.TryParse(relative, text);
            if (meta is null)
            {
                index._issues.Add(new ProjectIssue("missing_guid", "error", relative, "meta file has no guid field"));
                continue;
            }
            if (!meta.HasValidGuid)
            {
                index._issues.Add(new ProjectIssue(
                    "invalid_guid",
                    "error",
                    relative,
                    $"'{meta.Guid}' is not a 32-character lowercase hex GUID"));
                continue;
            }
            index.MetaCount++;
            if (!index._guids.TryGetValue(meta.Guid, out var owners))
            {
                owners = [];
                index._guids[meta.Guid] = owners;
            }
            owners.Add(relative);
        }

        foreach (var (guid, owners) in index._guids)
        {
            if (owners.Count > 1)
            {
                index._issues.Add(new ProjectIssue(
                    "duplicate_guid",
                    "error",
                    owners[0],
                    $"guid {guid} is also used by {string.Join(", ", owners.Skip(1))}"));
            }
        }

        index._issues.Sort((left, right) =>
        {
            var bySeverity = SeverityRank(left.Severity).CompareTo(SeverityRank(right.Severity));
            if (bySeverity != 0)
            {
                return bySeverity;
            }
            var byPath = string.CompareOrdinal(left.Path, right.Path);
            return byPath != 0 ? byPath : string.CompareOrdinal(left.Code, right.Code);
        });
        return index;
    }

    /// <summary>Resolves a GUID to the asset paths that own it.</summary>
    public IReadOnlyList<string> Resolve(string guid) =>
        _guids.TryGetValue(guid, out var owners) ? owners : [];

    private void ReadVersion()
    {
        var versionFile = Path.Combine(Root, "ProjectSettings", "ProjectVersion.txt");
        if (!File.Exists(versionFile))
        {
            _issues.Add(new ProjectIssue(
                "missing_project_version",
                "error",
                "ProjectSettings/ProjectVersion.txt",
                "the file that records the editor version is missing"));
            return;
        }
        foreach (var line in File.ReadAllLines(versionFile))
        {
            var trimmed = line.Trim();
            if (trimmed.StartsWith("m_EditorVersion:", StringComparison.Ordinal)
                && UnityVersion.TryParse(trimmed["m_EditorVersion:".Length..], out var version))
            {
                EditorVersion = version;
                return;
            }
        }
        _issues.Add(new ProjectIssue(
            "invalid_project_version",
            "error",
            "ProjectSettings/ProjectVersion.txt",
            "no parsable m_EditorVersion line"));
    }

    private static IEnumerable<string> EnumerateAssets(string assets)
    {
        foreach (var entry in Directory.EnumerateFileSystemEntries(assets).OrderBy(path => path, StringComparer.Ordinal))
        {
            var name = Path.GetFileName(entry);
            if (IgnoredNames.Contains(name) || name.StartsWith('.') || name.EndsWith('~'))
            {
                continue;
            }
            // A .meta file is the sidecar of another entry, never an asset in
            // its own right: counting it as one inflates the asset count and
            // reports a missing "x.meta.meta" on every project.
            if (name.EndsWith(".meta", StringComparison.Ordinal))
            {
                continue;
            }
            yield return entry;
            if (Directory.Exists(entry))
            {
                foreach (var child in EnumerateAssets(entry))
                {
                    yield return child;
                }
            }
        }
    }

    private static bool IsIgnoredRelative(string assets, string path)
    {
        var relative = Path.GetRelativePath(assets, path);
        return relative.Split(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)
            .Any(part => IgnoredNames.Contains(part) || part.StartsWith('.') || part.EndsWith('~'));
    }

    private static string Relative(string root, string path) =>
        Path.GetRelativePath(root, path).Replace(Path.DirectorySeparatorChar, '/');

    private static int SeverityRank(string severity) => severity switch
    {
        "error" => 0,
        "warning" => 1,
        _ => 2,
    };
}
