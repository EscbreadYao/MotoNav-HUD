package com.yuminaga.motonav.hud

import android.app.Application

class HudApp : Application() {
    override fun onCreate() {
        super.onCreate()
        AmapKeys.apply(this)
    }
}
