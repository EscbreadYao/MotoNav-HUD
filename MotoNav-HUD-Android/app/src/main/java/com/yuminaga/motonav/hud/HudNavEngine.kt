package com.yuminaga.motonav.hud

import android.content.Context
import android.media.AudioAttributes
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.speech.tts.TextToSpeech
import android.util.Log
import com.amap.api.location.AMapLocation
import com.amap.api.location.AMapLocationClient
import com.amap.api.location.AMapLocationClientOption
import com.amap.api.navi.AMapNavi
import com.amap.api.navi.AMapNaviListener
import com.amap.api.navi.enums.NaviType
import com.amap.api.navi.model.AMapCalcRouteResult
import com.amap.api.navi.model.AMapLaneInfo
import com.amap.api.navi.model.AMapModelCross
import com.amap.api.navi.model.AMapNaviCameraInfo
import com.amap.api.navi.model.AMapNaviCross
import com.amap.api.navi.model.AMapNaviLocation
import com.amap.api.navi.model.AMapNaviPath
import com.amap.api.navi.model.AMapNaviRouteNotifyData
import com.amap.api.navi.model.AMapNaviTrafficFacilityInfo
import com.amap.api.navi.model.AMapServiceAreaInfo
import com.amap.api.navi.model.AimLessModeCongestionInfo
import com.amap.api.navi.model.AimLessModeStat
import com.amap.api.navi.model.NaviInfo
import com.amap.api.navi.model.NaviLatLng
import com.amap.api.services.core.LatLonPoint
import com.amap.api.services.core.PoiItem
import com.amap.api.services.poisearch.PoiResult
import com.amap.api.services.poisearch.PoiSearch
import java.util.Calendar
import java.util.Locale
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.roundToInt

/**
 * 纯 HUD 高德导航核心：
 * - 只负责：定位、POI 搜索、摩托车/汽车算路、真实/模拟导航、向圆屏发送纯 HUD 指令；
 * - 10Hz 按车速平滑外推距离与前方红绿灯距离，支持 0 / 300 / 600ms 预判提前量；
 * - 根据路线几何计算真实路口转弯角度；
 * - 电子眼按实时位置持续跟踪，驶过自动消失；
 * - 到达目的地自动补发 #O 行程统计 + #NA,1 到达触发。
 */
object HudNavEngine {
    private const val TAG = "MotoNavHudNav"
    private const val TICK_MS = 100L
    private const val MAX_PREDICT_S = 1.2
    private const val LIGHT_SHOW_M = 300
    private const val ROAD_MAX_W = 290
    private const val BOTTOM_MAX_W = 250

    data class RouteOption(
        val id: Int,
        val label: String,
        val lengthM: Int,
        val timeSec: Int,
        val lights: Int
    )

    data class PoiCandidate(
        val title: String,
        val snippet: String,
        val lat: Double,
        val lng: Double
    )

    // ---- 实时 HUD 状态（供主界面同步预览）----
    @Volatile var navActive = false
    @Volatile var isSimulating = false
    @Volatile var simSpeedKmh = 60
    @Volatile var motoMode = true              // 默认摩托车模式（避开高速/限行策略）
        private set
    @Volatile var voiceEnabled = true
        private set
    @Volatile var leadMs = 300                 // 预判提前量：0 / 300 / 600 ms
        private set

    @Volatile var myLat = Double.NaN
    @Volatile var myLng = Double.NaN
    @Volatile var myCity = ""
    @Volatile var locStatus = "定位中…"

    @Volatile var uiDir = ""
    @Volatile var uiAngle: Int? = null
    @Volatile var uiDist = -1
    @Volatile var uiNextRoad = ""
    @Volatile var uiCurRoad = ""
    @Volatile var uiRemainM = 0
    @Volatile var uiRemainS = 0
    @Volatile var uiLights = 0
    @Volatile var uiLightDist = -1
    @Volatile var uiSpeed = -1
    @Volatile var uiCamLimit = 0
    @Volatile var uiCamDist = 0
    @Volatile var uiLanes: IntArray = IntArray(0)
    @Volatile var uiRerouting = false
    @Volatile var uiGpsWeak = false
    @Volatile var uiArrived = false
    @Volatile var destName = ""
    @Volatile var routeOptions: List<RouteOption> = emptyList()
    @Volatile var selectedRouteId: Int = -1
    @Volatile var stateHint = "就绪"

    var onStateChanged: (() -> Unit)? = null
    var onRouteCalculated: ((Boolean, String) -> Unit)? = null

    private val handler = Handler(Looper.getMainLooper())
    private var appCtx: Context? = null
    private var navi: AMapNavi? = null
    private var locClient: AMapLocationClient? = null
    private var tts: TextToSpeech? = null
    private var ttsReady = false

    // 平滑外推与去重状态
    private var curDir = ""
    private var curAngle: Int? = null
    private var curStep = -1
    private var angleKey = ""
    private var baseDist = 0
    private var baseAt = 0L
    private var speedMps = 0.0
    private var lastUpdateAt = 0L
    private var shownDir = ""
    private var shownDist = -1
    private var lastSentNav = ""
    private var lastSpeedMsg = ""
    private var lastLaneMsg = ""
    private var lastCamMsg = ""
    private var lastTripMsg = ""
    private var lastLightMsg = ""
    private var lastRoadText = ""
    private var lastBottomText = ""
    private var lightBase = -1
    private var lightAt = 0L

    // 测速点跟踪
    private var camLimit = 0
    private var camLat = 0.0
    private var camLng = 0.0
    private var camMinDist = Int.MAX_VALUE
    private var lastCamAt = 0L

    // 行程统计（用于到达目的地 #O）
    private var tripStartAt = 0L
    private var tripMeters = 0.0
    private var tripMaxKmh = 0
    private var tripLat = Double.NaN
    private var tripLng = Double.NaN

    private fun now() = SystemClock.elapsedRealtime()
    private fun leadS() = leadMs / 1000.0
    private fun prefs() = appCtx?.getSharedPreferences("hud_nav", Context.MODE_PRIVATE)

    fun init(ctx: Context) {
        val c = ctx.applicationContext
        appCtx = c
        val p = prefs()
        if (p != null) {
            motoMode = p.getBoolean("moto_mode", true)
            voiceEnabled = p.getBoolean("voice_on", true)
            leadMs = p.getInt("lead_ms", 300).coerceIn(0, 600)
        }
        initTts(c)
        startLocation(c)
    }

    fun setMotoMode(on: Boolean) {
        motoMode = on
        prefs()?.edit()?.putBoolean("moto_mode", on)?.apply()
        notifyUi()
    }

    fun setVoiceEnabled(on: Boolean) {
        voiceEnabled = on
        prefs()?.edit()?.putBoolean("voice_on", on)?.apply()
        if (!on) runCatching { tts?.stop() }
        syncInnerVoice()
        notifyUi()
    }

    private fun syncInnerVoice() {
        // 若系统 TTS 不可用，自动启用高德 SDK 内置语音兜底；若系统 TTS 可用则关闭内置语音避免重音
        runCatching { navi?.setUseInnerVoice(voiceEnabled && !ttsReady, true) }
    }

    fun setLeadMs(ms: Int) {
        leadMs = ms.coerceIn(0, 600)
        prefs()?.edit()?.putInt("lead_ms", leadMs)?.apply()
        HudBleLink.send("#L$leadMs")
        notifyUi()
    }

    fun setSimSpeed(kmh: Int) {
        simSpeedKmh = kmh.coerceIn(30, 140)
        runCatching { navi?.setEmulatorNaviSpeed(simSpeedKmh) }
        notifyUi()
    }

    private fun initTts(ctx: Context) {
        if (tts != null) return
        try {
            tts = TextToSpeech(ctx) { st ->
                if (st == TextToSpeech.SUCCESS) {
                    runCatching {
                        tts?.setAudioAttributes(
                            AudioAttributes.Builder()
                                .setUsage(AudioAttributes.USAGE_ASSISTANCE_NAVIGATION_GUIDANCE)
                                .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH)
                                .build()
                        )
                    }
                    var r = tts?.setLanguage(Locale.SIMPLIFIED_CHINESE) ?: TextToSpeech.LANG_NOT_SUPPORTED
                    if (r == TextToSpeech.LANG_MISSING_DATA || r == TextToSpeech.LANG_NOT_SUPPORTED) {
                        r = tts?.setLanguage(Locale.CHINA) ?: TextToSpeech.LANG_NOT_SUPPORTED
                    }
                    ttsReady = r != TextToSpeech.LANG_MISSING_DATA && r != TextToSpeech.LANG_NOT_SUPPORTED
                    Log.i(TAG, "System TTS init ok, zhReady=$ttsReady (code=$r)")
                } else {
                    ttsReady = false
                    Log.w(TAG, "System TTS init failed (status=$st), fallback to AMap inner voice")
                }
                handler.post { syncInnerVoice() }
            }
        } catch (e: Throwable) {
            ttsReady = false
            Log.w(TAG, "System TTS exception: ${e.message}")
        }
    }

    private fun speak(text: String) {
        if (!voiceEnabled || !ttsReady || text.isBlank()) return
        runCatching { tts?.speak(text, TextToSpeech.QUEUE_FLUSH, null, "hud_${now()}") }
    }

    fun startLocation(ctx: Context) {
        if (!AmapKeys.isConfigured(ctx)) {
            locStatus = "请先配置高德 Key"
            return
        }
        if (locClient != null) return
        try {
            val client = AMapLocationClient(ctx.applicationContext)
            val opt = AMapLocationClientOption().apply {
                locationMode = AMapLocationClientOption.AMapLocationMode.Hight_Accuracy
                interval = 3000L
                isNeedAddress = true
                isOnceLocation = false
            }
            client.setLocationOption(opt)
            client.setLocationListener { loc: AMapLocation? ->
                if (loc == null) return@setLocationListener
                if (loc.errorCode == 0 && loc.latitude != 0.0 && loc.longitude != 0.0) {
                    myLat = loc.latitude
                    myLng = loc.longitude
                    if (!loc.city.isNullOrBlank()) myCity = loc.city
                    val addr = loc.aoiName?.takeIf { it.isNotBlank() }
                        ?: loc.street?.takeIf { it.isNotBlank() }
                        ?: loc.district?.takeIf { it.isNotBlank() }
                        ?: "已定位"
                    locStatus = "$myCity $addr".trim()
                    notifyUi()
                } else if (myLat.isNaN()) {
                    locStatus = "定位失败(${loc.errorCode})"
                    notifyUi()
                }
            }
            client.startLocation()
            locClient = client
        } catch (e: Throwable) {
            locStatus = "定位启动失败：${e.message}"
        }
    }

    /** 高德 POI 关键词搜索 */
    fun searchPoi(keyword: String, onResult: (List<PoiCandidate>, String?) -> Unit) {
        val ctx = appCtx ?: return
        if (!AmapKeys.isConfigured(ctx)) {
            onResult(emptyList(), "请先配置高德 Key")
            return
        }
        val kw = keyword.trim()
        if (kw.isEmpty()) {
            onResult(emptyList(), null)
            return
        }
        try {
            val query = PoiSearch.Query(kw, "", myCity)
            query.pageSize = 12
            query.pageNum = 1
            val search = PoiSearch(ctx, query)
            if (!myLat.isNaN() && !myLng.isNaN()) {
                search.bound = PoiSearch.SearchBound(LatLonPoint(myLat, myLng), 50000, true)
            }
            search.setOnPoiSearchListener(object : PoiSearch.OnPoiSearchListener {
                override fun onPoiSearched(result: PoiResult?, rCode: Int) {
                    handler.post {
                        if (rCode != 1000 || result == null) {
                            onResult(emptyList(), "搜索失败（错误码 $rCode，请检查高德 Key 与 SHA1）")
                            return@post
                        }
                        val list = result.pois.orEmpty().mapNotNull { item ->
                            val pt = item.latLonPoint ?: return@mapNotNull null
                            val addr = listOfNotNull(item.cityName, item.adName, item.snippet)
                                .filter { it.isNotBlank() }.distinct().joinToString(" ")
                            PoiCandidate(item.title ?: kw, addr, pt.latitude, pt.longitude)
                        }
                        onResult(list, if (list.isEmpty()) "未找到相关地点" else null)
                    }
                }

                override fun onPoiItemSearched(p0: PoiItem?, p1: Int) {}
            })
            search.searchPOIAsyn()
        } catch (e: Throwable) {
            handler.post { onResult(emptyList(), "搜索异常：${e.message}") }
        }
    }

    private fun ensureNavi(): AMapNavi? {
        val ctx = appCtx ?: return null
        if (!AmapKeys.isConfigured(ctx)) return null
        if (navi == null) {
            try {
                val n = AMapNavi.getInstance(ctx)
                n.setUseInnerVoice(voiceEnabled && !ttsReady, true)
                n.addAMapNaviListener(naviListener)
                navi = n
            } catch (e: Throwable) {
                Log.e(TAG, "AMapNavi init failed", e)
                return null
            }
        }
        return navi
    }

    /** 根据当前定位到目标点算路（支持摩托车 / 汽车） */
    fun calculateRoute(target: PoiCandidate) {
        val n = ensureNavi()
        if (n == null) {
            onRouteCalculated?.invoke(false, "高德导航引擎初始化失败，请检查高德 Key")
            return
        }
        if (myLat.isNaN() || myLng.isNaN()) {
            onRouteCalculated?.invoke(false, "尚未获取到当前定位，请稍等几秒再试")
            return
        }
        destName = target.title
        routeOptions = emptyList()
        selectedRouteId = -1
        stateHint = "正在规划路线…"
        notifyUi()

        val startList = listOf(NaviLatLng(myLat, myLng))
        val endList = listOf(NaviLatLng(target.lat, target.lng))
        // 摩托车模式：躲避拥堵 + 不走高速 + 避免收费；汽车模式：躲避拥堵 + 多路线
        val strategy = runCatching {
            if (motoMode) n.strategyConvert(true, true, true, false, true)
            else n.strategyConvert(true, false, false, false, true)
        }.getOrDefault(10)

        val ok = runCatching {
            n.calculateDriveRoute(startList, endList, null, strategy)
        }.getOrDefault(false)
        if (!ok) {
            stateHint = "发起算路失败"
            onRouteCalculated?.invoke(false, "发起算路失败，请检查网络或高德 Key")
            notifyUi()
        }
    }

    fun selectRoute(routeId: Int) {
        selectedRouteId = routeId
        runCatching { navi?.selectRouteId(routeId) }
        notifyUi()
    }

    /** 启动真实导航或模拟导航，并立刻同步圆屏进入纯 HUD 模式 */
    fun startNavigation(simulate: Boolean): Boolean {
        val n = ensureNavi() ?: return false
        if (selectedRouteId >= 0) runCatching { n.selectRouteId(selectedRouteId) }
        resetHudState()
        isSimulating = simulate
        navActive = true
        tripStartAt = now()
        stateHint = if (simulate) "模拟 HUD 导航中（${simSpeedKmh}km/h）" else "真实 HUD 导航中"
        HudService.updateWakeLock(true)
        HudBleLink.send("#m,0")
        HudBleLink.send("#NW,1")
        if (simulate) {
            runCatching { n.setEmulatorNaviSpeed(simSpeedKmh) }
        }
        val started = runCatching {
            n.startNavi(if (simulate) NaviType.EMULATOR else NaviType.GPS)
        }.getOrDefault(false)
        if (!started) {
            navActive = false
            isSimulating = false
            HudService.updateWakeLock(false)
            stateHint = "启动导航失败"
        } else {
            handler.removeCallbacks(tick)
            handler.postDelayed(tick, TICK_MS)
        }
        notifyUi()
        return started
    }

    fun stop() {
        handler.removeCallbacks(tick)
        runCatching { navi?.stopNavi() }
        runCatching { tts?.stop() }
        val wasActive = navActive
        resetHudState()
        navActive = false
        isSimulating = false
        stateHint = "就绪"
        HudService.updateWakeLock(false)
        if (wasActive) {
            HudBleLink.send("C")
            HudBleLink.sendImage(0, null)
            HudBleLink.sendImage(1, null)
        }
        notifyUi()
    }

    private fun resetHudState() {
        curDir = ""; curAngle = null; curStep = -1; angleKey = ""
        baseDist = 0; baseAt = 0L; speedMps = 0.0; lastUpdateAt = 0L
        shownDir = ""; shownDist = -1; lastSentNav = ""
        lastSpeedMsg = ""; lastLaneMsg = ""; lastCamMsg = ""
        lastTripMsg = ""; lastLightMsg = ""; lastRoadText = ""; lastBottomText = ""
        lightBase = -1; lightAt = 0L
        camLimit = 0; camLat = 0.0; camLng = 0.0; camMinDist = Int.MAX_VALUE; lastCamAt = 0L
        tripStartAt = 0L; tripMeters = 0.0; tripMaxKmh = 0; tripLat = Double.NaN; tripLng = Double.NaN

        uiDir = ""; uiAngle = null; uiDist = -1; uiNextRoad = ""; uiCurRoad = ""
        uiRemainM = 0; uiRemainS = 0; uiLights = 0; uiLightDist = -1
        uiSpeed = -1; uiCamLimit = 0; uiCamDist = 0; uiLanes = IntArray(0)
        uiRerouting = false; uiGpsWeak = false; uiArrived = false
    }

    // ---- 10Hz 平滑推算与电子眼跟踪 ----
    private val tick = object : Runnable {
        override fun run() {
            if (!navActive || uiArrived) return
            val elapsed = (now() - baseAt) / 1000.0
            if (speedMps > 0.5 && elapsed in 0.0..MAX_PREDICT_S && curDir.isNotEmpty()) {
                val est = max(0, (baseDist - speedMps * (elapsed + leadS())).roundToInt())
                pushNav(curDir, est, fromRealData = false)
                if (lightBase >= 0) {
                    val estLight = max(0, (lightBase - speedMps * ((now() - lightAt) / 1000.0 + leadS())).roundToInt())
                    pushLight(estLight)
                }
            }
            trackCamera()
            handler.postDelayed(this, TICK_MS)
        }
    }

    private fun pushNav(dir: String, dist: Int, fromRealData: Boolean) {
        if (dir.isEmpty()) return
        val rounded = if (dist >= 1000) ((dist + 50) / 100) * 100 else dist
        if (!fromRealData && dir == shownDir && rounded >= shownDist && shownDist >= 0) return
        if (dir == shownDir && rounded == shownDist) return
        shownDir = dir
        shownDist = rounded
        uiDir = dir
        uiDist = rounded
        val msg = if (curAngle != null && dir in setOf("L", "R", "SL", "SR")) {
            "$dir,$rounded,$curAngle"
        } else {
            "$dir,$rounded"
        }
        if (msg != lastSentNav) {
            lastSentNav = msg
            HudBleLink.send(msg)
        }
        notifyUi()
    }

    private fun pushLight(dist: Int) {
        val show = if (dist in 0..LIGHT_SHOW_M) dist else -1
        uiLightDist = show
        val msg = if (show >= 0) "#g,$show" else "#g"
        if (msg != lastLightMsg) {
            lastLightMsg = msg
            HudBleLink.send(msg)
        }
    }

    private fun trackCamera() {
        if (camLimit <= 0) return
        val t = now()
        if (t - lastCamAt > 90_000L) {
            clearCamera()
            return
        }
        if (myLat.isNaN() || myLng.isNaN() || camLat == 0.0) return
        val d = distMeters(myLat, myLng, camLat, camLng).roundToInt()
        if (d < camMinDist) camMinDist = d
        val range = ((uiSpeed.coerceAtLeast(0) / 3.6) * 20).toInt().coerceIn(500, 1000)
        // 驶过电子眼（先靠近到 60m 内又拉远 40m 以上）或超出提醒范围则清除
        if ((camMinDist < 60 && d > camMinDist + 40) || d > range + 200) {
            clearCamera()
            return
        }
        if (d <= range) {
            uiCamLimit = camLimit
            uiCamDist = d
            val rounded = if (d >= 100) (d / 10) * 10 else d
            val msg = "#k,$camLimit,$rounded"
            if (msg != lastCamMsg) {
                lastCamMsg = msg
                HudBleLink.send(msg)
            }
        }
    }

    private fun clearCamera() {
        camLimit = 0; camLat = 0.0; camLng = 0.0; camMinDist = Int.MAX_VALUE
        uiCamLimit = 0; uiCamDist = 0
        if (lastCamMsg != "#k") {
            lastCamMsg = "#k"
            HudBleLink.send("#k")
        }
    }

    private fun updateTexts(dir: String, curRoad: String, nextRoad: String, remainM: Int, remainS: Int, lights: Int) {
        val road = when {
            dir == "A" -> "前方为目的地"
            dir == "S" && curRoad.isNotBlank() -> "沿 $curRoad 直行"
            nextRoad.isNotBlank() -> "进入 $nextRoad"
            curRoad.isNotBlank() -> curRoad
            else -> ""
        }
        if (road != lastRoadText) {
            lastRoadText = road
            HudBleLink.sendImage(0, TextImage.render(road, ROAD_MAX_W, 26f, 18f))
        }

        val km = if (remainM >= 1000) "%.1fkm".format(remainM / 1000.0) else "${max(0, remainM)}m"
        val cal = Calendar.getInstance().apply { add(Calendar.SECOND, max(0, remainS)) }
        val eta = "%02d:%02d".format(cal.get(Calendar.HOUR_OF_DAY), cal.get(Calendar.MINUTE))
        val bottom = buildString {
            append("$km · ${eta}到达")
            if (lights > 0) append(" · ${lights}红绿灯")
        }
        if (bottom != lastBottomText) {
            lastBottomText = bottom
            HudBleLink.sendImage(1, TextImage.render(bottom, BOTTOM_MAX_W, 19f, 15f))
        }

        val trip = "#e,${max(0, remainM)},${cal.get(Calendar.HOUR_OF_DAY) * 100 + cal.get(Calendar.MINUTE)},${max(0, lights)}"
        if (trip != lastTripMsg) {
            lastTripMsg = trip
            HudBleLink.send(trip)
        }
    }

    private fun handleArrival() {
        if (!navActive || uiArrived) return
        uiArrived = true
        handler.removeCallbacks(tick)
        if (tripStartAt > 0L) {
            val mins = ((now() - tripStartAt) / 60_000L).toInt()
            HudBleLink.sendEvent("#O${tripMeters.roundToInt()}/$mins/$tripMaxKmh")
        }
        HudBleLink.send("A,0")
        HudBleLink.sendEvent("#NA,1")
        stateHint = "已到达目的地：$destName"
        speak("已到达目的地")
        HudService.updateWakeLock(false)
        notifyUi()
    }

    private fun notifyUi() {
        handler.post { onStateChanged?.invoke() }
    }

    // ---- 转向码、路口真实转弯角度、红绿灯距离工具 ----
    private fun iconToDir(icon: Int): String = when (icon) {
        2, 11 -> "L"
        3, 12 -> "R"
        4, 6 -> "SL"
        5, 7 -> "SR"
        8, 19 -> "U"
        15 -> "S"       // 到达前方：由 onArriveDestination 真正触发 A,0
        else -> "S"
    }

    private fun turnAngle(step: Int, dir: String): Int? {
        if (dir !in setOf("L", "R", "SL", "SR")) return null
        val fallback = when (dir) {
            "L" -> -90; "R" -> 90; "SL" -> -45; "SR" -> 45; else -> return null
        }
        return try {
            val steps = navi?.naviPath?.steps ?: return fallback
            if (step < 0 || step + 1 >= steps.size) return fallback
            val a = steps[step].coords ?: return fallback
            val b = steps[step + 1].coords ?: return fallback
            if (a.size < 2 || b.size < 2) return fallback
            val bIn = bearing(a[max(0, a.size - 2)], a.last())
            val bOut = bearing(b.first(), b[minOf(1, b.size - 1)])
            var diff = bOut - bIn
            while (diff > 180) diff -= 360
            while (diff < -180) diff += 360
            val absD = kotlin.math.abs(diff).roundToInt().coerceIn(25, 155)
            if (dir == "L" || dir == "SL") -absD else absD
        } catch (_: Throwable) {
            fallback
        }
    }

    private fun bearing(p1: NaviLatLng, p2: NaviLatLng): Double {
        val k = Math.PI / 180.0
        val x = (p2.longitude - p1.longitude) * cos((p1.latitude + p2.latitude) * 0.5 * k)
        val y = p2.latitude - p1.latitude
        return Math.toDegrees(atan2(x, y))
    }

    private fun distMeters(lat1: Double, lng1: Double, lat2: Double, lng2: Double): Double {
        val k = Math.PI / 180.0
        val dx = (lng2 - lng1) * cos((lat1 + lat2) * 0.5 * k) * 111_320.0
        val dy = (lat2 - lat1) * 111_320.0
        return hypot(dx, dy)
    }

    private fun nextLightDist(step: Int, curLink: Int, stepRemain: Int): Int {
        if (curLink < 0) return -1
        return try {
            val steps = navi?.naviPath?.steps ?: return -1
            if (step !in steps.indices) return -1
            var ls = steps[step].links ?: return -1
            if (curLink >= ls.size) return -1
            var after = 0
            for (k in curLink + 1 until ls.size) after += ls[k].length
            var acc = max(0, stepRemain - after)
            if (ls[curLink].trafficLights) return acc
            var s = step
            var k = curLink + 1
            while (acc <= 1000) {
                if (k >= ls.size) {
                    s++
                    if (s >= steps.size) return -1
                    ls = steps[s].links ?: return -1
                    k = 0
                    continue
                }
                acc += ls[k].length
                if (ls[k].trafficLights) return acc
                k++
            }
            -1
        } catch (_: Throwable) {
            -1
        }
    }

    // ---- 高德官方导航监听 ----
    private val naviListener = object : AMapNaviListener {
        override fun onCalculateRouteSuccess(result: AMapCalcRouteResult?) {
            handler.post {
                val ids = result?.routeid
                val paths = navi?.naviPaths
                val list = ArrayList<RouteOption>()
                if (ids != null && paths != null) {
                    ids.forEachIndexed { idx, id ->
                        val p: AMapNaviPath = paths[id] ?: return@forEachIndexed
                        val label = p.labels?.takeIf { it.isNotBlank() } ?: "方案 ${idx + 1}"
                        list += RouteOption(id, label, p.allLength, p.allTime, p.trafficLightCount)
                    }
                }
                routeOptions = list
                selectedRouteId = list.firstOrNull()?.id ?: -1
                if (selectedRouteId >= 0) runCatching { navi?.selectRouteId(selectedRouteId) }
                stateHint = if (list.isNotEmpty()) "已规划 ${list.size} 条路线，可开始 HUD 导航" else "未返回可用路线"
                onRouteCalculated?.invoke(list.isNotEmpty(), stateHint)
                notifyUi()
            }
        }

        override fun onCalculateRouteFailure(result: AMapCalcRouteResult?) {
            handler.post {
                val code = result?.errorCode ?: -1
                stateHint = "算路失败（错误码 $code）"
                onRouteCalculated?.invoke(false, "算路失败（错误码 $code，请检查网络与高德 Key）")
                notifyUi()
            }
        }

        override fun onNaviInfoUpdate(info: NaviInfo?) {
            if (info == null) return
            val icon = info.iconType
            val raw = info.curStepRetainDistance
            val step = info.curStep
            val curLink = info.curLink
            val nextRoad = info.nextRoadName ?: ""
            val curRoad = info.currentRoadName ?: ""
            val remainM = info.pathRetainDistance
            val remainS = info.pathRetainTime
            val lights = info.routeRemainLightCount
            handler.post {
                if (!navActive || uiArrived) return@post
                val t = now()
                if (lastUpdateAt != 0L) {
                    val gap = (t - lastUpdateAt) / 1000.0
                    if (step == curStep && gap in 0.2..5.0 && raw <= baseDist) {
                        val v = (baseDist - raw) / gap
                        if (v in 0.0..70.0) speedMps = if (speedMps == 0.0) v else speedMps * 0.5 + v * 0.5
                    }
                }
                lastUpdateAt = t
                if (uiRerouting) {
                    uiRerouting = false
                    HudBleLink.send("#y,0")
                }
                curDir = iconToDir(icon)
                val key = "${navi?.naviPath?.pathid}:$step:$icon"
                if (key != angleKey) {
                    angleKey = key
                    curAngle = turnAngle(step, curDir)
                }
                curStep = step
                baseDist = raw
                baseAt = t
                uiAngle = curAngle
                uiNextRoad = nextRoad
                uiCurRoad = curRoad
                uiRemainM = remainM
                uiRemainS = remainS
                uiLights = lights

                pushNav(curDir, max(0, (raw - speedMps * leadS()).roundToInt()), fromRealData = true)
                updateTexts(curDir, curRoad, nextRoad, remainM, remainS, lights)
                lightBase = nextLightDist(step, curLink, raw)
                lightAt = t
                pushLight(lightBase)
            }
        }

        override fun onLocationChange(loc: AMapNaviLocation?) {
            if (loc == null) return
            handler.post {
                val c = loc.coord
                if (c != null && c.latitude != 0.0 && c.longitude != 0.0) {
                    if (!tripLat.isNaN() && navActive && !uiArrived) {
                        val seg = distMeters(tripLat, tripLng, c.latitude, c.longitude)
                        if (seg in 0.5..300.0) tripMeters += seg
                    }
                    tripLat = c.latitude; tripLng = c.longitude
                    myLat = c.latitude; myLng = c.longitude
                }
                val kmh = loc.speed.roundToInt().coerceIn(0, 299)
                uiSpeed = kmh
                if (kmh > tripMaxKmh) tripMaxKmh = kmh
                if (kmh >= 2) speedMps = kmh / 3.6
                val msg = "#v,$kmh"
                if (msg != lastSpeedMsg) {
                    lastSpeedMsg = msg
                    HudBleLink.send(msg)
                }
                notifyUi()
            }
        }

        override fun showLaneInfo(laneInfo: AMapLaneInfo?) {
            if (laneInfo == null) return
            handler.post {
                val bg = laneInfo.backgroundLane ?: return@post
                val fr = laneInfo.frontLane ?: return@post
                val n = minOf(laneInfo.laneCount.takeIf { it > 0 } ?: bg.size, bg.size, fr.size, 8)
                val sb = StringBuilder("#j,")
                val arr = IntArray(n * 2)
                for (i in 0 until n) {
                    val b = bg[i].coerceIn(0, 15)
                    val f = if (fr[i] in 0..14) fr[i] else 15
                    arr[i * 2] = b
                    arr[i * 2 + 1] = f
                    sb.append(b.toString(16)).append(f.toString(16))
                }
                uiLanes = arr
                val msg = sb.toString()
                if (msg != lastLaneMsg) {
                    lastLaneMsg = msg
                    HudBleLink.send(msg)
                }
                notifyUi()
            }
        }

        override fun hideLaneInfo() {
            handler.post {
                uiLanes = IntArray(0)
                if (lastLaneMsg != "#j") {
                    lastLaneMsg = "#j"
                    HudBleLink.send("#j")
                }
                notifyUi()
            }
        }

        override fun updateCameraInfo(infos: Array<out AMapNaviCameraInfo>?) {
            if (infos.isNullOrEmpty()) return
            handler.post {
                val best = infos.filter { it.cameraSpeed > 0 && it.cameraDistance >= 0 }
                    .minByOrNull { it.cameraDistance } ?: return@post
                camLimit = best.cameraSpeed
                camLat = best.x
                camLng = best.y
                if (camLat < 10.0 && best.y > 10.0) {
                    // 高德部分版本 x=经度 y=纬度
                    camLat = best.y; camLng = best.x
                }
                camMinDist = best.cameraDistance
                lastCamAt = now()
                uiCamLimit = camLimit
                uiCamDist = best.cameraDistance
                val msg = "#k,$camLimit,${best.cameraDistance}"
                if (msg != lastCamMsg) {
                    lastCamMsg = msg
                    HudBleLink.send(msg)
                }
                notifyUi()
            }
        }

        override fun onReCalculateRouteForYaw() {
            handler.post {
                uiRerouting = true
                HudBleLink.send("#y,1")
                speak("您已偏航，正在重新规划路线")
                notifyUi()
            }
        }

        override fun onGpsSignalWeak(isWeak: Boolean) {
            handler.post {
                if (isSimulating) return@post
                uiGpsWeak = isWeak
                HudBleLink.send("#x,${if (isWeak) 1 else 0}")
                notifyUi()
            }
        }

        override fun onArriveDestination() {
            handler.post { handleArrival() }
        }

        override fun onEndEmulatorNavi() {
            handler.post { handleArrival() }
        }

        override fun onGetNavigationText(type: Int, text: String?) {
            if (!text.isNullOrBlank()) handler.post { speak(text) }
        }

        // ---- 其余接口占位 ----
        override fun onInitNaviFailure() {}
        override fun onInitNaviSuccess() {}
        override fun onStartNavi(type: Int) {}
        override fun onTrafficStatusUpdate() {}
        @Deprecated("Deprecated in SDK")
        override fun onGetNavigationText(text: String?) { if (!text.isNullOrBlank()) handler.post { speak(text) } }
        override fun onReCalculateRouteForTrafficJam() {}
        override fun onArrivedWayPoint(wayID: Int) {}
        override fun onGpsOpenStatus(enabled: Boolean) {}
        override fun updateIntervalCameraInfo(start: AMapNaviCameraInfo?, end: AMapNaviCameraInfo?, status: Int) {}
        override fun onServiceAreaUpdate(infos: Array<out AMapServiceAreaInfo>?) {}
        override fun showCross(cross: AMapNaviCross?) {}
        override fun hideCross() {}
        override fun showModeCross(cross: AMapModelCross?) {}
        override fun hideModeCross() {}
        @Deprecated("Deprecated in SDK")
        override fun showLaneInfo(laneInfos: Array<out AMapLaneInfo>?, bg: ByteArray?, fr: ByteArray?) {}
        @Deprecated("Deprecated in SDK")
        override fun onCalculateRouteSuccess(ids: IntArray?) {}
        @Deprecated("Deprecated in SDK")
        override fun onCalculateRouteFailure(errorInfo: Int) {}
        override fun notifyParallelRoad(parallelRoadType: Int) {}
        @Deprecated("Deprecated in SDK")
        override fun OnUpdateTrafficFacility(infos: Array<out AMapNaviTrafficFacilityInfo>?) {}
        @Deprecated("Deprecated in SDK")
        override fun OnUpdateTrafficFacility(info: AMapNaviTrafficFacilityInfo?) {}
        @Deprecated("Deprecated in SDK")
        override fun updateAimlessModeStatistics(stat: AimLessModeStat?) {}
        @Deprecated("Deprecated in SDK")
        override fun updateAimlessModeCongestionInfo(info: AimLessModeCongestionInfo?) {}
        override fun onPlayRing(type: Int) {}
        override fun onNaviRouteNotify(data: AMapNaviRouteNotifyData?) {}
    }
}
