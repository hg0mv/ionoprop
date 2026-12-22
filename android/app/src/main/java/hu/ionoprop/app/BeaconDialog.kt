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

    private val tick = object : Runnable {
        override fun run() {
            engine.run({ engine.beaconsJson() }) { show(it) }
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

    private fun show(json: String) {
        if (dialog == null || json.isEmpty()) return
        val o = JSONObject(json)
        val left = o.optInt("left")
        val arr = o.optJSONArray("rows") ?: return
        for (i in 0 until minOf(arr.length(), rows.size)) {
            val r = arr.getJSONObject(i)
            beacons[i] = r.optInt("beacon", -1)
            val off = r.optInt("status") < 0
            val grade = r.optInt("grade")
            val main = if (off) Colors.DIM else Colors.TEXT
            val chance = when {
                off -> L.t("nem ad", "off air")
                grade <= 0 -> L.t("zárva", "closed")
                else -> "+".repeat(grade)
            }
            val chanceColor = when {
                off || grade <= 0 -> Colors.DIM
                grade >= 3 -> Colors.GOOD
                else -> Colors.WARN
            }
            val s = SpannableStringBuilder()
            s.span("%.3f  ".format(r.optInt("khz") / 1000.0), Colors.DIM)
            s.span(r.optString("call"), main)
            s.span("  ${r.optString("place")}   ", main)
            s.span(chance, chanceColor)
            val start = s.length
            s.span("\n${r.optInt("bearing")}° · ${r.optInt("dist")} ${r.optString("unit")} · " +
                   L.t("még $left s · utána ${r.optString("next")}", "$left s left · next ${r.optString("next")}"), Colors.DIM)
            s.setSpan(RelativeSizeSpan(0.8f), start, s.length, 0)
            rows[i].text = s
        }
        note.text = L.t(
            "Most ${o.optString("utc")} UTC (a telefon órája szerint). Koppintás: útvonal a térképen.\nÁllapot: ncdxf.org, naponta egyszer letöltve. A hallhatóság CW-re, a jeladó 100 W-jára és a saját antennádra számolt.",
            "Now ${o.optString("utc")} UTC (by the phone's clock). Tap: path on the map.\nStatus: ncdxf.org, downloaded once a day. Chance is for CW, the beacon's 100 W and your antenna.")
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
