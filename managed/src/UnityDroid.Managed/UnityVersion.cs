using System.Globalization;
using System.Text.RegularExpressions;

namespace UnityDroid.Managed;

/// <summary>
/// A Unity editor version such as <c>2022.3.62f3</c>.
/// </summary>
/// <remarks>
/// The trailing letter is the release stream (a/b/f/p/x) and the digits after it
/// are the build revision, not a fourth semver field. Ordering therefore ranks
/// the stream before the revision, so <c>2022.3.62a1 &lt; 2022.3.62f1</c>.
/// </remarks>
public sealed partial record UnityVersion(int Major, int Minor, int Patch, char Stream = 'f', int Revision = 0)
    : IComparable<UnityVersion>
{
    [GeneratedRegex(@"^(?<major>\d{1,4})\.(?<minor>\d{1,3})\.(?<patch>\d{1,3})(?:(?<stream>[abcfpx])(?<revision>\d{1,6}))?$")]
    private static partial Regex VersionPattern();

    /// <summary>The <c>major.minor</c> series. Unity ships patches inside a line.</summary>
    public string Line => $"{Major}.{Minor}";

    public static UnityVersion Parse(string text)
    {
        if (!TryParse(text, out var version))
        {
            throw new FormatException($"Not a Unity version: '{text}'.");
        }
        return version;
    }

    public static bool TryParse(string? text, out UnityVersion version)
    {
        version = default!;
        if (string.IsNullOrWhiteSpace(text))
        {
            return false;
        }
        var match = VersionPattern().Match(text.Trim());
        if (!match.Success)
        {
            return false;
        }
        version = new UnityVersion(
            int.Parse(match.Groups["major"].Value, CultureInfo.InvariantCulture),
            int.Parse(match.Groups["minor"].Value, CultureInfo.InvariantCulture),
            int.Parse(match.Groups["patch"].Value, CultureInfo.InvariantCulture),
            match.Groups["stream"].Success ? match.Groups["stream"].Value[0] : 'f',
            match.Groups["revision"].Success
                ? int.Parse(match.Groups["revision"].Value, CultureInfo.InvariantCulture)
                : 0);
        return true;
    }

    public bool SameLine(UnityVersion other) => Major == other.Major && Minor == other.Minor;

    private static int StreamRank(char stream) => stream switch
    {
        'a' => 0,
        'b' => 1,
        'f' => 2,
        'p' => 3,
        'x' => 4,
        _ => 0,
    };

    public int CompareTo(UnityVersion? other)
    {
        if (other is null)
        {
            return 1;
        }
        ReadOnlySpan<int> left = [Major, Minor, Patch, StreamRank(Stream), Revision];
        ReadOnlySpan<int> right = [other.Major, other.Minor, other.Patch, StreamRank(other.Stream), other.Revision];
        return left.SequenceCompareTo(right);
    }

    public override string ToString() => $"{Major}.{Minor}.{Patch}{Stream}{Revision}";
}
