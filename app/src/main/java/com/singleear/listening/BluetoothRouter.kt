package com.singleear.listening

import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.Build

data class BluetoothSummary(
    val pairedNames: List<String> = emptyList(),
    val hasA2dpOutput: Boolean = false,
    val hasBleHeadsetOutput: Boolean = false,
    val maxBleInputChannels: Int = 0,
    val guidance: String = "",
)

class BluetoothRouter(private val context: Context) {
    private val audioManager = context.getSystemService(Context.AUDIO_SERVICE) as AudioManager
    private val bluetoothManager = context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager

    private val receiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            onChanged?.invoke(summary())
        }
    }

    var onChanged: ((BluetoothSummary) -> Unit)? = null

    fun register() {
        val filter = IntentFilter().apply {
            addAction(BluetoothDevice.ACTION_ACL_CONNECTED)
            addAction(BluetoothDevice.ACTION_ACL_DISCONNECTED)
            addAction(BluetoothAdapter.ACTION_STATE_CHANGED)
            addAction(AudioManager.ACTION_HEADSET_PLUG)
        }
        context.registerReceiver(receiver, filter)
        onChanged?.invoke(summary())
    }

    fun unregister() {
        runCatching { context.unregisterReceiver(receiver) }
    }

    /** 保持媒体输出模式，让 A2DP 高带宽播放不被 HFP 通话模式抢占 */
    fun prepareMediaOutput() {
        audioManager.mode = AudioManager.MODE_NORMAL
        audioManager.isSpeakerphoneOn = false
    }

    fun summary(): BluetoothSummary {
        val adapter = bluetoothManager.adapter
        val connected = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S &&
            context.checkSelfPermission(android.Manifest.permission.BLUETOOTH_CONNECT) ==
            android.content.pm.PackageManager.PERMISSION_GRANTED
        ) {
            adapter?.bondedDevices?.filter { device ->
                runCatching {
                    device.type == BluetoothDevice.DEVICE_TYPE_CLASSIC ||
                        device.type == BluetoothDevice.DEVICE_TYPE_DUAL ||
                        device.type == BluetoothDevice.DEVICE_TYPE_LE
                }.getOrDefault(false)
            }?.map { it.name ?: "未知设备" } ?: emptyList()
        } else emptyList()

        val outputs = audioManager.getDevices(AudioManager.GET_DEVICES_OUTPUTS)
        val hasA2dp = outputs.any { it.type == AudioDeviceInfo.TYPE_BLUETOOTH_A2DP }
        val hasBle = outputs.any { it.type == AudioDeviceInfo.TYPE_BLE_HEADSET }

        val inputs = audioManager.getDevices(AudioManager.GET_DEVICES_INPUTS)
        val bleInputChannels = inputs
            .filter { it.type == AudioDeviceInfo.TYPE_BLE_HEADSET }
            .maxOfOrNull { it.channelCounts.maxOrNull() ?: 1 } ?: 0

        val guidance = when {
            hasBle && bleInputChannels >= 2 ->
                "检测到 LE Audio 立体声耳机：将尝试双麦定向合并，并自动检测是否为复制单声道。"
            hasA2dp -> "检测到蓝牙耳机（A2DP 输出 + HFP 单声道上行）：使用手机未处理麦克风定向拾音，仅向健听耳回放。"
            else -> "未检测到蓝牙耳机：连接耳机后，声音将仅输出到健听耳一侧。"
        }
        return BluetoothSummary(pairedNames = connected, hasA2dpOutput = hasA2dp,
            hasBleHeadsetOutput = hasBle, maxBleInputChannels = bleInputChannels, guidance = guidance)
    }
}
