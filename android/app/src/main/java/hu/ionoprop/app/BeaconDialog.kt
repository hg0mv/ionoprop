package hu.ionoprop.app

import android.app.Activity
import android.app.AlertDialog
import android.os.Handler
import android.os.Looper
import android.text.SpannableStringBuilder
import android.text.style.ForegroundColorSpan
import android.text.style.RelativeSizeSpan
import android.view.ViewGroup
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import org.json.JSONObject

/** NCDXF jeladók: melyik szól most az öt sávon. Másodpercenként frissül. */
class BeaconDialog(
    private val activity: Activity,
    private val engine: Engine,
    private val onPick: () -> Unit
) {
    private val ui = Handler(Looper.getMainLooper())
    private var dialog: AlertDialog? = null
    private val rows = ArrayList<TextView>()
    private val beacons = IntArray(BANDS) { -1 }
    private lateinit var note: TextView
    /** az app-mag adatai (esély, irány, táv) sávonként és jeladónként */
    private val details = HashMap<Int, JSONObject>()
    private var noteText = ""
    private var pending = false

    /* A menetrend azonnal, a UI szálon jön, így letöltés közben is pontos;
     * az esélyt az app-mag adja, amikor a közös szál ráér. */
    private val tick = object : Runnable {
        override fun run() {
            show()
            if (!pending) {
                pending = true
                engine.run({ engine.beaconsJson() }) { keep(it) }
            }
            // a következő egész másodperc elején
            ui.postDelayed(this, 1000 - System.currentTimeMillis() % 1000 + 20)
        }
    }

    fun open() {
        if (dialog != null) return
        val pad = (16 * activity.resources.displayMetrics.density).toInt()
        val box = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad / 2, pad, 0)
        }
        rows.clear()
        for (i in 0 until BANDS) {
            val tv = TextView(activity).apply {
                textSize = 15f
                setTextColor(Colors.TEXT)
                setPadding(0, pad / 2, 0, pad / 2)
                setOnClickListener { pick(i) }
            }
            rows.add(tv)
            box.addView(tv, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT))
        }
        note = TextView(activity).apply {
            textSize = 11f
            setTextColor(Colors.DIM)
            setPadding(0, pad / 2, 0, 0)
        }
        box.addView(note)
        details.clear()
        noteText = ""
        pending = false
        dialog = AlertDialog.Builder(activity)
            .setTitle(L.t("NCDXF jeladók – most szól", "NCDXF beacons – on air now"))
            .setView(ScrollView(activity).apply { addView(box) })
            .setPositiveButton("OK", null)
            .create()
            .apply {
                setOnDismissListener {
                    ui.removeCallbacks(tick)
                    dialog = null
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

    private fun pick(row: Int) {
        val b = beacons[row]
        if (b < 0) return
        engine.run({ engine.selectBeacon(b) }) { idx ->
            if (idx >= 0) {
                close()
                onPick()
            }
        }
    }

    private fun keep(json: String) {
        pending = false
        if (json.isEmpty()) return
        val o = JSONObject(json)
        noteText = o.optString("note")
        val arr = o.optJSONArray("rows") ?: return
        for (i in 0 until arr.length()) {
            val r = arr.getJSONObject(i)
            details[i * 100 + r.optInt("beacon")] = r
        }
        show()
    }

    private fun show() {
        if (dialog == null) return
        val o = JSONObject(String(Native.nSchedule() ?: return, Charsets.UTF_8))
        val left = o.optInt("left")
        val arr = o.optJSONArray("rows") ?: return
        for (i in 0 until minOf(arr.length(), rows.size)) {
            val r = arr.getJSONObject(i)
            val beacon = r.optInt("beacon", -1)
            beacons[i] = beacon
            val d = details[i * 100 + beacon]
            val off = d != null && d.optInt("status") < 0
            val grade = d?.optInt("grade") ?: 0
            val main = if (off) Colors.DIM else Colors.TEXT
            val chanceColor = when {
                off || grade <= 0 -> Colors.DIM
                grade >= 3 -> Colors.GOOD
                else -> Colors.WARN
            }
            val s = SpannableStringBuilder()
            s.span("%.3f  ".format(r.optInt("khz") / 1000.0), Colors.DIM)
            s.span(r.optString("call"), main)
            s.span("  ${r.optString("place")}   ", main)
            s.span(d?.optString("chance") ?: L.t("számolás…", "working…"), chanceColor)
            val start = s.length
            val where = if (d == null) "" else "${d.optInt("bearing")}° · ${d.optInt("dist")} ${d.optString("unit")} · "
            s.span("\n$where" + L.t("még $left s · utána ${r.optString("next")}", "$left s left · next ${r.optString("next")}"), Colors.DIM)
            s.setSpan(RelativeSizeSpan(0.8f), start, s.length, 0)
            rows[i].text = s
        }
        note.text = L.t(
            "Most ${o.optString("utc")} UTC (a telefon órája szerint). Koppintás: útvonal a térképen.\n",
            "Now ${o.optString("utc")} UTC (by the phone's clock). Tap: path on the map.\n") + noteText
    }

    private fun SpannableStringBuilder.span(text: String, color: Int) {
        val a = length
        append(text)
        setSpan(ForegroundColorSpan(color), a, length, 0)
    }

    companion object {
        private const val BANDS = 5
    }
}
