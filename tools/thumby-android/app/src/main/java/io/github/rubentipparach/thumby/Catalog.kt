package io.github.rubentipparach.thumby

import org.json.JSONObject
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL

/** One game the site publishes a Thumby build of. */
data class ThumbyGame(val slug: String, val title: String, val commit: String) {
    override fun toString() = if (commit.isEmpty()) title else "$title   ($commit)"
}

/**
 * The site's own manifest, builds.json, is the catalogue: the same file the
 * gallery is generated from. A game is listed when it says `thumby: true`,
 * and its binary is at uf2-thumby/<slug>.uf2 beside it, which is where the
 * publish job puts it. Nothing here knows any game by name, so a new Thumby
 * game shows up the first time CI publishes it.
 */
object Catalog {
    const val DEFAULT_SITE = "https://rubentipparach.github.io/pico-console-experiments/"

    fun normalise(site: String): String {
        val trimmed = site.trim()
        return if (trimmed.endsWith("/")) trimmed else "$trimmed/"
    }

    fun fetch(site: String): List<ThumbyGame> {
        // A unique query defeats the ten minute Pages cache, the same trick
        // the gallery uses, so a fresh deploy is listed straight away.
        val json = String(get(URL(normalise(site) + "builds.json?t=" + System.currentTimeMillis())))
        val games = JSONObject(json).getJSONArray("games")
        val out = ArrayList<ThumbyGame>()
        for (i in 0 until games.length()) {
            val g = games.getJSONObject(i)
            if (!g.optBoolean("thumby", false)) continue
            out.add(ThumbyGame(g.getString("slug"), g.optString("title", g.getString("slug")),
                               g.optString("commit", "")))
        }
        return out.sortedBy { it.title.lowercase() }
    }

    fun download(site: String, game: ThumbyGame): ByteArray {
        val v = if (game.commit.isEmpty()) System.currentTimeMillis().toString() else game.commit
        return get(URL(normalise(site) + "uf2-thumby/${game.slug}.uf2?v=$v"))
    }

    private fun get(url: URL): ByteArray {
        val c = url.openConnection() as HttpURLConnection
        c.connectTimeout = 15000
        c.readTimeout = 30000
        try {
            if (c.responseCode != 200) throw IOException("$url answered ${c.responseCode}")
            return c.inputStream.use { it.readBytes() }
        } finally {
            c.disconnect()
        }
    }
}
