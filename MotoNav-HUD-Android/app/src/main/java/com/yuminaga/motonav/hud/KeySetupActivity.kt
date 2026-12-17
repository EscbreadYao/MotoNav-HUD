package com.yuminaga.motonav.hud

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.text.InputType
import android.view.Gravity
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity

/**
 * 高德开放平台 Android Key 配置页：
 * 提供包名与 SHA1 一键复制，保存后自动重启注入高德定位/搜索/导航 SDK。
 */
class KeySetupActivity : AppCompatActivity() {

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()

    private fun cardBg(color: Int = 0xFF121826.toInt(), stroke: Int = 0xFF1F2A3D.toInt()) =
        GradientDrawable().apply {
            setColor(color)
            cornerRadius = dp(16).toFloat()
            setStroke(dp(1), stroke)
        }

    private fun btnBg(color: Int) = GradientDrawable().apply {
        setColor(color)
        cornerRadius = dp(12).toFloat()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(0xFF090D14.toInt())
            setPadding(dp(18), dp(20), dp(18), dp(24))
        }

        root.addView(TextView(this).apply {
            text = "高德 Key 设置"
            textSize = 22f
            setTextColor(Color.WHITE)
            typeface = Typeface.DEFAULT_BOLD
        })
        root.addView(TextView(this).apply {
            text = "请在高德开放平台创建「Android 平台」Key，绑定下方包名与 SHA1。"
            textSize = 13f
            setTextColor(0xFF94A3B8.toInt())
            setPadding(0, dp(6), 0, dp(16))
        })

        // 包名 & SHA1 卡片
        val pkg = packageName
        val sha1 = AmapKeys.signSha1(this)
        val infoCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = cardBg()
            setPadding(dp(16), dp(14), dp(16), dp(14))
        }
        infoCard.addView(infoRow("包名 (PackageName)", pkg))
        infoCard.addView(infoRow("发布/调试签名 SHA1", sha1, topPad = dp(12)))
        root.addView(infoCard)

        // Key 输入卡片
        val inputCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = cardBg()
            setPadding(dp(16), dp(14), dp(16), dp(16))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { topMargin = dp(14) }
        }
        inputCard.addView(TextView(this).apply {
            text = "高德 Android API Key"
            textSize = 14f
            setTextColor(0xFFE2E8F0.toInt())
            typeface = Typeface.DEFAULT_BOLD
        })
        val edit = EditText(this).apply {
            setText(AmapKeys.get(this@KeySetupActivity))
            hint = "粘贴 32 位高德 Android Key"
            setHintTextColor(0xFF64748B.toInt())
            setTextColor(Color.WHITE)
            textSize = 15f
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD
            background = cardBg(0xFF0B111C.toInt(), 0xFF334155.toInt())
            setPadding(dp(12), dp(12), dp(12), dp(12))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { topMargin = dp(10) }
        }
        inputCard.addView(edit)

        inputCard.addView(TextView(this).apply {
            text = "当前状态：${AmapKeys.applyInfo}"
            textSize = 12f
            setTextColor(0xFF64748B.toInt())
            setPadding(0, dp(10), 0, 0)
        })
        root.addView(inputCard)

        // 保存按钮
        val saveBtn = TextView(this).apply {
            text = "保存并生效"
            textSize = 16f
            setTextColor(0xFF06121E.toInt())
            typeface = Typeface.DEFAULT_BOLD
            gravity = Gravity.CENTER
            background = btnBg(0xFF38BDF8.toInt())
            setPadding(0, dp(14), 0, dp(14))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { topMargin = dp(18) }
            setOnClickListener {
                val key = edit.text.toString().trim()
                if (key.isEmpty()) {
                    Toast.makeText(this@KeySetupActivity, "请输入高德 Key", Toast.LENGTH_SHORT).show()
                    return@setOnClickListener
                }
                val changed = AmapKeys.save(this@KeySetupActivity, key)
                if (changed) {
                    Toast.makeText(this@KeySetupActivity, "Key 已保存，正在重启生效…", Toast.LENGTH_SHORT).show()
                    AmapKeys.restartApp(this@KeySetupActivity)
                } else {
                    finish()
                }
            }
        }
        root.addView(saveBtn)

        val scroll = ScrollView(this).apply {
            setBackgroundColor(0xFF090D14.toInt())
            addView(root)
        }
        setContentView(scroll)
    }

    private fun infoRow(label: String, value: String, topPad: Int = 0): LinearLayout {
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, topPad, 0, 0)
            val head = LinearLayout(this@KeySetupActivity).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
            }
            head.addView(TextView(this@KeySetupActivity).apply {
                text = label
                textSize = 12f
                setTextColor(0xFF94A3B8.toInt())
                layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
            })
            head.addView(TextView(this@KeySetupActivity).apply {
                text = "复制"
                textSize = 12f
                setTextColor(0xFF38BDF8.toInt())
                typeface = Typeface.DEFAULT_BOLD
                setPadding(dp(10), dp(4), dp(10), dp(4))
                background = cardBg(0xFF0E1D2F.toInt(), 0xFF1D4ED8.toInt())
                setOnClickListener {
                    val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                    cm.setPrimaryClip(ClipData.newPlainText(label, value))
                    Toast.makeText(this@KeySetupActivity, "已复制 $label", Toast.LENGTH_SHORT).show()
                }
            })
            addView(head)
            addView(TextView(this@KeySetupActivity).apply {
                text = value
                textSize = 13f
                setTextColor(0xFFE2E8F0.toInt())
                typeface = Typeface.MONOSPACE
                setPadding(0, dp(4), 0, 0)
            })
        }
    }
}
