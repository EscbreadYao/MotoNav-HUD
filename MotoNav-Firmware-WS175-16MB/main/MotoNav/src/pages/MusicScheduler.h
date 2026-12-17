#pragma once
void musicTick() {
  uint32_t now=millis();
  bool linked=bleConnected&&bleAuthed;
  bool busy=callOn||pairOn||sliding||dragging||buttonOverlayActive();
  vinylMotion.update(now,page==2&&linked&&musicHave&&musicPlaying&&!busy);
  if(musicAckUntil&&(long)(now-musicAckUntil)>=0){
    if(musicAck==1){musicAck=4;musicAckUntil=now+2500;}else{musicAck=0;musicAckUntil=0;}musicDirty=true;
  }
  if(page==11){
    if(!androidLyrics.wanted){androidLyrics.begin();clearLyricsImage();lyricsAskAt=0;musicDirty=true;}
    if(linked&&!hidMusicMode&&now-lyricsAskAt>=4000){pendingEvt="T,M,LY,"+String(androidLyrics.request);lyricsAskAt=now;}
  }else if(androidLyrics.wanted&&!buttonOverlayActive()){
    androidLyrics.end();clearLyricsImage();pendingEvt="T,M,LY,0";
  }
  if(musicFavoriteNoticeUntil&&int32_t(now-musicFavoriteNoticeUntil)>=0){musicFavoriteNoticeUntil=0;musicDirty=true;}
  static bool hudShown=false;
  bool hud=musicVolumeDragging||int32_t(musicVolumeHudUntil-now)>0;
  if(hud!=hudShown){hudShown=hud;musicDirty=true;}
  if(busy||(page!=2&&page!=11)){
    musicFrameClock.reset();musicSceneKnown=false;
    if(!busy && page!=2 && page!=11){
      if(musicBackground && inNav && ESP.getFreePsram() < 1600000){
        free(musicBackground);musicBackground=nullptr;musicBackgroundRevision=UINT32_MAX;
      }
    }
    return;
  }
  // Preserve any complete scene already awaiting display. A rotation frame
  // must never overtake a pending cover, button or page update.
  if(needFlush)return;
  if(musicDirty){
    MusicScene::Key key;unsigned patch=MusicScene::Full;
    if(page==2&&musicSceneKnown){key=musicSceneKey();patch=MusicScene::patches(musicLastScene,key);}
    if(patch==MusicScene::None){
      musicDirty=false;
      ++musicRedundantDraws; // Keep the animation deadline and local frame path.
    }else if(patch!=MusicScene::Full&&musicUiPatchSupported(key)){
      // A busy display retains dirty state. Commit only submitted windows;
      // newer metadata can supersede an unsubmitted window on the next turn.
      if(drawMusicUiPatch(key,patch))musicDirty=!(musicLastScene==key);
      return; // Leave the rotation deadline unchanged for UI-only patches.
    }else{
      musicDirty=false;
      musicFrameClock.full(now);
      if(page==11)drawLyricsPage();else drawMusic();
      return;
    }
  }
  if(page==11&&lyricsScrollAt){
    static uint32_t lastScrollDraw=0;
    if(now-lastScrollDraw>=25){
      lastScrollDraw=now;
      drawLyricsPage();
      return;
    }
  }
  if(page==2&&musicSecond(now)!=musicDisplayedSecond){
    if(musicPartialSupported()&&!hud){if(drawMusicTimeOnly(musicSecond(now)))return;}
    else {drawMusic();return;}
  }
  if(page==2&&vinylMotion.running&&musicFrameClock.due(now)){
    // Overlays and arbitrary-angle screens use the complete-frame fallback.
    // Pure label frames are submitted immediately as immutable local packets.
    if(hud||!musicPartialSupported()){drawMusic();musicFrameClock.presented(now);}
    else if(drawMusicRotation())musicFrameClock.presented(now);
  }
}
