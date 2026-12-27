package com.singleear.listening

import android.content.Context

class Preferences(context: Context) {
    private val prefs = context.getSharedPreferences("single_ear_prefs", Context.MODE_PRIVATE)

    fun load(): EngineConfig = EngineConfig(
        deafSideLeft = prefs.getBoolean("deafSideLeft", true),
        swapInputChannels = prefs.getBoolean("swapInputChannels", false),
        outputToHealthyEarOnly = prefs.getBoolean("outputToHealthyEarOnly", true),
        noiseReduction = prefs.getFloat("noiseReduction", 0.85f),
        beamStrength = prefs.getFloat("beamStrength", 0.70f),
        beamDelaySamples = prefs.getInt("beamDelaySamples", 6),
        gainDb = prefs.getFloat("gainDb", 6f),
        vadGate = prefs.getBoolean("vadGate", true),
    )

    fun save(config: EngineConfig) {
        prefs.edit()
            .putBoolean("deafSideLeft", config.deafSideLeft)
            .putBoolean("swapInputChannels", config.swapInputChannels)
            .putBoolean("outputToHealthyEarOnly", config.outputToHealthyEarOnly)
            .putFloat("noiseReduction", config.noiseReduction)
            .putFloat("beamStrength", config.beamStrength)
            .putInt("beamDelaySamples", config.beamDelaySamples)
            .putFloat("gainDb", config.gainDb)
            .putBoolean("vadGate", config.vadGate)
            .apply()
    }
}
