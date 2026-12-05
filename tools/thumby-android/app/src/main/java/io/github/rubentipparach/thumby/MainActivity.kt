package io.github.rubentipparach.thumby

import android.app.Activity
import android.app.AlertDialog
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbManager
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.text.InputType
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView

/**
 * One screen: what is plugged in, the Thumby games the site publishes, and a
 * log. Tap a game and it is downloaded and flashed; if the Thumby is running
 * a game rather than sitting in its bootloader, it is asked to reboot into
 * the bootloader first and the flash carries on when it reappears.
 */
class MainActivity : Activity() {

    private lateinit var usb: UsbManager
    private lateinit var status: TextView
    private lateinit var rebootButton: Button
    private lateinit var siteField: EditText
    private lateinit var list: ListView
    private lateinit var progress: ProgressBar
    private lateinit var log: TextView
    private lateinit var logScroll: ScrollView
    private val main = Handler(Looper.getMainLooper())
    private val games = ArrayList<ThumbyGame>()
    private lateinit var adapter: ArrayAdapter<ThumbyGame>

    /** Waiting for a bootloader to appear, or for permission to use it. */
    private var pending: Pair<String, Uf2Image>? = null
    private var busy = false

    companion object {
        private const val ACTION_PERMISSION = "io.github.rubentipparach.thumby.USB_PERMISSION"
        private const val PICK_FILE = 1
        private const val PREFS = "thumby"
    }

    private val receiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            when (intent.action) {
                ACTION_PERMISSION -> {
                    if (!intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false)) {
                        say("USB permission refused")
                        pending = null
                    }
                    refreshDevice()
                }
                UsbManager.ACTION_USB_DEVICE_ATTACHED, UsbManager.ACTION_USB_DEVICE_DETACHED ->
                    refreshDevice()
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        usb = getSystemService(Context.USB_SERVICE) as UsbManager
        buildUi()

        val filter = IntentFilter().apply {
            addAction(ACTION_PERMISSION)
            addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED)
            addAction(UsbManager.ACTION_USB_DEVICE_DETACHED)
        }
        if (Build.VERSION.SDK_INT >= 33) {
            registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED)
        } else {
            registerReceiver(receiver, filter)
        }
        refreshDevice()
        loadCatalog()
    }

    override fun onDestroy() {
        unregisterReceiver(receiver)
        super.onDestroy()
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        refreshDevice()
    }

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()

    private fun buildUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(16), dp(16), dp(16))
        }
        status = TextView(this).apply { textSize = 16f }
        rebootButton = Button(this).apply {
            text = "Restart into bootloader"
            visibility = View.GONE
            setOnClickListener { rebootRunning() }
        }
        val siteRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        siteField = EditText(this).apply {
            setSingleLine()
            inputType = InputType.TYPE_TEXT_VARIATION_URI
            textSize = 13f
            setText(getSharedPreferences(PREFS, MODE_PRIVATE).getString("site", Catalog.DEFAULT_SITE))
        }
        val refresh = Button(this).apply { text = "Refresh"; setOnClickListener { loadCatalog() } }
        siteRow.addView(siteField, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
        siteRow.addView(refresh)

        adapter = ArrayAdapter(this, android.R.layout.simple_list_item_1, games)
        list = ListView(this).apply {
            adapter = this@MainActivity.adapter
            setOnItemClickListener { _, _, position, _ -> confirmGame(games[position]) }
        }
        val pick = Button(this).apply {
            text = "Flash a .uf2 file"
            setOnClickListener {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = "*/*"
                }
                startActivityForResult(intent, PICK_FILE)
            }
        }
        progress = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply {
            max = 100
        }
        log = TextView(this).apply { textSize = 12f; setTextIsSelectable(true) }
        logScroll = ScrollView(this).apply { addView(log) }

        root.addView(status)
        root.addView(rebootButton)
        root.addView(siteRow)
        root.addView(list, LinearLayout.LayoutParams(MATCH_PARENT, 0, 1f))
        root.addView(pick)
        root.addView(progress, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
        root.addView(logScroll, LinearLayout.LayoutParams(MATCH_PARENT, dp(120)))
        setContentView(root)
    }

    private fun say(line: String) {
        main.post {
            log.append(line + "\n")
            logScroll.post { logScroll.fullScroll(View.FOCUS_DOWN) }
        }
    }

    private fun site(): String {
        val site = Catalog.normalise(siteField.text.toString())
        getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString("site", site).apply()
        return site
    }

    private fun loadCatalog() {
        val site = site()
        say("reading $site")
        Thread {
            try {
                val found = Catalog.fetch(site)
                main.post {
                    games.clear()
                    games.addAll(found)
                    adapter.notifyDataSetChanged()
                }
                say(if (found.isEmpty()) "the site publishes no Thumby games yet" else "${found.size} Thumby game(s)")
            } catch (e: Exception) {
                say("could not read the site: ${e.message}")
            }
        }.start()
    }

    private fun bootsel(): UsbDevice? = usb.deviceList.values.firstOrNull { Rp2040Usb.isBootsel(it) }
    private fun running(): UsbDevice? = usb.deviceList.values.firstOrNull { Rp2040Usb.isRunning(it) }

    private fun refreshDevice() {
        main.post {
            val boot = bootsel()
            val run = running()
            rebootButton.visibility = if (run != null && boot == null) View.VISIBLE else View.GONE
            status.text = when {
                boot != null -> "Thumby bootloader connected."
                run != null -> "A Thumby game is running. Pick a game and it restarts into the bootloader by itself."
                else -> "No Thumby. Plug it in with an OTG cable. If it is running stock firmware, " +
                    "switch it off, hold down on the d-pad, and switch it on."
            }
            if (boot != null && pending != null && !busy) startFlash(boot)
        }
    }

    private fun rebootRunning() {
        val device = running() ?: return
        if (!usb.hasPermission(device)) {
            askPermission(device)
            return
        }
        try {
            say("asking the Thumby to restart into its bootloader")
            Rp2040Usb.rebootToBootsel(usb, device)
        } catch (e: Exception) {
            say("restart failed: ${e.message}")
        }
    }

    private fun askPermission(device: UsbDevice) {
        val intent = Intent(ACTION_PERMISSION).setPackage(packageName)
        val flags = if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0
        usb.requestPermission(device, PendingIntent.getBroadcast(this, 0, intent, flags))
    }

    private fun confirmGame(game: ThumbyGame) {
        if (busy) return
        AlertDialog.Builder(this)
            .setTitle("Put ${game.title} on the Thumby?")
            .setMessage("This replaces whatever the Thumby runs now, including its stock firmware.")
            .setPositiveButton("Flash") { _, _ -> downloadAndFlash(game) }
            .setNegativeButton("Cancel", null)
            .show()
    }

    private fun downloadAndFlash(game: ThumbyGame) {
        val site = site()
        say("downloading ${game.title}")
        Thread {
            try {
                val image = Uf2Image.parse(Catalog.download(site, game))
                say("${image.byteCount / 1024} KB to write")
                queue(game.title, image)
            } catch (e: Exception) {
                say("download failed: ${e.message}")
            }
        }.start()
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != PICK_FILE || resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        Thread {
            try {
                val bytes = contentResolver.openInputStream(uri)!!.use { it.readBytes() }
                queue(uri.lastPathSegment ?: "file", Uf2Image.parse(bytes))
            } catch (e: Exception) {
                say("that file cannot go on a Thumby: ${e.message}")
            }
        }.start()
    }

    private fun queue(name: String, image: Uf2Image) {
        main.post {
            pending = name to image
            val boot = bootsel()
            val run = running()
            when {
                boot != null -> startFlash(boot)
                run != null -> rebootRunning()
                else -> say("waiting for a Thumby in its bootloader")
            }
        }
    }

    private fun startFlash(device: UsbDevice) {
        val job = pending ?: return
        if (!usb.hasPermission(device)) {
            askPermission(device)
            return
        }
        pending = null
        busy = true
        say("flashing ${job.first}")
        Thread {
            try {
                Picoboot.open(usb, device).use { pico ->
                    pico.flash(job.second) { done, total, line ->
                        main.post { progress.progress = if (total == 0) 0 else done * 100 / total }
                        if (line.isNotEmpty()) say(line)
                    }
                }
                say("done: ${job.first} is on the Thumby")
            } catch (e: Exception) {
                say("flash failed: ${e.message}")
            } finally {
                main.post { busy = false }
            }
        }.start()
    }
}
