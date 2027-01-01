package hu.ionoprop.app

import java.net.InetSocketAddress
import java.net.Socket

/**
 * A Reverse Beacon Network telnet-folyama saját szálon. Csak a saját
 * hívójel valamelyik részét tartalmazó sorok mennek tovább (a pontos egyezést a C-mag
 * nézi). Hiba vagy hosszú csend után újracsatlakozik; amíg nem jön adat, az
 * RBN kérésére minden próba előtt kétszer annyit vár. A visszahívások a saját
 * szálon jönnek.
 */
class RbnClient(
    private val call: String,
    private val onLine: (String) -> Unit,
    private val onState: (State) -> Unit,
    private val host: String = "telnet.reversebeacon.net",
    private val port: Int = 7000,
    private val silenceMs: Int = 120_000,
    private val retryMs: Long = 30_000,
    private val maxRetryMs: Long = 600_000
) {
    enum class State { CONNECTING, LIVE, ERROR }

    /** a megnyitás óta kapott "DX de" sorok (bármely hívójelé): látszik, hogy jön-e adat */
    @Volatile var received = 0
        private set

    /** ennyit vár az újrapróbálás előtt (az ERROR állapothoz) */
    @Volatile var retryInMs = retryMs
        private set
    private var nextRetryMs = retryMs

    @Volatile private var stopped = false
    @Volatile private var socket: Socket? = null
    // csak előszűrő (a pontos egyezést a C-mag nézi): a hívójel bármelyik része,
    // az üzemmód-toldalékok (rbn.c, modifier) nélkül
    private val parts = call.split('/').filterNot {
        it.length <= 1 || it.uppercase() in setOf("MM", "AM", "LH", "QRP", "QRPP")
    }
    private val thread = Thread({ loop() }, "rbn").apply { isDaemon = true }

    fun start() = thread.start()

    fun stop() {
        stopped = true
        thread.interrupt()
        // a lezárás hálózati művelet, a UI szálon nem szabad
        val s = socket ?: return
        Thread { close(s) }.start()
    }

    private fun loop() {
        while (!stopped) {
            state(State.CONNECTING)
            val s = Socket()
            try {
                socket = s
                if (stopped) break
                s.connect(InetSocketAddress(host, port), 15_000)
                s.soTimeout = silenceMs
                read(s)
            } catch (e: Exception) {
                // a hibát az állapotsor jelzi
            } finally {
                close(s)
            }
            if (stopped) break
            retryInMs = nextRetryMs
            nextRetryMs = minOf(nextRetryMs * 2, maxRetryMs)
            state(State.ERROR)
            try {
                Thread.sleep(retryInMs)
            } catch (e: InterruptedException) {
                break
            }
        }
    }

    /** a kapcsolat végéig olvas */
    private fun read(s: Socket) {
        val input = s.getInputStream()
        val buf = ByteArray(4096)
        val line = StringBuilder()
        var loggedIn = false
        while (!stopped) {
            val n = input.read(buf)
            if (n < 0) return
            for (i in 0 until n) {
                val c = (buf[i].toInt() and 0xff).toChar()
                if (c != '\n') {
                    if (c != '\r' && line.length < 256) line.append(c)
                    continue
                }
                if (!loggedIn && line.contains("call:", ignoreCase = true)) {
                    login(s)
                    loggedIn = true
                } else if (loggedIn && line.startsWith("DX de ")) {
                    received++
                    nextRetryMs = retryMs   // jön adat: a kapcsolat jó
                    if (!stopped && parts.any { line.contains(it, ignoreCase = true) }) onLine(line.toString())
                }
                line.setLength(0)
            }
            // a hívójelet kérő sor végén nincs soremelés
            if (!loggedIn && line.contains("call:", ignoreCase = true)) {
                login(s)
                line.setLength(0)
                loggedIn = true
            }
        }
    }

    private fun login(s: Socket) {
        s.getOutputStream().apply {
            write("$call\r\n".toByteArray(Charsets.US_ASCII))
            flush()
        }
        state(State.LIVE)
    }

    private fun state(s: State) {
        if (!stopped) onState(s)
    }

    private fun close(s: Socket) {
        try {
            s.close()
        } catch (e: Exception) {
            // már mindegy
        }
    }
}
