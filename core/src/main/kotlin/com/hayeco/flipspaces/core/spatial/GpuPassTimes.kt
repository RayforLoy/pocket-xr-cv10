package com.hayeco.flipspaces.core.spatial

import java.util.Locale

/**
 * 0.5.16: the GPU's own time for each pass of a Space frame,
 * from GL timer queries (EXT_disjoint_timer_query), next to the late draw's figure. The late draw
 * times a frame from the pose sample to its GPU fence. The two measurements cover different
 * intervals and are reported side by side.
 *
 * [passes] names the passes in the order they run ("prepare", "left eye", "right eye"). Each frame
 * whose results all came back is one [addFrame]. Disjoint frames and frames with a saturated
 * 32-bit query are counted apart and excluded from the timing distributions.
 */
class GpuPassTimes(val passes: List<String>, window: Int = 300) {
    private val each = passes.map { RollingStats(window) }
    private val total = RollingStats(window)

    var frames = 0L
        private set
    var disjoint = 0L
        private set
    var saturated = 0L
        private set

    /** Why there are no figures (no extension, queries failed); null while they come. */
    var unavailable: String? = null

    /** Unsigned 32-bit query results in ns, in [passes] order. A pass not run is 0. */
    fun addFrame(ns: LongArray) {
        if (ns.any { it == 0xFFFF_FFFFL }) {
            saturated++
            return
        }

        var sum = 0L
        for (i in passes.indices) {
            val v = ns.getOrElse(i) { 0L }.coerceAtLeast(0L)
            each[i].add(v / 1e6)
            sum += v
        }
        total.add(sum / 1e6)
        frames++
    }

    fun addDisjoint() {
        disjoint++
    }

    val totalP50Ms: Double get() = total.median()
    val totalP99Ms: Double get() = total.percentile(0.99)
    fun p50Ms(pass: Int): Double = each[pass].median()
    fun p99Ms(pass: Int): Double = each[pass].percentile(0.99)

    /**
     * Report the GPU queries and the separate late draw's pose-to-fence times.
     */
    fun line(drawP50Ms: Double?, drawP99Ms: Double?): String {
        unavailable?.let { return "gpu passes: no timer figures ($it)" }
        val excluded = "%d disjoint, %d saturated".format(Locale.ROOT, disjoint, saturated)
        if (total.count == 0) return "gpu passes: no valid results yet ($excluded)"
        val per = passes.indices.joinToString(", ") { "%s p50 %.2f p99 %.2f".format(Locale.ROOT, passes[it], p50Ms(it), p99Ms(it)) }
        val against = if (drawP50Ms != null && drawP99Ms != null) {
            "; the draw (pose to fence) p50 %.1f p99 %.1f ms".format(Locale.ROOT, drawP50Ms, drawP99Ms)
        } else {
            ""
        }
        return "gpu passes (timer queries): %s; all p50 %.2f p99 %.2f ms over %d frames (%s left out)%s".format(
            Locale.ROOT, per, totalP50Ms, totalP99Ms, total.count, excluded, against,
        )
    }

    fun clear() {
        each.forEach { it.clear() }
        total.clear()
    }
}
