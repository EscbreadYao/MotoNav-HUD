package com.yuminaga.motonav.hud

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import com.amap.api.location.AMapLocationClient
import com.amap.api.maps.MapsInitializer
import com.amap.api.navi.AMapNavi
import com.amap.api.navi.NaviSetting
import com.amap.api.services.core.ServiceSettings
import java.security.MessageDigest

/**
 * 高德开放平台 Android Key 管理与隐私合规初始化。
 * App 不内置任何 Key，用户填写后保存在本地，启动时统一注入高德定位/搜索/导航 SDK。
 */
object AmapKeys {
    private const val PREFS = "hud_keys"
    private const val K_AMAP = "amap_key"

    @Volatile var appliedKey: String = ""
        private set
    @Volatile var applyInfo: String = "未配置高德 Key"
        private set

    private fun prefs(c: Context) = c.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

    fun get(c: Context): String = prefs(c).getString(K_AMAP, "").orEmpty().trim()
    fun isConfigured(c: Context): Boolean = get(c).isNotEmpty()

    fun mask(k: String): String = when {
        k.isEmpty() -> "未填写"
        k.length <= 10 -> "已填写"
        else -> "${k.take(4)}…${k.takeLast(4)}"
    }

    /** 保存 Key（同步落盘，避免立即重启进程时 apply() 尚未写入磁盘），返回 true 表示 Key 发生变化 */
    fun save(c: Context, raw: String): Boolean {
        val k = raw.trim()
        prefs(c).edit().putString(K_AMAP, k).commit()
        return k != appliedKey
    }

    /** 统一声明高德隐私合规并注入 Key，需在任何高德 SDK 调用之前执行 */
    fun apply(c: Context) {
        val ctx = c.applicationContext
        runCatching { MapsInitializer.updatePrivacyShow(ctx, true, true) }
        runCatching { MapsInitializer.updatePrivacyAgree(ctx, true) }
        runCatching { AMapLocationClient.updatePrivacyShow(ctx, true, true) }
        runCatching { AMapLocationClient.updatePrivacyAgree(ctx, true) }
        runCatching { ServiceSettings.updatePrivacyShow(ctx, true, true) }
        runCatching { ServiceSettings.updatePrivacyAgree(ctx, true) }
        runCatching { NaviSetting.updatePrivacyShow(ctx, true, true) }
        runCatching { NaviSetting.updatePrivacyAgree(ctx, true) }

        val k = get(ctx)
        appliedKey = k
        if (k.isEmpty()) {
            applyInfo = "高德 Key 未填写"
            return
        }
        val ok = ArrayList<String>()
        val bad = ArrayList<String>()
        fun inject(name: String, block: () -> Unit) {
            try {
                block()
                ok += name
            } catch (e: Throwable) {
                bad += "$name(${e.javaClass.simpleName})"
            }
        }
        inject("地图") { MapsInitializer.setApiKey(k) }
        inject("定位") { AMapLocationClient.setApiKey(k) }
        inject("搜索") { ServiceSettings.getInstance().setApiKey(k) }
        inject("导航") { AMapNavi.setApiKey(ctx, k) }

        applyInfo = "高德 Key ${mask(k)}（已注入：${ok.joinToString("、")}）" +
            if (bad.isNotEmpty()) "，失败：${bad.joinToString("、")}" else ""
    }

    /** 读取当前 APK 签名 SHA1（AA:BB:...），用于高德控制台绑定 */
    fun signSha1(c: Context): String = try {
        val pm = c.packageManager
        val sigBytes = if (Build.VERSION.SDK_INT >= 28) {
            pm.getPackageInfo(c.packageName, PackageManager.GET_SIGNING_CERTIFICATES)
                .signingInfo?.apkContentsSigners?.firstOrNull()?.toByteArray()
        } else {
            @Suppress("DEPRECATION")
            pm.getPackageInfo(c.packageName, PackageManager.GET_SIGNATURES)
                .signatures?.firstOrNull()?.toByteArray()
        }
        if (sigBytes == null) "无法读取"
        else MessageDigest.getInstance("SHA1").digest(sigBytes)
            .joinToString(":") { "%02X".format(it) }
    } catch (e: Exception) {
        "读取失败（${e.message}）"
    }

    fun restartApp(activity: Activity) {
        val launch = activity.packageManager.getLaunchIntentForPackage(activity.packageName) ?: return
        activity.startActivity(Intent.makeRestartActivityTask(launch.component))
        Runtime.getRuntime().exit(0)
    }
}
