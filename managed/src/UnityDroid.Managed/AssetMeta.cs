using System.Text.RegularExpressions;

namespace UnityDroid.Managed;

/// <summary>The parts of a Unity <c>.meta</c> file that must survive a round trip.</summary>
public sealed partial record AssetMeta(string Path, string Guid, string? Importer)
{
    [GeneratedRegex(@"^guid:\s*(?<guid>\S+)\s*$", RegexOptions.Multiline)]
    private static partial Regex GuidLine();

    [GeneratedRegex(@"^(?<importer>[A-Za-z]+Importer):\s*$", RegexOptions.Multiline)]
    private static partial Regex ImporterLine();

    [GeneratedRegex("^[0-9a-f]{32}$")]
    private static partial Regex ValidGuid();

    public bool HasValidGuid => ValidGuid().IsMatch(Guid);

    /// <summary>
    /// Parses the metadata text. Only the first 8 KB are inspected, which is
    /// more than Unity writes for the header of any real importer block.
    /// </summary>
    public static AssetMeta? TryParse(string path, string text)
    {
        if (text.Length > 8192)
        {
            text = text[..8192];
        }
        var guidMatch = GuidLine().Match(text);
        if (!guidMatch.Success)
        {
            return null;
        }
        var importerMatch = ImporterLine().Match(text);
        return new AssetMeta(
            path,
            guidMatch.Groups["guid"].Value,
            importerMatch.Success ? importerMatch.Groups["importer"].Value : null);
    }
}
