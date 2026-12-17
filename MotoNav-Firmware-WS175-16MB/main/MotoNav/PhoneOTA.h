#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

// All flash writes and HTTP handlers run on the main loop.
namespace PhoneOTA {
static WebServer server(80);
static bool active=false, uploading=false, configured=false, bleMode=false;
static uint32_t touched=0, rebootAt=0;
static String password, token, ssid, error;
static esp_ota_handle_t handle=0;
static const esp_partition_t *target=nullptr;
static uint8_t header[44], expected[32];
static size_t headerBytes=0, written=0, declared=0;
static mbedtls_sha256_context digest;
static bool hashOpen=false;
static int lastDrawnPct=-1;
static const char boardMarker[]="MNBOARD:WS175:OTA1";
static void notify(const String &s) {
  if(!bleConnected || !txChar) return;
  txChar->setValue((uint8_t*)s.c_str(), s.length());
  txChar->notify();
}
static int hexVal(char c) {
  if(c>='0' && c<='9') return c-'0';
  if(c>='a' && c<='f') return c-'a'+10;
  if(c>='A' && c<='F') return c-'A'+10;
  return -1;
}
static bool parseShaHex(const String &hex, uint8_t out[32]) {
  if(hex.length()!=64) return false;
  for(int i=0;i<32;i++) {
    int hi=hexVal(hex[i*2]), lo=hexVal(hex[i*2+1]);
    if(hi<0 || lo<0) return false;
    out[i]=uint8_t((hi<<4)|lo);
  }
  return true;
}
static void drawProgress(int pct, const char *statusText, bool done=false, bool err=false) {
  if(!gfx) return;
  if(pct<0) pct=0; if(pct>100) pct=100;
  gfx->fillScreen(0x0000);
  // Subtle dark track ring
  for(int r=214; r<=222; ++r) gfx->drawCircle(233, 233, r, 0x2126);
  // Smooth glowing arc progress ring
  const uint16_t progCol = err ? 0xF800 : (done ? 0x07E0 : 0xA2DF);
  const int steps = (pct * 180) / 100;
  for(int i=0; i<=steps && pct>0; ++i) {
    float rad = (-90.0f + i * 2.0f) * 0.0174532925f;
    int px = 233 + int(lroundf(cosf(rad) * 218.0f));
    int py = 233 + int(lroundf(sinf(rad) * 218.0f));
    gfx->fillCircle(px, py, 5, progCol);
  }
  printCenteredXY(bleMode ? "BLE OTA" : "WIFI OTA", 233, 130, 2, 0x07FF);
  char pbuf[12];
  snprintf(pbuf, sizeof(pbuf), "%d%%", pct);
  printCenteredXY(pbuf, 233, 226, 6, 0xFFFF);
  printCenteredXY(statusText, 233, 318, 2, err ? 0xFB2C : (done ? 0x07E0 : 0xBDF7));
  needFlush = false;
  flushSync();
}
static void abortUpload() {
  if(handle) {esp_ota_abort(handle);handle=0;}
  if(hashOpen) {mbedtls_sha256_free(&digest);hashOpen=false;}
  uploading=false;
}
static void fail(const char *message) {error=message;abortUpload();}
static bool hasBoardMarker() {
  uint8_t block[1048];size_t carry=0;
  for(size_t offset=0;offset<written;) {
    size_t n=min(size_t(1024),written-offset);
    if(esp_partition_read(target,offset,block+carry,n)!=ESP_OK)return false;
    size_t total=carry+n;
    for(size_t i=0;i+sizeof(boardMarker)-1<=total;i++)
      if(memcmp(block+i,boardMarker,sizeof(boardMarker)-1)==0)return true;
    carry=min(total,sizeof(boardMarker)-2);
    memmove(block,block+total-carry,carry);offset+=n;delay(1);
  }
  return false;
}
static const char page[] PROGMEM=R"HTML(<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>MotoNav 无线固件升级</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{min-height:100vh;display:flex;align-items:center;justify-content:center;padding:20px;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;color:#eef2ff;background:radial-gradient(circle at 50% 0%,#261d46 0%,#0f111a 58%,#090b12 100%)}
.card{width:100%;max-width:420px;background:rgba(24,27,40,.88);border:1px solid rgba(167,139,250,.22);border-radius:24px;padding:28px 22px;box-shadow:0 20px 50px rgba(0,0,0,.55)}
.top{display:flex;align-items:center;justify-content:space-between;margin-bottom:14px}
.brand{font-size:21px;font-weight:700;letter-spacing:.3px}
.tag{font-size:11px;font-weight:700;padding:4px 10px;border-radius:999px;background:linear-gradient(90deg,#8b5cf6,#ec4899);color:#fff}
.desc{font-size:13px;line-height:1.65;color:#9ca3b8;margin-bottom:20px}
.drop{display:block;border:1.5px dashed rgba(167,139,250,.45);border-radius:18px;padding:22px 16px;text-align:center;background:rgba(139,92,246,.07);cursor:pointer;margin-bottom:18px;transition:.2s}
.drop:active{transform:scale(.99);background:rgba(139,92,246,.14)}
.drop input{display:none}
.fn{font-size:15px;font-weight:600;color:#e5e7ff;word-break:break-all}
.fs{font-size:12px;color:#8e96b0;margin-top:6px}
.btn{width:100%;height:48px;border:0;border-radius:999px;font-size:15px;font-weight:700;color:#fff;background:linear-gradient(90deg,#8b5cf6,#ec4899);cursor:pointer;box-shadow:0 8px 22px rgba(139,92,246,.35)}
.btn:disabled{opacity:.45;box-shadow:none;cursor:not-allowed}
.prog{margin-top:18px;display:none}
.prow{display:flex;justify-content:space-between;font-size:12px;color:#b8c0d9;margin-bottom:8px}
.bar{height:10px;border-radius:999px;background:rgba(255,255,255,.09);overflow:hidden}
.fill{height:100%;width:0%;border-radius:999px;background:linear-gradient(90deg,#22d3ee,#8b5cf6,#ec4899);transition:width .15s}
.msg{margin-top:14px;font-size:13px;line-height:1.5;color:#c7d2fe;min-height:20px;text-align:center}
.ok{color:#34d399}.err{color:#fb7185}
</style>
<div class="card">
<div class="top"><div class="brand">MotoNav 固件升级</div><span class="tag">OTA</span></div>
<p class="desc">请选择微雪 1.75 寸圆屏的 <b>.mnav</b> 固件包。传输期间请保持本页打开且圆屏供电稳定，校验通过后自动重启。</p>
<label class="drop" for="f"><input id="f" type="file" accept=".mnav"><div class="fn" id="fn">点击选择 .mnav 固件文件</div><div class="fs" id="fs">支持断电保护与 SHA-256 完整校验</div></label>
<button class="btn" id="b" disabled>开始无线升级</button>
<div class="prog" id="pg"><div class="prow"><span id="st">正在上传固件…</span><span id="pc">0%</span></div><div class="bar"><div class="fill" id="fl"></div></div></div>
<p class="msg" id="s"></p>
</div>
<script>
f.onchange=()=>{if(!f.files.length)return;let file=f.files[0];fn.textContent=file.name;fs.textContent=(file.size/1048576).toFixed(2)+' MB · 已就绪';b.disabled=false;s.textContent='';s.className='msg'};
b.onclick=()=>{if(!f.files.length)return;b.disabled=true;pg.style.display='block';fl.style.width='0%';pc.textContent='0%';st.textContent='正在传输固件…';s.className='msg';s.textContent='请勿关闭页面或断开圆屏电源';
let q=new XMLHttpRequest();q.open('POST','/upload?token='+new URLSearchParams(location.search).get('token'));q.timeout=180000;
q.upload.onprogress=e=>{if(e.lengthComputable){let v=Math.round(e.loaded/e.total*100);fl.style.width=v+'%';pc.textContent=v+'%';if(v>=100)st.textContent='传输完成，正在校验写入…'}};
q.onload=()=>{let ok=q.status===200;s.textContent=q.responseText;s.className='msg '+(ok?'ok':'err');st.textContent=ok?'校验成功，即将重启':'升级失败';if(!ok)b.disabled=false};
q.onerror=()=>{s.textContent='连接中断，请返回 App 重新开启升级模式后重试';s.className='msg err';st.textContent='传输中断';b.disabled=false};
q.ontimeout=q.onerror;let d=new FormData();d.append('firmware',f.files[0]);q.send(d)};
</script>)HTML";
static void configure() {
  if(configured)return;
  configured=true;
  server.onNotFound([]{
    if(server.uri()=="/" && server.arg("token")==token && server.method()==HTTP_GET) {
      touched=millis();server.send(200,"text/html; charset=utf-8",FPSTR(page));return;
    }
    server.send(404,"text/plain","Not found");
  });
  // Token changes only after the previous server is stopped.
}
static void start() {
  if(active)return;
  target=esp_ota_get_next_update_partition(nullptr);
  if(!target || target==esp_ota_get_running_partition())return;
  password=String(esp_random(),HEX)+String(esp_random(),HEX);
  token=String(esp_random(),HEX)+String(esp_random(),HEX);
  ssid=String("MotoNav-OTA-")+String(uint32_t(ESP.getEfuseMac()),HEX);
  WiFi.mode(WIFI_AP);
  if(!WiFi.softAP(ssid.c_str(),password.c_str(),1,false,1)){WiFi.mode(WIFI_OFF);return;}
  configure();
  // A single upload route is authenticated by the per-session token in its query.
  server.begin();active=true;touched=millis();error="";
}
static void stop() {
  abortUpload();
  if(!bleMode) { server.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF); }
  bleMode=false; active=false; lastDrawnPct=-1;
  navDirty = true;
}
static bool startBle(size_t size, const String &shaHex) {
  if(active) stop();
  if(!parseShaHex(shaHex, expected)) { error="固件校验码格式无效"; return false; }
  target=esp_ota_get_next_update_partition(nullptr);
  if(!target || target==esp_ota_get_running_partition()) { error="找不到备用应用分区"; return false; }
  if(size<1024 || size>target->size) { error="固件长度超出应用分区"; return false; }
  if(esp_ota_begin(target, size, &handle)!=ESP_OK) { handle=0; error="无法打开备用应用分区"; return false; }
  mbedtls_sha256_init(&digest); hashOpen=true;
  if(mbedtls_sha256_starts(&digest, 0)!=0) { abortUpload(); error="无法启动固件校验"; return false; }
  declared=size; written=0; headerBytes=0; error="";
  bleMode=true; active=true; uploading=true; touched=millis(); rebootAt=0; lastDrawnPct=-1;
  drawProgress(0, "Updating...");
  return true;
}
static void handleBleChunk(const uint8_t *data, uint16_t len) {
  if(!bleMode || !uploading || !handle || len<=5 || rebootAt) return;
  touched=millis();
  uint32_t off = uint32_t(data[1]) | (uint32_t(data[2])<<8) | (uint32_t(data[3])<<16) | (uint32_t(data[4])<<24);
  if(off != written) return; // Out-of-order/dropped packet: SYNC will report exact 'written' for fast retransmit
  size_t n = len - 5;
  if(n > declared - written) { fail("固件长度不符"); notify("OTA,ERR,"+error); drawProgress(0, "Failed", false, true); return; }
  if(esp_ota_write(handle, data+5, n)!=ESP_OK) { fail("固件写入失败"); notify("OTA,ERR,"+error); drawProgress(0, "Write Err", false, true); return; }
  if(mbedtls_sha256_update(&digest, data+5, n)!=0) { fail("校验更新失败"); notify("OTA,ERR,"+error); return; }
  written += n;
  int pct = int((uint64_t(written) * 100ULL) / declared);
  if(pct != lastDrawnPct && (pct - lastDrawnPct >= 2 || pct == 100)) {
    lastDrawnPct = pct;
    drawProgress(pct, pct >= 100 ? "Verifying..." : "Updating...");
  }
}
static void finishBle() {
  if(!bleMode || !uploading || !handle) { notify("OTA,ERR,升级未在进行中"); return; }
  if(written != declared) { notify("OTA,ACK,"+String(uint32_t(written))); return; }
  drawProgress(100, "Verifying...");
  uint8_t actual[32];
  if(mbedtls_sha256_finish(&digest, actual)!=0 || memcmp(actual, expected, 32)!=0 || !hasBoardMarker()) {
    fail("固件校验或板型检查失败");
    notify("OTA,ERR,"+error);
    drawProgress(0, "Verify Err", false, true);
    return;
  }
  mbedtls_sha256_free(&digest); hashOpen=false;
  esp_ota_handle_t completed=handle; handle=0;
  if(esp_ota_end(completed)!=ESP_OK) { fail("固件镜像格式无效"); notify("OTA,ERR,"+error); return; }
  if(esp_ota_set_boot_partition(target)!=ESP_OK) { fail("无法切换启动分区"); notify("OTA,ERR,"+error); return; }
  uploading=false; rebootAt=millis()+1800;
  drawProgress(100, "Rebooting...", true, false);
  notify("OTA,DONE");
}
static void upload() {
  HTTPUpload &u=server.upload();
  if(server.arg("token")!=token || !active || rebootAt)return;
  touched=millis();
  if(u.status==UPLOAD_FILE_START) {
    abortUpload();error="";headerBytes=written=declared=0;uploading=true;
  } else if(u.status==UPLOAD_FILE_WRITE && uploading) {
    size_t pos=0;
    while(headerBytes<sizeof(header) && pos<u.currentSize)header[headerBytes++]=u.buf[pos++];
    if(headerBytes==sizeof(header) && !handle) {
      if(memcmp(header,"MN175OTA",8)!=0){fail("文件型号或格式不符，请选择标准1.75的 .mnav 文件");return;}
      declared=uint32_t(header[8])|(uint32_t(header[9])<<8)|(uint32_t(header[10])<<16)|(uint32_t(header[11])<<24);
      memcpy(expected,header+12,32);
      if(declared<1024 || declared>target->size){fail("固件长度超出应用分区");return;}
      if(esp_ota_begin(target,declared,&handle)!=ESP_OK){handle=0;fail("无法打开备用应用分区");return;}
      mbedtls_sha256_init(&digest);hashOpen=true;
      if(mbedtls_sha256_starts(&digest,0)!=0){fail("无法启动固件校验");return;}
    }
    size_t n=u.currentSize-pos;
    if(n && handle) {
      if(n>declared-written || esp_ota_write(handle,u.buf+pos,n)!=ESP_OK){fail("固件写入失败或长度不符");return;}
      if(mbedtls_sha256_update(&digest,u.buf+pos,n)!=0){fail("固件校验失败");return;}
      written+=n;
    }
  } else if(u.status==UPLOAD_FILE_END && uploading) {
    uint8_t actual[32];
    if(!handle || written!=declared){fail("固件未传完整，请重试");return;}
    if(mbedtls_sha256_finish(&digest,actual)!=0 || memcmp(actual,expected,32)!=0 || !hasBoardMarker()){
      fail("固件校验或板型检查失败");return;
    }
    mbedtls_sha256_free(&digest);hashOpen=false;
    esp_ota_handle_t completed=handle;handle=0;
    if(esp_ota_end(completed)!=ESP_OK){fail("固件镜像格式无效");return;}
    if(esp_ota_set_boot_partition(target)!=ESP_OK){fail("无法切换启动分区");return;}
    uploading=false;rebootAt=millis()+2000;
  } else if(u.status==UPLOAD_FILE_ABORTED)fail("传输中断，请重新选择文件");
}
static void beginRoutes() {
  server.on("/upload",HTTP_POST,[]{
    if(server.arg("token")!=token){server.send(403,"text/plain","Session expired");return;}
    server.send(rebootAt?200:400,"text/plain; charset=utf-8",rebootAt?"校验成功，圆屏即将重启。请重新连接圆屏。":error.length()?error:"上传未完成");
  },upload);
}
static bool command(const String &m) {
  if(!m.startsWith("#OTA"))return false;
  if(!bleConnected || !bleAuthed)return true;
  if(m.startsWith("#OTA,BLE,")) {
    if(inNav || cruiseOn || speedKmh>0) { notify("OTA,ERR,请先结束导航和巡航并停车"); return true; }
    int c1 = m.indexOf(',', 9);
    if(c1 <= 9) { notify("OTA,ERR,参数格式错误"); return true; }
    size_t sz = size_t(m.substring(9, c1).toInt());
    String sha = m.substring(c1 + 1); sha.trim();
    if(startBle(sz, sha)) {
      notify("OTA,BLE_OK,480,12288");
    } else {
      notify("OTA,ERR," + (error.length() ? error : String("无法开启蓝牙升级")));
    }
    return true;
  }
  if(m.startsWith("#OTA,SYNC")) {
    if(bleMode && uploading) { touched=millis(); notify("OTA,ACK," + String(uint32_t(written))); }
    return true;
  }
  if(m=="#OTA,END") {
    finishBle();
    return true;
  }
  if(m=="#OTA,START") {
    if(inNav || cruiseOn || speedKmh>0) {notify("OTA,ERR,请先结束导航和巡航并停车");return true;}
    start();
    if(active) {
      String reply="OTA,WIFI,"+ssid+","+password+",http://192.168.4.1/?token="+token;
      notify(reply);
    } else {notify("OTA,ERR,无法开启升级热点");}
  } else if(m=="#OTA,STOP" && !rebootAt)stop();
  return true;
}
static bool tick() {
  static bool routes=false;
  if(!routes){beginRoutes();routes=true;}
  if(!active)return false;
  while(true) {
    RxMsg request;
    bool haveRequest=false;
    portENTER_CRITICAL(&mux);
    if(rxTail!=rxHead) {
      request=rxq[rxTail];rxTail=(rxTail+1)%RXQ_SLOTS;haveRequest=true;
    }
    portEXIT_CRITICAL(&mux);
    if(!haveRequest) break;
    if(request.len>5 && request.data[0]=='O') {
      handleBleChunk(request.data, request.len);
    } else if(request.len>=5 && memcmp(request.data,"#OTA,",5)==0) {
      char text[RXQ_MAX+1];memcpy(text,request.data,request.len);text[request.len]=0;
      command(String(text));
    }
    if(!active || rebootAt) break;
  }
  if(!active)return false;
  sendPendingAck();
  if(!bleMode) server.handleClient();
  if(rebootAt && int32_t(millis()-rebootAt)>=0)ESP.restart();
  if(!rebootAt && ((!bleConnected && bleMode) || millis()-touched>(bleMode?30000UL:(uploading?30000UL:300000UL))))stop();
  delay(1);
  return active;
}
}
