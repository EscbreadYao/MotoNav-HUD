package com.yuminaga.motonav.hud

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Typeface
import kotlin.math.ceil

/**
 * 将中文路名与底部行程信息渲染为 4-bit 抗锯齿灰度位图（每字节 2 像素），供圆屏 HUD 直接绘制。
 */
object TextImage {
    class Img(val w: Int, val h: Int, val data: ByteArray)

    fun render(text: String, maxW: Int, sizePx: Float, minSizePx: Float = 16f): Img? {
        if (text.isBlank()) return null
        val p = Paint(Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG).apply {
            typeface = Typeface.DEFAULT_BOLD
            color = Color.WHITE
            textSize = sizePx
        }
        var t = text.trim()
        while (p.measureText(t) > maxW && p.textSize > minSizePx) {
            p.textSize -= 1f
        }
        if (p.measureText(t) > maxW) {
            while (t.length > 1 && p.measureText("$t…") > maxW) {
                t = t.dropLast(1)
            }
            t = "$t…"
        }
        val fm = p.fontMetrics
        val h = ceil(fm.descent - fm.ascent).toInt().coerceIn(1, 60)
        val w = ceil(p.measureText(t)).toInt().coerceIn(1, maxW)

        val bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        Canvas(bmp).drawText(t, 0f, -fm.ascent, p)
        val px = IntArray(w * h)
        bmp.getPixels(px, 0, w, 0, 0, w, h)
        bmp.recycle()

        val bpr = (w + 1) / 2
        val out = ByteArray(bpr * h)
        for (y in 0 until h) {
            for (x in 0 until w) {
                val a = (px[y * w + x] ushr 24) and 0xFF
                val nib = ((a + 8) / 17).coerceIn(0, 15)
                if (nib == 0) continue
                val i = y * bpr + (x shr 1)
                out[i] = if (x and 1 == 0) {
                    (out[i].toInt() or (nib shl 4)).toByte()
                } else {
                    (out[i].toInt() or nib).toByte()
                }
            }
        }
        return Img(w, h, out)
    }
}
