package com.yuminaga.motonav.hud

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelUuid
import android.os.SystemClock
import android.util.Log
import java.util.TimeZone
import java.util.UUID

/**
 * 极简纯 HUD 蓝牙链路（与 MotoNav 圆屏固件协议 100% 兼容）：
 * - 仅保留圆屏扫描/优先重连/配对验证 (U,1)/MTU 517 + 2M PHY/去重状态队列/slot 0&1 路名灰度图/2s 心跳；
 * - 握手验证通过后自动下发 #m,0 锁定圆屏纯 HUD 视图，彻底无底图/封面/歌词/OTA/来电冗余流量。
 */
@SuppressLint("MissingPermission")
object HudBleLink {
    private const val TAG = "MotoNavHudBLE"
    private val SERVICE_UUID: UUID = UUID.fromString("6e400001-b5a3-f393-e0a9-e50e24dcca9e")
    private val RX_UUID: UUID = UUID.fromString("6e400002-b5a3-f393-e0a9-e50e24dcca9e")
    private val TX_UUID: UUID = UUID.fromString("6e400003-b5a3-f393-e0a9-e50e24dcca9e")
    private val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

    private const val RETRY_MS = 2000L
    private const val SCAN_TIMEOUT_MS = 8000L
    private const val PREFER_MS = 1800L
    private const val HEARTBEAT_MS = 2000L
    private const val MAX_WRITE = 500
    private const val IMG_HEADER = 10

    @Volatile var status: String = "未连接"
    @Volatile var verified: Boolean = false
    @Volatile var screenName: String = ""
    @Volatile var screenBattery: String = ""
    @Volatile var mtu: Int = 23

    // HUD 显示偏好（持久化并在每次握手后自动重放）
    @Volatile var brightness: Int = 180
        private set
    @Volatile var screenDeg: Int = 0
        private set
    @Volatile var nightMode: Boolean = false
        private set

    private var appContext: Context? = null
    private var auto = false
    private var scanning = false
    private var ready = false
    private var gatt: BluetoothGatt? = null
    private var rxChar: BluetoothGattCharacteristic? = null
    private var scanCallback: ScanCallback? = null
    private var candidate: ScanResult? = null
    private var scanStartAt = 0L
    private var skipAddr = ""
    private var lastAddrCache: String? = null
    private val handler = Handler(Looper.getMainLooper())

    private class Out(val key: String?, var data: ByteArray)
    private val lock = Any()
    private val queue = ArrayDeque<Out>()
    private var writing = false
    private var writeStartedAt = 0L

    // 重连重放快照（只保留 HUD 相关状态 + slot 0/1 文字图）
    private val stateByKey = LinkedHashMap<String, String>()
    private val lastImg = arrayOfNulls<TextImage.Img>(2)
    private val imgSeq = IntArray(2)

    private fun prefs() = appContext?.getSharedPreferences("hud_ble", Context.MODE_PRIVATE)

    fun initPrefs(ctx: Context) {
        appContext = ctx.applicationContext
        val p = prefs() ?: return
        brightness = p.getInt("brightness", 180).coerceIn(10, 255)
        screenDeg = ((p.getInt("screen_deg", 0) % 360) + 360) % 360
        nightMode = p.getBoolean("night_mode", false)
    }

    fun isConnected(): Boolean = ready && verified

    fun startAuto(ctx: Context) {
        initPrefs(ctx)
        auto = true
        if (gatt == null && !scanning) connect()
        handler.removeCallbacks(heartbeat)
        handler.postDelayed(heartbeat, HEARTBEAT_MS)
    }

    fun stopAuto() {
        auto = false
        handler.removeCallbacks(heartbeat)
        handler.removeCallbacks(retryTask)
        stopScan()
        closeCurrent()
        status = "已断开"
    }

    fun reconnectNow() {
        skipAddr = ""
        handler.removeCallbacks(retryTask)
        stopScan()
        closeCurrent()
        connect()
    }

    fun switchScreen() {
        skipAddr = gatt?.device?.address ?: lastAddr()
        handler.removeCallbacks(retryTask)
        stopScan()
        closeCurrent()
        status = "正在寻找另一块圆屏…"
        connect()
    }

    fun setBrightness(v: Int) {
        brightness = v.coerceIn(10, 255)
        prefs()?.edit()?.putInt("brightness", brightness)?.apply()
        send("#b,$brightness")
    }

    fun setScreenDeg(deg: Int) {
        screenDeg = ((deg % 360) + 360) % 360
        prefs()?.edit()?.putInt("screen_deg", screenDeg)?.apply()
        send("#D$screenDeg")
    }

    fun setNightMode(night: Boolean) {
        nightMode = night
        prefs()?.edit()?.putBoolean("night_mode", night)?.apply()
        send("#n,${if (night) 1 else 0}")
    }

    /** 发送 HUD 状态指令（同类自动去重覆盖，重连后自动重放） */
    fun send(msg: String) {
        val key = stateKeyOf(msg)
        synchronized(lock) {
            if (key != null) {
                if (msg == "C") {
                    clearNavCacheLocked()
                } else {
                    stateByKey[key] = msg
                }
            }
            if (!ready || !verified) return
            enqueueTextLocked(key, msg)
        }
        pump()
    }

    /** 发送一次性事件指令（不存入重放快照，如 #O 行程统计、#NA,1 到达触发） */
    fun sendEvent(msg: String) {
        synchronized(lock) {
            if (!ready || !verified) return
            enqueueTextLocked(null, msg)
        }
        pump()
    }

    /** 发送 HUD 文字图片：slot 0 = 路名，slot 1 = 底部信息 */
    fun sendImage(slot: Int, img: TextImage.Img?) {
        if (slot !in 0..1) return
        synchronized(lock) {
            lastImg[slot] = img
            if (!ready || !verified) return
            enqueueImageLocked(slot, img)
        }
        pump()
    }

    private fun clearNavCacheLocked() {
        val keep = setOf("#m", "#b", "#D", "#n", "#L")
        stateByKey.keys.retainAll(keep)
        lastImg[0] = null
        lastImg[1] = null
    }

    private fun stateKeyOf(msg: String): String? = when {
        msg == "P" -> null
        msg == "C" -> "NAV"
        msg.startsWith("#m,") -> "#m"
        msg.startsWith("#b,") -> "#b"
        msg.startsWith("#D") -> "#D"
        msg.startsWith("#n,") -> "#n"
        msg.startsWith("#L") -> "#L"
        msg.startsWith("#v,") -> "#v"
        msg.startsWith("#k") -> "#k"
        msg.startsWith("#j") -> "#j"
        msg.startsWith("#e") -> "#e"
        msg.startsWith("#g") -> "#g"
        msg.startsWith("#y,") -> "#y"
        msg.startsWith("#x,") -> "#x"
        msg.startsWith("#NW,") -> "#NW"
        msg.startsWith("#TIME,") -> "#TIME"
        msg.startsWith("#") -> null
        msg.contains(',') -> "NAV"
        else -> null
    }

    private fun enqueueTextLocked(key: String?, msg: String) {
        val bytes = msg.toByteArray(Charsets.UTF_8)
        if (key != null) {
            val existing = queue.firstOrNull { it.key == key }
            if (existing != null) {
                existing.data = bytes
                return
            }
        }
        queue.addLast(Out(key, bytes))
        while (queue.size > 48) queue.removeFirst()
    }

    private fun maxWrite(): Int = (mtu - 3).coerceIn(20, MAX_WRITE)

    private fun enqueueImageLocked(slot: Int, img: TextImage.Img?) {
        queue.removeAll { it.key != null && it.key.startsWith("B$slot:") }
        val id = (++imgSeq[slot]) and 0xFF
        if (img == null || img.w == 0 || img.data.isEmpty()) {
            queue.addLast(Out("B$slot:$id:0", imgHeader(slot, id, 0, 1, 0, 0, 0)))
            return
        }
        val payload = maxWrite() - IMG_HEADER
        if (payload < 16) return
        val parts = (img.data.size + payload - 1) / payload
        if (parts > 32) return
        for (p in 0 until parts) {
            val off = p * payload
            val len = minOf(payload, img.data.size - off)
            val pkt = imgHeader(slot, id, p, parts, img.w, img.h, off) + img.data.copyOfRange(off, off + len)
            queue.addLast(Out("B$slot:$id:$p", pkt))
        }
    }

    private fun imgHeader(slot: Int, id: Int, part: Int, parts: Int, w: Int, h: Int, off: Int): ByteArray =
        byteArrayOf(
            'B'.code.toByte(), slot.toByte(), id.toByte(), part.toByte(), parts.toByte(),
            (w and 0xFF).toByte(), (w shr 8).toByte(), h.toByte(),
            (off and 0xFF).toByte(), (off shr 8).toByte()
        )

    private fun replayAll() {
        synchronized(lock) {
            queue.clear()
            // 强制锁定纯 HUD 模式（不加载任何圆屏底图）
            stateByKey["#m"] = "#m,0"
            stateByKey["#b"] = "#b,$brightness"
            stateByKey["#D"] = "#D$screenDeg"
            stateByKey["#n"] = "#n,${if (nightMode) 1 else 0}"
            stateByKey["#L"] = "#L${HudNavEngine.leadMs}"

            val nowWall = System.currentTimeMillis()
            val tzOff = TimeZone.getDefault().getOffset(nowWall) / 1000
            val sec = nowWall / 1000L
            if (nowWall >= 1577836800000L) {
                enqueueTextLocked("#TIME", "#TIME,$sec,$tzOff")
            }
            for ((k, v) in stateByKey) {
                enqueueTextLocked(k, v)
            }
            for (slot in 0..1) {
                lastImg[slot]?.let { enqueueImageLocked(slot, it) }
            }
        }
        pump()
    }

    private fun pump() {
        val g: BluetoothGatt
        val ch: BluetoothGattCharacteristic
        val item: Out
        synchronized(lock) {
            if (!ready || gatt == null || rxChar == null) return
            if (writing) {
                // 防止偶发回调丢失导致写队列永久卡死
                if (SystemClock.elapsedRealtime() - writeStartedAt < 2500L) return
                writing = false
            }
            item = queue.removeFirstOrNull() ?: return
            g = gatt!!
            ch = rxChar!!
            writing = true
            writeStartedAt = SystemClock.elapsedRealtime()
        }
        val ok = try {
            if (Build.VERSION.SDK_INT >= 33) {
                g.writeCharacteristic(ch, item.data, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) == BluetoothStatusCodes.SUCCESS
            } else {
                @Suppress("DEPRECATION")
                ch.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                @Suppress("DEPRECATION")
                ch.value = item.data
                @Suppress("DEPRECATION")
                g.writeCharacteristic(ch)
            }
        } catch (e: Throwable) {
            Log.w(TAG, "writeCharacteristic failed: ${e.message}")
            false
        }
        if (!ok) {
            synchronized(lock) { writing = false }
            handler.postDelayed({ pump() }, 120L)
        }
    }

    private fun adapter(): BluetoothAdapter? =
        (appContext?.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager)?.adapter

    private fun lastAddr(): String {
        if (lastAddrCache == null) lastAddrCache = prefs()?.getString("last_addr", "").orEmpty()
        return lastAddrCache!!
    }

    private fun saveLastAddr(addr: String) {
        lastAddrCache = addr
        prefs()?.edit()?.putString("last_addr", addr)?.apply()
    }

    private fun connect() {
        val adp = adapter()
        if (adp == null || !adp.isEnabled) {
            status = "蓝牙未开启"
            scheduleRetry()
            return
        }
        if (scanning || gatt != null) return
        val scanner = adp.bluetoothLeScanner
        if (scanner == null) {
            status = "蓝牙扫描不可用"
            scheduleRetry()
            return
        }
        scanning = true
        candidate = null
        scanStartAt = SystemClock.elapsedRealtime()
        status = "正在搜索圆屏…"
        val filters = listOf(ScanFilter.Builder().setServiceUuid(ParcelUuid(SERVICE_UUID)).build())
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        val cb = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                handler.post { handleScanResult(result, this) }
            }

            override fun onScanFailed(errorCode: Int) {
                handler.post {
                    if (scanning && scanCallback === this) {
                        stopScan()
                        status = "蓝牙扫描失败($errorCode)，稍后重试"
                        scheduleRetry()
                    }
                }
            }
        }
        scanCallback = cb
        try {
            scanner.startScan(filters, settings, cb)
            handler.postDelayed(scanTimeout, SCAN_TIMEOUT_MS)
            handler.postDelayed(pickCandidate, PREFER_MS)
            handler.postDelayed(bondedFallback, 1200L)
        } catch (e: SecurityException) {
            scanning = false
            status = "缺少蓝牙权限，请先授予权限"
        }
    }

    private fun handleScanResult(result: ScanResult, cb: ScanCallback) {
        if (!scanning || scanCallback !== cb) return
        val addr = result.device.address
        if (addr == skipAddr) return
        val last = lastAddr()
        if (last.isEmpty() || addr == last) {
            connectDevice(result.device, result.scanRecord?.deviceName ?: result.device.name ?: "MotoNav")
            return
        }
        val c = candidate
        if (c == null || result.rssi > c.rssi) candidate = result
        if (SystemClock.elapsedRealtime() - scanStartAt >= PREFER_MS) {
            candidate?.let {
                connectDevice(it.device, it.scanRecord?.deviceName ?: it.device.name ?: "MotoNav")
            }
        }
    }

    private fun connectDevice(device: BluetoothDevice, name: String) {
        stopScan()
        candidate = null
        screenName = name
        verified = false
        ready = false
        status = "正在连接 $name…"
        try {
            gatt = device.connectGatt(appContext, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
            if (gatt == null) {
                status = "创建蓝牙连接失败，稍后重试"
                scheduleRetry()
            }
        } catch (e: SecurityException) {
            status = "缺少蓝牙连接权限"
        }
    }

    private fun stopScan() {
        handler.removeCallbacks(scanTimeout)
        handler.removeCallbacks(pickCandidate)
        handler.removeCallbacks(bondedFallback)
        if (!scanning) return
        scanning = false
        val cb = scanCallback
        scanCallback = null
        if (cb != null) runCatching { adapter()?.bluetoothLeScanner?.stopScan(cb) }
    }

    private fun closeCurrent() {
        val old = gatt
        gatt = null
        rxChar = null
        ready = false
        verified = false
        mtu = 23
        synchronized(lock) {
            writing = false
            queue.clear()
        }
        runCatching { old?.disconnect() }
        runCatching { old?.close() }
    }

    private fun scheduleRetry(delayMs: Long = RETRY_MS) {
        if (!auto) return
        handler.removeCallbacks(retryTask)
        handler.postDelayed(retryTask, delayMs)
    }

    private val retryTask = Runnable { connect() }

    private val scanTimeout = Runnable {
        if (scanning) {
            stopScan()
            skipAddr = ""
            status = "未找到圆屏，稍后自动重试"
            scheduleRetry()
        }
    }

    private val pickCandidate = Runnable {
        if (scanning) {
            candidate?.let {
                connectDevice(it.device, it.scanRecord?.deviceName ?: it.device.name ?: "MotoNav")
            }
        }
    }

    private val bondedFallback = Runnable {
        if (!scanning) return@Runnable
        val mgr = appContext?.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager
        val connected = runCatching {
            mgr?.getConnectedDevices(BluetoothProfile.GATT).orEmpty()
                .firstOrNull { it.address != skipAddr && (it.name == "MotoNav" || it.name?.startsWith("MotoNav-") == true || it.address == lastAddr()) }
        }.getOrNull()
        if (connected != null) {
            connectDevice(connected, connected.name ?: "MotoNav")
            return@Runnable
        }
        val last = lastAddr()
        val bonded = runCatching {
            val all = adapter()?.bondedDevices.orEmpty().filter { it.address != skipAddr }
            if (last.isNotEmpty()) all.firstOrNull { it.address == last }
            else all.firstOrNull { it.name == "MotoNav" || it.name?.startsWith("MotoNav-") == true }
        }.getOrNull()
        if (bonded != null) connectDevice(bonded, bonded.name ?: "MotoNav")
    }

    private val heartbeat = object : Runnable {
        override fun run() {
            if (!auto) return
            if (ready && verified) {
                synchronized(lock) {
                    if (queue.isEmpty()) enqueueTextLocked(null, "P")
                }
                pump()
            }
            handler.postDelayed(this, HEARTBEAT_MS)
        }
    }

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, st: Int, newState: Int) {
            handler.post {
                if (gatt !== g) return@post
                if (newState == BluetoothProfile.STATE_CONNECTED && st == BluetoothGatt.GATT_SUCCESS) {
                    screenBattery = ""
                    status = "蓝牙已连接，正在读取圆屏服务…"
                    g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH)
                    if (!g.discoverServices()) {
                        closeCurrent()
                        status = "读取圆屏服务失败，稍后重试"
                        scheduleRetry()
                    }
                } else {
                    closeCurrent()
                    status = "圆屏已断开，自动重连中…"
                    scheduleRetry()
                }
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, st: Int) {
            handler.post {
                if (gatt !== g) return@post
                val svc = g.getService(SERVICE_UUID)
                val rx = svc?.getCharacteristic(RX_UUID)
                val tx = svc?.getCharacteristic(TX_UUID)
                if (st != BluetoothGatt.GATT_SUCCESS || rx == null || tx == null) {
                    closeCurrent()
                    status = "未找到圆屏服务，重试中…"
                    scheduleRetry()
                    return@post
                }
                rxChar = rx
                status = "正在开启圆屏通知…"
                g.setCharacteristicNotification(tx, true)
                val cccd = tx.getDescriptor(CCCD_UUID)
                if (cccd != null) {
                    val ok = if (Build.VERSION.SDK_INT >= 33) {
                        g.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE) == BluetoothStatusCodes.SUCCESS
                    } else {
                        @Suppress("DEPRECATION")
                        cccd.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
                        @Suppress("DEPRECATION")
                        g.writeDescriptor(cccd)
                    }
                    if (!ok) {
                        onNotifyReady(g)
                    }
                } else {
                    onNotifyReady(g)
                }
            }
        }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, st: Int) {
            handler.post {
                if (gatt !== g || d.uuid != CCCD_UUID) return@post
                if (st != BluetoothGatt.GATT_SUCCESS) {
                    closeCurrent()
                    status = "通知订阅失败($st)，重试中…"
                    scheduleRetry()
                    return@post
                }
                onNotifyReady(g)
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, newMtu: Int, st: Int) {
            handler.post {
                if (gatt !== g) return@post
                if (st == BluetoothGatt.GATT_SUCCESS && newMtu >= 23) mtu = newMtu
                if (Build.VERSION.SDK_INT >= 26) {
                    runCatching {
                        g.setPreferredPhy(
                            BluetoothDevice.PHY_LE_2M_MASK,
                            BluetoothDevice.PHY_LE_2M_MASK,
                            BluetoothDevice.PHY_OPTION_NO_PREFERRED
                        )
                    }
                }
                onLinkReady(g)
            }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, ch: BluetoothGattCharacteristic, st: Int) {
            handler.post {
                if (gatt !== g) return@post
                synchronized(lock) { writing = false }
                pump()
            }
        }

        override fun onCharacteristicChanged(g: BluetoothGatt, ch: BluetoothGattCharacteristic, value: ByteArray) {
            handleNotify(g, value)
        }

        @Deprecated("Android 12 and below")
        override fun onCharacteristicChanged(g: BluetoothGatt, ch: BluetoothGattCharacteristic) {
            @Suppress("DEPRECATION")
            val v = ch.value ?: return
            handleNotify(g, v)
        }
    }

    private fun onNotifyReady(g: BluetoothGatt) {
        if (gatt !== g || ready) return
        status = "正在协商高速数据包…"
        if (mtu > 23) {
            onLinkReady(g)
            return
        }
        val req = runCatching { g.requestMtu(517) }.getOrDefault(false)
        if (!req) onLinkReady(g)
    }

    private fun onLinkReady(g: BluetoothGatt) {
        if (gatt !== g || ready) return
        ready = true
        if (verified) {
            status = "已连接 $screenName（纯 HUD 模式）"
            replayAll()
            return
        }
        status = "正在确认圆屏配对…"
        // 发送只读探测 #GB?：已配对复用链路错过 U,1 时，固件会回 CAP,BLD,1 确认加密通道已就绪
        synchronized(lock) {
            enqueueTextLocked(null, "#GB?")
        }
        pump()
    }

    private fun markVerified(g: BluetoothGatt) {
        if (verified) return
        verified = true
        saveLastAddr(g.device.address)
        status = "已连接 $screenName（纯 HUD 模式）"
        if (ready) replayAll()
    }

    private fun handleNotify(g: BluetoothGatt, raw: ByteArray) {
        val text = String(raw, Charsets.UTF_8).trim()
        if (text.isEmpty()) return
        handler.post {
            if (gatt !== g) return@post
            when {
                text == "U,1" || text.startsWith("CAP,") -> {
                    markVerified(g)
                }
                text.startsWith("V,") -> {
                    // 固件标准电量格式：V,百分比,充电,USB,mV
                    markVerified(g)
                    val parts = text.split(',')
                    val pct = parts.getOrNull(1)?.toIntOrNull() ?: -1
                    val chg = parts.getOrNull(2) == "1"
                    screenBattery = if (pct in 0..100) "$pct%${if (chg) "⚡" else ""}" else ""
                }
                text.startsWith("BAT,") -> {
                    markVerified(g)
                    val parts = text.split(',')
                    val pct = parts.getOrNull(1)?.toIntOrNull() ?: -1
                    val chg = parts.getOrNull(2) == "1"
                    screenBattery = if (pct in 0..100) "$pct%${if (chg) "⚡" else ""}" else ""
                }
            }
        }
    }
}
