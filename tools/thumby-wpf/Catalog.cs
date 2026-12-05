using System.Net.Http;
using System.Text.Json;

namespace ThumbyUploader;

public sealed record ThumbyGame(string Slug, string Title, string Commit)
{
    public override string ToString() =>
        string.IsNullOrEmpty(Commit) ? Title : $"{Title}   ({Commit})";
}

/// <summary>
/// The site's own builds.json is the catalogue, the same file the gallery is
/// generated from. A game is listed when it says <c>thumby: true</c>, and its
/// binary sits at uf2-thumby/&lt;slug&gt;.uf2 beside it. Nothing here names a
/// game, so a new Thumby game appears the first time CI publishes it.
/// </summary>
public static class Catalog
{
    public const string DefaultSite = "https://rubentipparach.github.io/pico-console-experiments/";

    private static readonly HttpClient Http = new() { Timeout = TimeSpan.FromSeconds(30) };

    public static string Normalise(string site)
    {
        var trimmed = site.Trim();
        return trimmed.EndsWith('/') ? trimmed : trimmed + "/";
    }

    public static async Task<List<ThumbyGame>> FetchAsync(string site)
    {
        // A unique query defeats the ten minute Pages cache, as the gallery does.
        var url = Normalise(site) + "builds.json?t=" + DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
        using var doc = JsonDocument.Parse(await Http.GetStringAsync(url));
        var games = new List<ThumbyGame>();
        foreach (var g in doc.RootElement.GetProperty("games").EnumerateArray())
        {
            if (!g.TryGetProperty("thumby", out var t) || t.ValueKind != JsonValueKind.True) continue;
            var slug = g.GetProperty("slug").GetString() ?? "";
            var title = g.TryGetProperty("title", out var n) ? n.GetString() ?? slug : slug;
            var commit = g.TryGetProperty("commit", out var c) ? c.GetString() ?? "" : "";
            games.Add(new ThumbyGame(slug, title, commit));
        }
        return games.OrderBy(g => g.Title, StringComparer.OrdinalIgnoreCase).ToList();
    }

    public static Task<byte[]> DownloadAsync(string site, ThumbyGame game)
    {
        var v = string.IsNullOrEmpty(game.Commit)
            ? DateTimeOffset.UtcNow.ToUnixTimeMilliseconds().ToString() : game.Commit;
        return Http.GetByteArrayAsync($"{Normalise(site)}uf2-thumby/{game.Slug}.uf2?v={v}");
    }
}
