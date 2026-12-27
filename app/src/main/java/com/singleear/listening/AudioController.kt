package com.singleear.listening

import kotlin.math.roundToInt

data class EngineConfig(
    val deafSideLeft: Boolean = true,
    val swapInputChannels: Boolean = false,
    val outputToHealthyEarOnly: Boolean = true,
    val noiseReduction: Float = 0.85f,
    val beamStrength: Float = 0.70f,
    val beamDelaySamples: Int = 6,
    val gainDb: Float = 6f,
    val vadGate: Boolean = true,
)

data class EngineStats(
    val inputRms: Float = 0f,
    val outputRms: Float = 0f,
    val speechProb: Float = 0f,
    val identicalRatio: Float = 0f,
    val inputChannels: Int = 1,
    val framesProcessed: Int = 0,
    val inputUnderruns: Int = 0,
    val outputUnderruns: Int = 0,
    val status: String = "",
) {
    val inputLevelPercent: Int get() = (inputRms * 320f).roundToInt().coerceIn(0, 100)
    val outputLevelPercent: Int get() = (outputRms * 320f).roundToInt().coerceIn(0, 100)
    val duplicatedMono: Boolean get() = inputChannels >= 2 && identicalRatio > 0.995f && inputRms > 0.0005f
}

object AudioController {
    init {
        System.loadLibrary("singleear_engine")
    }

    @Volatile
    private var handle: Long = 0L
    private val lock = Any()

    val isRunning: Boolean get() = handle != 0L

    fun start(config: EngineConfig, preferredInputChannels: Int): Boolean = synchronized(lock) {
        if (handle == 0L) handle = nativeCreate()
        if (handle == 0L) return false
        configure(config)
        val ok = nativeStart(handle, preferredInputChannels)
        if (!ok) {
            nativeDestroy(handle)
            handle = 0L
        }
        ok
    }

    fun stop() = synchronized(lock) {
        if (handle != 0L) {
            nativeStop(handle)
            nativeDestroy(handle)
            handle = 0L
        }
    }

    fun configure(config: EngineConfig): Unit = synchronized(lock) {
        if (handle == 0L) return
        nativeConfigure(
            handle,
            config.deafSideLeft,
            config.swapInputChannels,
            config.outputToHealthyEarOnly,
            config.noiseReduction,
            config.beamStrength,
            config.beamDelaySamples,
            config.gainDb,
            config.vadGate,
        )
    }

    fun stats(): EngineStats = synchronized(lock) {
        if (handle == 0L) return EngineStats()
        val raw = nativeStats(handle) ?: return EngineStats()
        EngineStats(
            inputRms = raw.getOrElse(0) { 0f },
            outputRms = raw.getOrElse(1) { 0f },
            speechProb = raw.getOrElse(2) { 0f },
            identicalRatio = raw.getOrElse(3) { 0f },
            inputChannels = raw.getOrElse(4) { 1f }.toInt(),
            framesProcessed = raw.getOrElse(5) { 0f }.toInt(),
            inputUnderruns = raw.getOrElse(6) { 0f }.toInt(),
            outputUnderruns = raw.getOrElse(7) { 0f }.toInt(),
            status = nativeStatus(handle) ?: "",
        )
    }

    private external fun nativeCreate(): Long
    private external fun nativeDestroy(handle: Long)
    private external fun nativeStart(handle: Long, preferredInputChannels: Int): Boolean
    private external fun nativeStop(handle: Long)
    private external fun nativeConfigure(
        handle: Long,
        deafSideLeft: Boolean,
        swapInputChannels: Boolean,
        outputToHealthyEarOnly: Boolean,
        noiseReduction: Float,
        beamStrength: Float,
        beamDelaySamples: Int,
        gainDb: Float,
        vadGate: Boolean,
    )
    private external fun nativeStats(handle: Long): FloatArray?
    private external fun nativeStatus(handle: Long): String?
}
