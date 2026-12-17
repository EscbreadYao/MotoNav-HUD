package com.yuminaga.motonav.hud

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.view.inputmethod.EditorInfo
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity
import androidx.core.app.ActivityCompat
import java.util.Calendar

/**
 * MotoNav HUD 纯净主界面：
 * - 顶部：圆屏 BLE 状态灯 + 电量 + 重连/换屏 + 高德 Key 入口
 * - 核心：实时圆屏 HUD 同步看板（大转向箭头、距离、下一路名、车速、限速、红绿灯、车道、行程）
 * - 导航：摩托车/汽车切换 + 高德 POI 搜索 + 多路线选择 + 真实/模拟导航（支持 60/100/120 调速）
 * - 调节：圆屏亮度、角度微调、预判提前量、日/夜 HUD 配色、语音播报开关
 */
class MainActivity : AppCompatActivity() {

    private val uiHandler = Handler(Looper.getMainLooper())

    // 顶部状态视图
    private lateinit var bleDot: View
    private lateinit var bleStatusTv: TextView
    private lateinit var bleBatTv: TextView
    private lateinit var locTv: TextView

    // HUD 同步预览视图
    private lateinit var hudArrowTv: TextView
    private lateinit var hudDistTv: TextView
    private lateinit var hudRoadTv: TextView
    private lateinit var hudSpeedTv: TextView
    private lateinit var hudBadgeTv: TextView
    private lateinit var hudLaneTv: TextView
    private lateinit var hudBottomTv: TextView
    private lateinit var navCtrlBar: LinearLayout
    private lateinit var simSpeedBar: LinearLayout
    private val simBtns = HashMap<Int, TextView>()

    // 搜索与算路视图
    private lateinit var modeMotoBtn: TextView
    private lateinit var modeCarBtn: TextView
    private lateinit var searchEt: EditText
    private lateinit var searchResultBox: LinearLayout
    private lateinit var routeBox: LinearLayout
    private lateinit var startBar: LinearLayout

    // 调节区视图
    private lateinit var brightValTv: TextView
    private lateinit var degValTv: TextView
    private lateinit var nightBtn: TextView
    private lateinit var voiceBtn: TextView
    private val leadBtns = HashMap<Int, TextView>()

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()

    private fun rounded(color: Int, radiusDp: Int = 16, strokeColor: Int = 0, strokeDp: Int = 1) =
        GradientDrawable().apply {
            setColor(color)
            cornerRadius = dp(radiusDp).toFloat()
            if (strokeColor != 0) setStroke(dp(strokeDp), strokeColor)
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        HudBleLink.initPrefs(this)
        HudNavEngine.init(this)
        buildUi()

        HudNavEngine.onStateChanged = { refreshHud() }
        HudNavEngine.onRouteCalculated = { ok, msg ->
            Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()
            if (ok) renderRoutes()
            refreshHud()
        }

        requestNeededPermissions()
        if (!AmapKeys.isConfigured(this)) {
            startActivity(Intent(this, KeySetupActivity::class.java))
        }
    }

    override fun onResume() {
        super.onResume()
        if (hasCorePermissions() && !HudService.running) {
            HudService.start(this)
        }
        if (AmapKeys.isConfigured(this)) {
            HudNavEngine.startLocation(this)
        }
        refreshHud()
        uiHandler.removeCallbacks(pollTask)
        uiHandler.postDelayed(pollTask, 500L)
    }

    override fun onPause() {
        super.onPause()
        uiHandler.removeCallbacks(pollTask)
    }

    private val pollTask = object : Runnable {
        override fun run() {
            refreshHud()
            uiHandler.postDelayed(this, 500L)
        }
    }

    private fun requiredPermissions(): Array<String> {
        val list = ArrayList<String>()
        list += Manifest.permission.ACCESS_FINE_LOCATION
        list += Manifest.permission.ACCESS_COARSE_LOCATION
        if (Build.VERSION.SDK_INT >= 31) {
            list += Manifest.permission.BLUETOOTH_SCAN
            list += Manifest.permission.BLUETOOTH_CONNECT
        }
        if (Build.VERSION.SDK_INT >= 33) {
            list += Manifest.permission.POST_NOTIFICATIONS
        }
        return list.toTypedArray()
    }

    private fun hasCorePermissions(): Boolean {
        val locOk = ActivityCompat.checkSelfPermission(this, Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED
        val bleOk = if (Build.VERSION.SDK_INT >= 31) {
            ActivityCompat.checkSelfPermission(this, Manifest.permission.BLUETOOTH_SCAN) == PackageManager.PERMISSION_GRANTED &&
                ActivityCompat.checkSelfPermission(this, Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED
        } else true
        return locOk && bleOk
    }

    private fun requestNeededPermissions() {
        val missing = requiredPermissions().filter {
            ActivityCompat.checkSelfPermission(this, it) != PackageManager.PERMISSION_GRANTED
        }
        if (missing.isNotEmpty()) {
            ActivityCompat.requestPermissions(this, missing.toTypedArray(), 1001)
        } else if (!HudService.running) {
            HudService.start(this)
        }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (hasCorePermissions()) {
            if (!HudService.running) HudService.start(this)
            HudNavEngine.startLocation(this)
        }
    }

    // ==================== 界面构建 ====================

    private fun buildUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(0xFF090D14.toInt())
            setPadding(dp(16), dp(14), dp(16), dp(28))
        }

        // 1. 顶部栏：标题 + 圆屏状态灯 + Key 入口
        val topBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        val titleCol = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        titleCol.addView(TextView(this).apply {
            text = "MotoNav HUD"
            textSize = 21f
            setTextColor(Color.WHITE)
            typeface = Typeface.DEFAULT_BOLD
        })
        locTv = TextView(this).apply {
            text = "定位中…"
            textSize = 12f
            setTextColor(0xFF94A3B8.toInt())
        }
        titleCol.addView(locTv)
        topBar.addView(titleCol)

        topBar.addView(chipBtn("高德 Key", 0xFF162033.toInt(), 0xFF38BDF8.toInt()) {
            startActivity(Intent(this, KeySetupActivity::class.java))
        })
        root.addView(topBar)

        // 2. 圆屏 BLE 连接状态条
        val bleCard = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            background = rounded(0xFF111827.toInt(), 14, 0xFF1F2A3D.toInt())
            setPadding(dp(14), dp(11), dp(12), dp(11))
            layoutParams = lpTop(12)
        }
        bleDot = View(this).apply {
            background = rounded(0xFFF59E0B.toInt(), 6)
            layoutParams = LinearLayout.LayoutParams(dp(10), dp(10)).apply { rightMargin = dp(10) }
        }
        bleCard.addView(bleDot)
        bleStatusTv = TextView(this).apply {
            text = "未连接"
            textSize = 13f
            setTextColor(0xFFE2E8F0.toInt())
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        bleCard.addView(bleStatusTv)
        bleBatTv = TextView(this).apply {
            text = ""
            textSize = 12f
            setTextColor(0xFF4ADE80.toInt())
            setPadding(0, 0, dp(8), 0)
        }
        bleCard.addView(bleBatTv)
        bleCard.addView(chipBtn("重连", 0xFF1E293B.toInt(), 0xFFCBD5E1.toInt()) {
            HudBleLink.reconnectNow()
            refreshHud()
        })
        root.addView(bleCard)

        // 3. 实时圆屏 HUD 同步看板
        val hudCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = rounded(0xFF0D1524.toInt(), 20, 0xFF1E3A5F.toInt())
            setPadding(dp(18), dp(16), dp(18), dp(16))
            layoutParams = lpTop(12)
        }
        val hudMainRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        hudArrowTv = TextView(this).apply {
            text = "↑"
            textSize = 54f
            setTextColor(0xFF38BDF8.toInt())
            typeface = Typeface.DEFAULT_BOLD
            gravity = Gravity.CENTER
            layoutParams = LinearLayout.LayoutParams(dp(84), dp(84))
            background = rounded(0xFF112238.toInt(), 42, 0xFF1D4ED8.toInt())
        }
        hudMainRow.addView(hudArrowTv)

        val hudCenter = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), 0, dp(8), 0)
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        hudDistTv = TextView(this).apply {
            text = "待机 HUD"
            textSize = 30f
            setTextColor(Color.WHITE)
            typeface = Typeface.DEFAULT_BOLD
        }
        hudRoadTv = TextView(this).apply {
            text = "输入目的地开始纯 HUD 导航"
            textSize = 14f
            setTextColor(0xFF94A3B8.toInt())
            maxLines = 1
        }
        hudCenter.addView(hudDistTv)
        hudCenter.addView(hudRoadTv)
        hudMainRow.addView(hudCenter)

        val speedCol = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.END
        }
        hudSpeedTv = TextView(this).apply {
            text = "--"
            textSize = 28f
            setTextColor(0xFF4ADE80.toInt())
            typeface = Typeface.DEFAULT_BOLD
        }
        speedCol.addView(hudSpeedTv)
        speedCol.addView(TextView(this).apply {
            text = "km/h"
            textSize = 11f
            setTextColor(0xFF64748B.toInt())
        })
        hudMainRow.addView(speedCol)
        hudCard.addView(hudMainRow)

        hudBadgeTv = TextView(this).apply {
            text = ""
            textSize = 12f
            setTextColor(0xFFFBBF24.toInt())
            setPadding(0, dp(8), 0, 0)
            visibility = View.GONE
        }
        hudCard.addView(hudBadgeTv)

        hudLaneTv = TextView(this).apply {
            text = ""
            textSize = 15f
            setTextColor(0xFFE2E8F0.toInt())
            gravity = Gravity.CENTER
            background = rounded(0xFF132033.toInt(), 10)
            setPadding(dp(10), dp(6), dp(10), dp(6))
            layoutParams = lpTop(8)
            visibility = View.GONE
        }
        hudCard.addView(hudLaneTv)

        hudBottomTv = TextView(this).apply {
            text = "纯 HUD 模式 · 零底图高帧率"
            textSize = 12f
            setTextColor(0xFF94A3B8.toInt())
            setPadding(0, dp(10), 0, 0)
        }
        hudCard.addView(hudBottomTv)

        // 导航中控制条（结束导航 + 模拟速度 60/100/120）
        navCtrlBar = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = lpTop(12)
            visibility = View.GONE
        }
        simSpeedBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 0, 0, dp(8))
        }
        simSpeedBar.addView(TextView(this).apply {
            text = "模拟速度："
            textSize = 12f
            setTextColor(0xFF94A3B8.toInt())
        })
        for (spd in intArrayOf(60, 100, 120)) {
            val b = chipBtn("${spd}km/h", 0xFF1E293B.toInt(), Color.WHITE) {
                HudNavEngine.setSimSpeed(spd)
                refreshHud()
            }
            (b.layoutParams as? LinearLayout.LayoutParams ?: LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
            )).apply { leftMargin = dp(6); b.layoutParams = this }
            simBtns[spd] = b
            simSpeedBar.addView(b)
        }
        navCtrlBar.addView(simSpeedBar)
        navCtrlBar.addView(fullBtn("结束 HUD 导航", 0xFFEF4444.toInt(), Color.WHITE) {
            HudNavEngine.stop()
        })
        hudCard.addView(navCtrlBar)
        root.addView(hudCard)

        // 4. 目的地搜索 & 算路卡片
        val searchCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = rounded(0xFF111827.toInt(), 16, 0xFF1F2A3D.toInt())
            setPadding(dp(14), dp(14), dp(14), dp(14))
            layoutParams = lpTop(12)
        }
        val modeRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        modeRow.addView(TextView(this).apply {
            text = "目的地导航"
            textSize = 15f
            setTextColor(Color.WHITE)
            typeface = Typeface.DEFAULT_BOLD
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        })
        modeMotoBtn = chipBtn("摩托车", 0xFF38BDF8.toInt(), 0xFF06121E.toInt()) {
            HudNavEngine.setMotoMode(true)
            refreshHud()
        }
        modeCarBtn = chipBtn("汽车", 0xFF1E293B.toInt(), 0xFF94A3B8.toInt()) {
            HudNavEngine.setMotoMode(false)
            refreshHud()
        }.apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { leftMargin = dp(6) }
        }
        modeRow.addView(modeMotoBtn)
        modeRow.addView(modeCarBtn)
        searchCard.addView(modeRow)

        val inputRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = lpTop(10)
        }
        searchEt = EditText(this).apply {
            hint = "输入目的地（高德搜索）"
            setHintTextColor(0xFF64748B.toInt())
            setTextColor(Color.WHITE)
            textSize = 14f
            isSingleLine = true
            imeOptions = EditorInfo.IME_ACTION_SEARCH
            background = rounded(0xFF0B111C.toInt(), 12, 0xFF334155.toInt())
            setPadding(dp(12), dp(10), dp(12), dp(10))
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
            setOnEditorActionListener { _, actionId, _ ->
                if (actionId == EditorInfo.IME_ACTION_SEARCH) {
                    doSearch()
                    true
                } else false
            }
        }
        inputRow.addView(searchEt)
        inputRow.addView(chipBtn("搜索", 0xFF38BDF8.toInt(), 0xFF06121E.toInt()) { doSearch() }.apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { leftMargin = dp(8) }
        })
        searchCard.addView(inputRow)

        searchResultBox = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = lpTop(8)
        }
        searchCard.addView(searchResultBox)

        routeBox = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = lpTop(8)
        }
        searchCard.addView(routeBox)

        startBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = lpTop(10)
            visibility = View.GONE
        }
        startBar.addView(fullBtn("开始导航", 0xFF22C55E.toInt(), 0xFF052E16.toInt()) {
            HudNavEngine.startNavigation(simulate = false)
        }.apply {
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
                .apply { rightMargin = dp(8) }
        })
        startBar.addView(fullBtn("模拟导航", 0xFF38BDF8.toInt(), 0xFF06121E.toInt()) {
            HudNavEngine.startNavigation(simulate = true)
        }.apply {
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        })
        searchCard.addView(startBar)
        root.addView(searchCard)

        // 5. 圆屏 HUD 快捷调节卡片
        val tuneCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = rounded(0xFF111827.toInt(), 16, 0xFF1F2A3D.toInt())
            setPadding(dp(14), dp(14), dp(14), dp(14))
            layoutParams = lpTop(12)
        }
        tuneCard.addView(TextView(this).apply {
            text = "圆屏 HUD 调节"
            textSize = 15f
            setTextColor(Color.WHITE)
            typeface = Typeface.DEFAULT_BOLD
        })

        // 亮度滑块
        val bRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = lpTop(12)
        }
        bRow.addView(TextView(this).apply {
            text = "亮度"
            textSize = 13f
            setTextColor(0xFF94A3B8.toInt())
        })
        brightValTv = TextView(this).apply {
            text = "${HudBleLink.brightness * 100 / 255}%"
            textSize = 13f
            setTextColor(Color.WHITE)
            gravity = Gravity.END
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        bRow.addView(brightValTv)
        tuneCard.addView(bRow)

        val seek = SeekBar(this).apply {
            max = 245
            progress = (HudBleLink.brightness - 10).coerceIn(0, 245)
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(sb: SeekBar?, p: Int, fromUser: Boolean) {
                    val v = p + 10
                    brightValTv.text = "${v * 100 / 255}%"
                    if (fromUser) HudBleLink.setBrightness(v)
                }
                override fun onStartTrackingTouch(sb: SeekBar?) {}
                override fun onStopTrackingTouch(sb: SeekBar?) {}
            })
        }
        tuneCard.addView(seek)

        // 圆屏角度调节
        val degRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = lpTop(12)
        }
        degValTv = TextView(this).apply {
            text = "角度 ${HudBleLink.screenDeg}°"
            textSize = 13f
            setTextColor(0xFF94A3B8.toInt())
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        degRow.addView(degValTv)
        for ((lbl, delta) in listOf("-1°" to -1, "+1°" to 1, "+90°" to 90, "归零" to 0)) {
            degRow.addView(chipBtn(lbl, 0xFF1E293B.toInt(), 0xFFE2E8F0.toInt()) {
                val next = if (delta == 0) 0 else HudBleLink.screenDeg + delta
                HudBleLink.setScreenDeg(next)
                refreshHud()
            }.apply {
                layoutParams = LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
                ).apply { leftMargin = dp(6) }
            })
        }
        tuneCard.addView(degRow)

        // 预判提前量
        val leadRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = lpTop(12)
        }
        leadRow.addView(TextView(this).apply {
            text = "路口预判"
            textSize = 13f
            setTextColor(0xFF94A3B8.toInt())
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        })
        for ((lbl, ms) in listOf("关" to 0, "0.3s" to 300, "0.6s" to 600)) {
            val b = chipBtn(lbl, 0xFF1E293B.toInt(), Color.WHITE) {
                HudNavEngine.setLeadMs(ms)
                refreshHud()
            }.apply {
                layoutParams = LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
                ).apply { leftMargin = dp(6) }
            }
            leadBtns[ms] = b
            leadRow.addView(b)
        }
        tuneCard.addView(leadRow)

        // 日夜配色 + 语音播报开关
        val toggleRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = lpTop(14)
        }
        nightBtn = fullBtn("日间配色", 0xFF1E293B.toInt(), Color.WHITE) {
            HudBleLink.setNightMode(!HudBleLink.nightMode)
            refreshHud()
        }.apply {
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
                .apply { rightMargin = dp(8) }
        }
        voiceBtn = fullBtn("语音播报：开", 0xFF1E293B.toInt(), Color.WHITE) {
            HudNavEngine.setVoiceEnabled(!HudNavEngine.voiceEnabled)
            refreshHud()
        }.apply {
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        toggleRow.addView(nightBtn)
        toggleRow.addView(voiceBtn)
        tuneCard.addView(toggleRow)

        root.addView(tuneCard)

        setContentView(ScrollView(this).apply {
            setBackgroundColor(0xFF090D14.toInt())
            addView(root)
        })
    }

    private fun doSearch() {
        val kw = searchEt.text.toString().trim()
        if (kw.isEmpty()) return
        searchResultBox.removeAllViews()
        searchResultBox.addView(TextView(this).apply {
            text = "正在搜索「$kw」…"
            textSize = 13f
            setTextColor(0xFF94A3B8.toInt())
            setPadding(dp(4), dp(6), dp(4), dp(6))
        })
        HudNavEngine.searchPoi(kw) { list, err ->
            searchResultBox.removeAllViews()
            if (err != null) {
                searchResultBox.addView(TextView(this).apply {
                    text = err
                    textSize = 13f
                    setTextColor(0xFFF87171.toInt())
                    setPadding(dp(4), dp(6), dp(4), dp(6))
                })
                return@searchPoi
            }
            for (poi in list.take(6)) {
                val item = LinearLayout(this).apply {
                    orientation = LinearLayout.VERTICAL
                    background = rounded(0xFF0B111C.toInt(), 10, 0xFF1E293B.toInt())
                    setPadding(dp(12), dp(10), dp(12), dp(10))
                    layoutParams = lpTop(6)
                    setOnClickListener {
                        searchResultBox.removeAllViews()
                        searchEt.setText(poi.title)
                        HudNavEngine.calculateRoute(poi)
                    }
                }
                item.addView(TextView(this).apply {
                    text = poi.title
                    textSize = 14f
                    setTextColor(Color.WHITE)
                    typeface = Typeface.DEFAULT_BOLD
                })
                if (poi.snippet.isNotBlank()) {
                    item.addView(TextView(this).apply {
                        text = poi.snippet
                        textSize = 12f
                        setTextColor(0xFF64748B.toInt())
                    })
                }
                searchResultBox.addView(item)
            }
        }
    }

    private fun renderRoutes() {
        routeBox.removeAllViews()
        val opts = HudNavEngine.routeOptions
        startBar.visibility = if (opts.isNotEmpty() && !HudNavEngine.navActive) View.VISIBLE else View.GONE
        for (opt in opts) {
            val selected = opt.id == HudNavEngine.selectedRouteId
            val km = "%.1f km".format(opt.lengthM / 1000.0)
            val mins = (opt.timeSec + 30) / 60
            val card = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                background = rounded(
                    if (selected) 0xFF11263F.toInt() else 0xFF0B111C.toInt(),
                    12,
                    if (selected) 0xFF38BDF8.toInt() else 0xFF1E293B.toInt()
                )
                setPadding(dp(12), dp(10), dp(12), dp(10))
                layoutParams = lpTop(6)
                setOnClickListener {
                    HudNavEngine.selectRoute(opt.id)
                    renderRoutes()
                }
            }
            val left = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
            }
            left.addView(TextView(this).apply {
                text = "${opt.label} · ${mins}分钟"
                textSize = 14f
                setTextColor(if (selected) 0xFF38BDF8.toInt() else Color.WHITE)
                typeface = Typeface.DEFAULT_BOLD
            })
            left.addView(TextView(this).apply {
                text = "$km · ${opt.lights}个红绿灯"
                textSize = 12f
                setTextColor(0xFF94A3B8.toInt())
            })
            card.addView(left)
            routeBox.addView(card)
        }
    }

    private fun refreshHud() {
        locTv.text = HudNavEngine.locStatus
        bleStatusTv.text = HudBleLink.status
        bleBatTv.text = HudBleLink.screenBattery
        bleDot.background = rounded(
            when {
                HudBleLink.isConnected() -> 0xFF22C55E.toInt()
                HudBleLink.status.contains("正在") -> 0xFFF59E0B.toInt()
                else -> 0xFF64748B.toInt()
            }, 6
        )

        // 模式高亮
        modeMotoBtn.background = rounded(if (HudNavEngine.motoMode) 0xFF38BDF8.toInt() else 0xFF1E293B.toInt(), 10)
        modeMotoBtn.setTextColor(if (HudNavEngine.motoMode) 0xFF06121E.toInt() else 0xFF94A3B8.toInt())
        modeCarBtn.background = rounded(if (!HudNavEngine.motoMode) 0xFF38BDF8.toInt() else 0xFF1E293B.toInt(), 10)
        modeCarBtn.setTextColor(if (!HudNavEngine.motoMode) 0xFF06121E.toInt() else 0xFF94A3B8.toInt())

        // HUD 同步看板
        if (HudNavEngine.navActive) {
            navCtrlBar.visibility = View.VISIBLE
            startBar.visibility = View.GONE
            simSpeedBar.visibility = if (HudNavEngine.isSimulating) View.VISIBLE else View.GONE
            for ((spd, btn) in simBtns) {
                val active = HudNavEngine.simSpeedKmh == spd
                btn.background = rounded(if (active) 0xFF38BDF8.toInt() else 0xFF1E293B.toInt(), 10)
                btn.setTextColor(if (active) 0xFF06121E.toInt() else 0xFFCBD5E1.toInt())
            }

            hudArrowTv.text = dirArrow(HudNavEngine.uiDir)
            hudDistTv.text = when {
                HudNavEngine.uiArrived -> "已到达"
                HudNavEngine.uiDist >= 1000 -> "%.1f km".format(HudNavEngine.uiDist / 1000.0)
                HudNavEngine.uiDist >= 0 -> "${HudNavEngine.uiDist} m"
                else -> "准备中…"
            }
            hudRoadTv.text = when {
                HudNavEngine.uiArrived -> HudNavEngine.destName
                HudNavEngine.uiNextRoad.isNotBlank() -> "进入 ${HudNavEngine.uiNextRoad}"
                HudNavEngine.uiCurRoad.isNotBlank() -> "沿 ${HudNavEngine.uiCurRoad} 行驶"
                else -> HudNavEngine.stateHint
            }
            hudSpeedTv.text = if (HudNavEngine.uiSpeed >= 0) "${HudNavEngine.uiSpeed}" else "0"

            val badges = ArrayList<String>()
            if (HudNavEngine.uiCamLimit > 0) badges += "⚠ 限速 ${HudNavEngine.uiCamLimit} (${HudNavEngine.uiCamDist}m)"
            if (HudNavEngine.uiLightDist >= 0) badges += "🚦 前方红绿灯 ${HudNavEngine.uiLightDist}m"
            if (HudNavEngine.uiRerouting) badges += "↻ 偏航重算中"
            if (HudNavEngine.uiGpsWeak) badges += "📡 GPS 信号弱"
            hudBadgeTv.visibility = if (badges.isNotEmpty()) View.VISIBLE else View.GONE
            hudBadgeTv.text = badges.joinToString("   ")

            if (HudNavEngine.uiLanes.isNotEmpty()) {
                hudLaneTv.visibility = View.VISIBLE
                hudLaneTv.text = formatLanes(HudNavEngine.uiLanes)
            } else {
                hudLaneTv.visibility = View.GONE
            }

            val rm = HudNavEngine.uiRemainM
            val kmStr = if (rm >= 1000) "%.1fkm".format(rm / 1000.0) else "${rm}m"
            val cal = Calendar.getInstance().apply { add(Calendar.SECOND, HudNavEngine.uiRemainS) }
            val eta = "%02d:%02d".format(cal.get(Calendar.HOUR_OF_DAY), cal.get(Calendar.MINUTE))
            hudBottomTv.text = "剩余 $kmStr · 预计 $eta 到达 · ${HudNavEngine.uiLights} 个红绿灯"
        } else {
            navCtrlBar.visibility = View.GONE
            startBar.visibility = if (HudNavEngine.routeOptions.isNotEmpty()) View.VISIBLE else View.GONE
            hudArrowTv.text = "↑"
            hudDistTv.text = "纯 HUD 待机"
            hudRoadTv.text = HudNavEngine.stateHint
            hudSpeedTv.text = "--"
            hudBadgeTv.visibility = View.GONE
            hudLaneTv.visibility = View.GONE
            hudBottomTv.text = "已锁定圆屏纯 HUD 模式（无底图、零冗余）"
        }

        // 调节区同步
        degValTv.text = "角度 ${HudBleLink.screenDeg}°"
        nightBtn.text = if (HudBleLink.nightMode) "夜间 HUD 配色" else "日间 HUD 配色"
        nightBtn.background = rounded(if (HudBleLink.nightMode) 0xFF312E81.toInt() else 0xFF1E293B.toInt(), 12)
        voiceBtn.text = if (HudNavEngine.voiceEnabled) "语音播报：开" else "语音播报：关"
        voiceBtn.background = rounded(if (HudNavEngine.voiceEnabled) 0xFF0F3D3E.toInt() else 0xFF1E293B.toInt(), 12)
        for ((ms, btn) in leadBtns) {
            val active = HudNavEngine.leadMs == ms
            btn.background = rounded(if (active) 0xFF38BDF8.toInt() else 0xFF1E293B.toInt(), 10)
            btn.setTextColor(if (active) 0xFF06121E.toInt() else 0xFFCBD5E1.toInt())
        }
    }

    private fun dirArrow(dir: String): String = when (dir) {
        "L" -> "↰"
        "R" -> "↱"
        "SL" -> "↖"
        "SR" -> "↗"
        "U" -> "↶"
        "A" -> "🏁"
        else -> "↑"
    }

    private fun formatLanes(lanes: IntArray): String {
        val sb = StringBuilder()
        val count = lanes.size / 2
        for (i in 0 until count) {
            val bg = lanes[i * 2]
            val fr = lanes[i * 2 + 1]
            val code = if (fr != 15) fr else bg
            val sym = when (code) {
                0 -> "↑"; 1 -> "←"; 2 -> "↖"; 3 -> "→"; 4 -> "↗"; 5 -> "↶"; else -> "↑"
            }
            if (i > 0) sb.append("  ")
            if (fr != 15) sb.append("[").append(sym).append("]") else sb.append(sym)
        }
        return sb.toString()
    }

    private fun lpTop(topDp: Int) = LinearLayout.LayoutParams(
        LinearLayout.LayoutParams.MATCH_PARENT,
        LinearLayout.LayoutParams.WRAP_CONTENT
    ).apply { topMargin = dp(topDp) }

    private fun chipBtn(label: String, bg: Int, fg: Int, onClick: () -> Unit) = TextView(this).apply {
        text = label
        textSize = 12f
        setTextColor(fg)
        typeface = Typeface.DEFAULT_BOLD
        background = rounded(bg, 10)
        setPadding(dp(11), dp(7), dp(11), dp(7))
        setOnClickListener { onClick() }
    }

    private fun fullBtn(label: String, bg: Int, fg: Int, onClick: () -> Unit) = TextView(this).apply {
        text = label
        textSize = 14f
        setTextColor(fg)
        typeface = Typeface.DEFAULT_BOLD
        gravity = Gravity.CENTER
        background = rounded(bg, 12)
        setPadding(0, dp(12), 0, dp(12))
        setOnClickListener { onClick() }
    }
}
