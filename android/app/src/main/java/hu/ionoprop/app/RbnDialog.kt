package hu.ionoprop.app

import android.app.Activity
import android.app.AlertDialog
import android.os.Handler
import android.os.Looper
import android.text.SpannableStringBuilder
import android.text.style.ForegroundColorSpan
import android.text.style.RelativeSizeSpan
import android.view.WindowManager
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import org.json.JSONObject

/**
 * „Ki hall engem?”: a saját hívójel vételei a Reverse Beacon Networkben.
 * A kapcsolat az ablak bezárása után is él, a disconnect() bontja.
 */
class RbnDialog(
    private val activity: Activity,
    private val engine: Engine,
    private val onChangeCall: () -> Unit,
    private val onMap: () -> Unit
) {
    private val ui = Handler(Looper.getMainLooper())
    private var dialog: AlertDialog? = null
    private var list: TextView? = null
    private var status: TextView? = null
    private var client: RbnClient? = null
    private var state = RbnClient.State.CONNECTING

    private val tick = object : Runnable {
        override fun run() {
            showState()
            engine.run({ engine.rbnJson() }) { show(it) }
            ui.postDelayed(this, 5_000)
        }
    }

    /** él-e a kapcsolat (ekkor vannak a térképen RBN-vonalak) */
    val active get() = client != null

    fun open(call: String) {
        if (dialog != null) return
        engine.post {
            engine.rbnSetCall(call)
            engine.rbnShow(true)
            engine.rbnLoadNodes()
        }
        connect(call)

        val pad = (16 * activity.resources.displayMetrics.density).toInt()
        val st = text(13f, Colors.DIM)
        val rows = text(15f, Colors.TEXT)
        rows.setPadding(0, pad / 2, 0, pad / 2)
        val note = text(11f, Colors.DIM)
        note.text = L.t("A teljes RBN-folyam jön le: néhány MB óránként, versenyen több.",
                        "The whole RBN stream is downloaded: a few MB per hour, more during contests.")
        val box = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad / 2, pad, 0)
            addView(st)
            addView(rows)
            addView(note)
        }
        status = st
        list = rows
        showState()
        dialog = AlertDialog.Builder(activity)
            .setTitle(L.t("Ki hall engem? – $call", "Who hears me? – $call"))
            .setView(ScrollView(activity).apply { addView(box) })
            .setPositiveButton("OK", null)
            .setNeutralButton(L.t("Hívójel", "Callsign")) { _, _ -> onChangeCall() }
            .create()
            .apply {
                window?.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                setOnDismissListener {
                    ui.removeCallbacks(tick)
                    dialog = null
                    onMap()
                }
                show()
            }
        ui.post(tick)
    }

    fun close() {
        ui.removeCallbacks(tick)
        dialog?.dismiss()
        dialog = null
    }

    /** a kapcsolat bontása; a térképről a vonalak is eltűnnek */
    fun disconnect() {
        val c = client ?: return
        c.stop()
        client = null
        engine.post { engine.rbnShow(false) }
    }

    private fun connect(call: String) {
        if (client != null) return
        state = RbnClient.State.CONNECTING
        client = RbnClient(
            call,
            { line ->
                val t = System.currentTimeMillis() / 1000
                engine.post { engine.rbnLine(line, t) }
            },
            { s -> ui.post { state = s; showState() } }
        ).apply { start() }
    }

    private fun showState() {
        status?.text = when (state) {
            RbnClient.State.CONNECTING -> L.t("Reverse Beacon Network: kapcsolódás…", "Reverse Beacon Network: connecting…")
            RbnClient.State.LIVE -> (client?.received ?: 0).let { n ->
                L.t("Reverse Beacon Network: kapcsolódva – $n vétel érkezett (mindenkié)",
                    "Reverse Beacon Network: connected – $n spots received (all calls)")
            }
            RbnClient.State.ERROR -> ((client?.retryInMs ?: 30_000) / 1000).let { s ->
                L.t("Reverse Beacon Network: nincs kapcsolat – $s s múlva újra",
                    "Reverse Beacon Network: no connection – retrying in $s s")
            }
        }
    }

    private fun show(json: String) {
        if (dialog == null || json.isEmpty()) return
        val arr = JSONObject(json).optJSONArray("rows") ?: return
        val s = SpannableStringBuilder()
        var band = ""
        for (i in 0 until arr.length()) {
            val r = arr.getJSONObject(i)
            if (r.optString("band") != band) {
                band = r.optString("band")
                s.span(if (i == 0) "$band\n" else "\n$band\n", Colors.DIM)
            }
            s.span("${r.optString("spotter")}  ", Colors.TEXT)
            s.span("${r.optInt("snr")} dB  ", Colors.TEXT)
            val grade = r.optInt("grade")
            s.span(r.optString("chance"), when {
                grade >= 3 -> Colors.GOOD
                grade > 0 -> Colors.WARN
                else -> Colors.DIM
            })
            val start = s.length
            val where = if (r.has("dist")) "${r.optInt("bearing")}° · ${r.optInt("dist")} ${r.optString("unit")} · " else ""
            val age = r.optInt("age")
            s.span("\n$where%.1f kHz · ".format(r.optDouble("khz")) + L.t("$age perce", "$age min ago") + "\n", Colors.DIM)
            s.setSpan(RelativeSizeSpan(0.8f), start, s.length, 0)
        }
        if (arr.length() == 0) s.span(
            L.t("Adj CQ-t CW-ben; az ablak nyitása előtti vételek nem látszanak.",
                "Call CQ on CW; spots from before opening this window are not shown."), Colors.TEXT)
        list?.text = s
    }

    private fun text(size: Float, color: Int) = TextView(activity).apply {
        textSize = size
        setTextColor(color)
    }

    private fun SpannableStringBuilder.span(text: String, color: Int) {
        val a = length
        append(text)
        setSpan(ForegroundColorSpan(color), a, length, 0)
    }
}
