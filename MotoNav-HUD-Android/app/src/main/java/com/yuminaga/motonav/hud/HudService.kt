package com.yuminaga.motonav.hud

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import android.os.PowerManager
import androidx.core.app.NotificationCompat

/**
 * 极简前台保活服务：锁屏/放兜里持续保持 BLE 连接与高德 SDK HUD 导航下发。
 */
class HudService : Service() {
    companion object {
        private const val CHANNEL_ID = "motonav_hud_running"
        private const val NOTIFY_ID = 101
        @Volatile var running = false
        @Volatile private var instance: HudService? = null

        fun start(context: Context) {
            val i = Intent(context, HudService::class.java)
            if (Build.VERSION.SDK_INT >= 26) context.startForegroundService(i)
            else context.startService(i)
        }

        fun updateWakeLock(holding: Boolean) {
            val s = instance ?: return
            val wl = s.wakeLock ?: return
            if (holding && !wl.isHeld) {
                runCatching { wl.acquire(6 * 60 * 60 * 1000L) }
            } else if (!holding && wl.isHeld) {
                runCatching { wl.release() }
            }
        }
    }

    private var wakeLock: PowerManager.WakeLock? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        createChannel()
        try {
            if (Build.VERSION.SDK_INT >= 29) {
                startForeground(
                    NOTIFY_ID, buildNotification(),
                    ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION or ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
                )
            } else {
                startForeground(NOTIFY_ID, buildNotification())
            }
        } catch (_: Exception) {
            stopSelf()
            return
        }
        running = true
        instance = this
        val pm = getSystemService(Context.POWER_SERVICE) as PowerManager
        wakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "MotoNavHud:nav").apply {
            setReferenceCounted(false)
        }
        HudBleLink.startAuto(this)
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int = START_STICKY

    override fun onDestroy() {
        running = false
        instance = null
        HudNavEngine.stop()
        HudBleLink.stopAuto()
        runCatching { if (wakeLock?.isHeld == true) wakeLock?.release() }
        wakeLock = null
        super.onDestroy()
    }

    private fun createChannel() {
        if (Build.VERSION.SDK_INT >= 26) {
            val ch = NotificationChannel(CHANNEL_ID, "MotoNav HUD 运行状态", NotificationManager.IMPORTANCE_LOW)
            ch.description = "保持圆屏 HUD 蓝牙连接与后台导航"
            (getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager).createNotificationChannel(ch)
        }
    }

    private fun buildNotification(): Notification {
        val open = PendingIntent.getActivity(
            this, 0,
            Intent(this, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),
            PendingIntent.FLAG_IMMUTABLE
        )
        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.ic_menu_compass)
            .setContentTitle("MotoNav HUD 运行中")
            .setContentText("正在向圆屏同步纯 HUD 导航数据")
            .setContentIntent(open)
            .setOngoing(true)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .build()
    }
}
