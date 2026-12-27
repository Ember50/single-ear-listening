package com.singleear.listening

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import kotlinx.coroutines.delay
import androidx.compose.runtime.LaunchedEffect

@OptIn(ExperimentalMaterial3Api::class)
class MainActivity : ComponentActivity() {
    private val requiredPermissions: List<String>
        get() = buildList {
            add(Manifest.permission.RECORD_AUDIO)
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) add(Manifest.permission.BLUETOOTH_CONNECT)
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) add(Manifest.permission.POST_NOTIFICATIONS)
        }

    private val permissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        val missing = requiredPermissions.filter {
            ContextCompat.checkSelfPermission(this, it) != PackageManager.PERMISSION_GRANTED
        }
        if (missing.isNotEmpty()) permissionLauncher.launch(missing.toTypedArray())

        setContent {
            MaterialTheme {
                ListeningScreen()
            }
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ListeningScreen() {
    val context = LocalContext.current
    val prefs = remember { Preferences(context) }
    val router = remember { BluetoothRouter(context) }

    var config by remember { mutableStateOf(prefs.load()) }
    var running by remember { mutableStateOf(AudioController.isRunning) }
    var stats by remember { mutableStateOf(EngineStats()) }
    var btSummary by remember { mutableStateOf(router.summary()) }

    fun applyConfig(next: EngineConfig) {
        config = next
        prefs.save(next)
        if (running) AudioController.configure(next)
    }

    DisposableEffect(router) {
        router.onChanged = { btSummary = it }
        router.register()
        onDispose { router.unregister() }
    }

    LaunchedEffect(running) {
        while (running) {
            stats = AudioController.stats()
            delay(200L)
        }
    }

    Scaffold(topBar = { TopAppBar(title = { Text("单耳聆听 / Single-Ear Listening") }) }) { padding ->
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(padding)
                .padding(horizontal = 16.dp)
                .verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            Text(
                "将失聪侧方向的人声定向拾取、降噪后，只送入健听耳所戴的耳机。" +
                    "面对面交谈时请把手机放在说话人一侧，并关闭耳机透传（建议开启 ANC）以防啸叫。",
                style = MaterialTheme.typography.bodyMedium,
            )

            Button(
                onClick = {
                    if (running) {
                        ListeningService.stop(context)
                        running = false
                        stats = EngineStats()
                    } else {
                        ListeningService.start(context)
                        running = true
                    }
                },
                modifier = Modifier.fillMaxWidth(),
                colors = ButtonDefaults.buttonColors(
                    containerColor = if (running) MaterialTheme.colorScheme.error
                    else MaterialTheme.colorScheme.primary,
                ),
            ) {
                Text(if (running) "停止聆听" else "开始聆听")
            }

            Card(modifier = Modifier.fillMaxWidth()) {
                Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("失聪侧", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        FilterChip(
                            selected = config.deafSideLeft,
                            onClick = { applyConfig(config.copy(deafSideLeft = true)) },
                            label = { Text("左耳失聪 → 右耳听") },
                        )
                        FilterChip(
                            selected = !config.deafSideLeft,
                            onClick = { applyConfig(config.copy(deafSideLeft = false)) },
                            label = { Text("右耳失聪 → 左耳听") },
                        )
                    }
                }
            }

            Card(modifier = Modifier.fillMaxWidth()) {
                Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text("人声增强", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                    SliderRow("降噪强度", "${(config.noiseReduction * 100).toInt()}%",
                        config.noiseReduction, 0f..1f) {
                        applyConfig(config.copy(noiseReduction = it))
                    }
                    SliderRow("定向波束强度（双麦有效）", "${(config.beamStrength * 100).toInt()}%",
                        config.beamStrength, 0f..1f) {
                        applyConfig(config.copy(beamStrength = it))
                    }
                    SliderRow("输出增益", "${config.gainDb.toInt()} dB",
                        config.gainDb, -6f..18f) {
                        applyConfig(config.copy(gainDb = it))
                    }
                    SliderRow("波束延迟校准", "${config.beamDelaySamples} 采样",
                        config.beamDelaySamples.toFloat(), -16f..16f) {
                        applyConfig(config.copy(beamDelaySamples = it.toInt()))
                    }
                    SwitchRow("仅输出到健听耳", config.outputToHealthyEarOnly) {
                        applyConfig(config.copy(outputToHealthyEarOnly = it))
                    }
                    SwitchRow("人声门控（静音时压低底噪）", config.vadGate) {
                        applyConfig(config.copy(vadGate = it))
                    }
                    SwitchRow("互换左右输入通道（校准用）", config.swapInputChannels) {
                        applyConfig(config.copy(swapInputChannels = it))
                    }
                }
            }

            Card(modifier = Modifier.fillMaxWidth()) {
                Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("实时状态", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                    Meter("输入电平", stats.inputLevelPercent)
                    Meter("输出电平", stats.outputLevelPercent)
                    Text("人声概率: ${(stats.speechProb * 100).toInt()}% · 输入声道: ${stats.inputChannels}")
                    if (stats.duplicatedMono) {
                        Text("检测到左右声道同源（系统复制单声道），已自动回退为单路增强。",
                            color = MaterialTheme.colorScheme.error)
                    }
                    if (stats.status.isNotBlank()) {
                        Text(stats.status, style = MaterialTheme.typography.bodySmall)
                    }
                }
            }

            Card(
                modifier = Modifier.fillMaxWidth(),
                colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant),
            ) {
                Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text("蓝牙与设备诊断", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                    Text(btSummary.guidance)
                    if (btSummary.pairedNames.isNotEmpty()) {
                        Text("已配对: ${btSummary.pairedNames.joinToString("、")}")
                    }
                    Text("A2DP 输出: ${btSummary.hasA2dpOutput} · LE Audio 耳机: ${btSummary.hasBleHeadsetOutput} · " +
                        "BLE 输入声道: ${btSummary.maxBleInputChannels}",
                        style = MaterialTheme.typography.bodySmall)
                }
            }

            Text(
                "提示：荣耀 Earbuds 4 / 华为 FreeBuds 7i 的多麦克风在耳机固件内融合为单路上行，" +
                    "第三方应用无法分别读取左右耳麦；本应用使用手机未处理麦克风阵列进行患侧定向拾音。" +
                    "本应用非医疗器械，不能替代专业助听器。",
                style = MaterialTheme.typography.bodySmall,
            )
            Spacer(Modifier.height(24.dp))
        }
    }
}

@Composable
private fun SliderRow(
    label: String, valueText: String, value: Float, range: ClosedFloatingPointRange<Float>,
    onChange: (Float) -> Unit,
) {
    Column {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(label, style = MaterialTheme.typography.bodyMedium)
            Text(valueText, style = MaterialTheme.typography.bodySmall)
        }
        Slider(value = value, valueRange = range, onValueChange = onChange)
    }
}

@Composable
private fun SwitchRow(label: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween) {
        Text(label, style = MaterialTheme.typography.bodyMedium)
        Switch(checked = checked, onCheckedChange = onChange)
    }
}

@Composable
private fun Meter(label: String, percent: Int) {
    Column {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(label, style = MaterialTheme.typography.bodySmall)
            Text("$percent%", style = MaterialTheme.typography.bodySmall)
        }
        LinearProgressIndicator(progress = { percent / 100f }, modifier = Modifier.fillMaxWidth())
    }
}
