#pragma once
#include <Arduino.h>
#include <host/ble_gatt.h>
#include <host/ble_att.h>
#include <host/ble_uuid.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Apple Notification Center Service (ANCS) client on the existing encrypted peripheral link.
// Supports iOS cellular calls AND WeChat CallKit voice/video calls:
// - Incoming call notification (CategoryID = 1) -> wakes round-screen call UI + fetches caller name
// - Positive Action (0x00) -> Answer call
// - Negative Action (0x01) -> Decline / Hang up call
class AppleAncsClient {
public:
  static constexpr size_t LIMIT = 192;
  bool available = false;
  bool callActive = false;
  bool callChanged = false;
  String callerTitle = "";
  uint32_t callUid = 0;

  void begin() {
    events = xQueueCreate(20, sizeof(Event));
    owner() = this;
  }

  // Forwarded from AppleMediaClient::gap on the shared NimBLE GAP callback
  static void onGapNotify(ble_gap_event *ev) {
    auto self = owner();
    if (!self || !self->connected || ev->type != BLE_GAP_EVENT_NOTIFY_RX || ev->notify_rx.conn_handle != self->conn) return;
    uint16_t h = ev->notify_rx.attr_handle;
    if (h != self->nsVal && h != self->dsVal) return;
    Event e{};
    e.kind = Notify;
    e.generation = self->generation;
    e.conn = self->conn;
    e.handle = h;
    size_t n = OS_MBUF_PKTLEN(ev->notify_rx.om);
    e.size = (uint16_t)std::min<size_t>(n, LIMIT);
    os_mbuf_copydata(ev->notify_rx.om, 0, e.size, e.data);
    self->push(e);
  }

  bool answer() {
    if (!available || !cpVal || !callActive) return false;
    pendingAction = 0x00; // Positive = Answer
    pendingActionUid = callUid;
    hasPendingAction = true;
    return true;
  }

  bool hangup() {
    if (!available || !cpVal || !callActive) return false;
    pendingAction = 0x01; // Negative = Decline / End
    pendingActionUid = callUid;
    hasPendingAction = true;
    return true;
  }

  void tick(bool enabled, uint16_t handle, uint32_t session, uint32_t now) {
    if (!enabled || handle == 0xFFFF) {
      if (connected) { connected = false; reset(now); }
      return;
    }
    if (!connected || conn != handle || session != linkSession) {
      connected = true; conn = handle; linkSession = session;
      reset(now);
      retryAt = now + 2200; // Stagger slightly after AMS discovery
    }

    Event e;
    while (events && xQueueReceive(events, &e, 0) == pdTRUE) {
      if (e.generation != generation || e.conn != conn) continue;
      if (e.kind == Notify) {
        if (e.handle == nsVal && e.size >= 8) {
          handleNotificationSource(e.data, e.size);
        } else if (e.handle == dsVal && e.size >= 5) {
          handleDataSource(e.data, e.size);
        }
        continue;
      }
      if (e.kind == Service) {
        svcStart = e.handle; svcEnd = e.other;
      } else if (e.kind == Characteristic) {
        if (nsVal && e.other > nsVal) nsEnd = std::min<uint16_t>(nsEnd, e.other - 1);
        if (dsVal && e.other > dsVal) dsEnd = std::min<uint16_t>(dsEnd, e.other - 1);
        if (e.tag == 1) { nsVal = e.handle; nsEnd = svcEnd; }
        else if (e.tag == 2) { cpVal = e.handle; }
        else if (e.tag == 3) { dsVal = e.handle; dsEnd = svcEnd; }
      } else if (e.kind == Descriptor) {
        if (e.other == nsVal) nsCCCD = e.handle;
        else if (e.other == dsVal) dsCCCD = e.handle;
      } else if (e.kind == Done) {
        if (!busy) continue;
        busy = false;
        if (e.status && e.status != BLE_HS_EDONE) {
          if (step == WriteAction || step == QueryAttr) {
            step = Ready;
          } else {
            reset(now);
            retryAt = now + 25000;
          }
          continue;
        }
        advance(now);
      }
    }

    if (dropped) { dropped = false; reset(now); retryAt = now + 20000; }
    if (busy && now - startedAt > 15000) { reset(now); retryAt = now + 20000; }
    if (busy || (int32_t)(now - retryAt) < 0) return;
    start(now);
  }

private:
  enum Kind : uint8_t { Service, Characteristic, Descriptor, Done, Notify };
  enum Step : uint8_t { Idle, Services, Chars, DsDescs, NsDescs, DsSub, NsSub, Ready, QueryAttr, WriteAction };
  struct Context { AppleAncsClient *self; uint32_t generation; uint16_t conn; };
  struct Event {
    uint32_t generation;
    uint16_t conn, handle, other, status, size;
    uint8_t kind, tag;
    uint8_t data[LIMIT];
  };

  QueueHandle_t events = nullptr;
  volatile bool dropped = false;
  volatile bool connected = false;
  bool busy = false;
  volatile uint16_t conn = 0xFFFF;
  volatile uint32_t generation = 0;
  uint32_t linkSession = 0, startedAt = 0, retryAt = 0;
  uint16_t svcStart = 0, svcEnd = 0;
  volatile uint16_t nsVal = 0, dsVal = 0;
  uint16_t cpVal = 0, nsEnd = 0, dsEnd = 0, nsCCCD = 0, dsCCCD = 0;
  Step step = Idle;

  bool hasPendingQuery = false;
  uint32_t pendingQueryUid = 0;
  bool hasPendingAction = false;
  uint32_t pendingActionUid = 0;
  uint8_t pendingAction = 0;

  static AppleAncsClient *&owner() { static AppleAncsClient *p = nullptr; return p; }
  static bool uuid(const ble_uuid_any_t &u, const char *text) {
    ble_uuid_any_t expected;
    ble_uuid_from_str(&expected, text);
    return ble_uuid_cmp(&u.u, &expected.u) == 0;
  }
  void push(const Event &e) { if (events && xQueueSend(events, &e, 0) != pdTRUE) dropped = true; }
  static void done(Context *c, int status) {
    Event e{}; e.generation = c->generation; e.conn = c->conn; e.kind = Done; e.status = status;
    c->self->push(e); delete c;
  }

  static int onSvc(uint16_t, const ble_gatt_error *error, const ble_gatt_svc *s, void *arg) {
    auto c = static_cast<Context *>(arg);
    if (error->status || !s) { done(c, error->status); return 0; }
    if (uuid(s->uuid, "7905F431-B5CE-4E99-A40F-4B1E122D00D0")) {
      Event e{}; e.generation = c->generation; e.conn = c->conn; e.kind = Service;
      e.handle = s->start_handle; e.other = s->end_handle;
      c->self->push(e);
    }
    return 0;
  }

  static int onChr(uint16_t, const ble_gatt_error *error, const ble_gatt_chr *ch, void *arg) {
    auto c = static_cast<Context *>(arg);
    if (error->status || !ch) { done(c, error->status); return 0; }
    Event e{}; e.generation = c->generation; e.conn = c->conn; e.kind = Characteristic;
    e.handle = ch->val_handle; e.other = ch->def_handle;
    if (uuid(ch->uuid, "9FBF120D-6301-42D9-8C58-25E699A21DBD")) e.tag = 1;      // Notification Source
    else if (uuid(ch->uuid, "69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9")) e.tag = 2; // Control Point
    else if (uuid(ch->uuid, "22EAC6E9-24D6-4BB5-BE44-B36ACE7C7BFB")) e.tag = 3; // Data Source
    c->self->push(e);
    return 0;
  }

  static int onDsc(uint16_t, const ble_gatt_error *error, uint16_t ch, const ble_gatt_dsc *d, void *arg) {
    auto c = static_cast<Context *>(arg);
    if (error->status || !d) { done(c, error->status); return 0; }
    if (ble_uuid_u16(&d->uuid.u) == 0x2902) {
      Event e{}; e.generation = c->generation; e.conn = c->conn; e.kind = Descriptor;
      e.handle = d->handle; e.other = ch;
      c->self->push(e);
    }
    return 0;
  }

  static int onWritten(uint16_t, const ble_gatt_error *error, ble_gatt_attr *, void *arg) {
    done(static_cast<Context *>(arg), error->status);
    return 0;
  }

  void handleNotificationSource(const uint8_t *d, size_t n) {
    uint8_t eventId = d[0];
    uint8_t flags = d[1];
    uint8_t categoryId = d[2];
    uint32_t uid = (uint32_t)d[4] | ((uint32_t)d[5] << 8) | ((uint32_t)d[6] << 16) | ((uint32_t)d[7] << 24);
    (void)flags;
    // CategoryID 1 = IncomingCall (covers cellular + WeChat CallKit calls)
    if (categoryId == 1) {
      if (eventId == 0 || eventId == 1) { // Added or Modified
        callActive = true;
        callUid = uid;
        callChanged = true;
        pendingQueryUid = uid;
        hasPendingQuery = true;
        Serial.printf("ANCS incoming call uid=%lu\n", (unsigned long)uid);
      } else if (eventId == 2 && callActive && uid == callUid) { // Removed
        callActive = false;
        callerTitle = "";
        callChanged = true;
        Serial.printf("ANCS call ended uid=%lu\n", (unsigned long)uid);
      }
    }
  }

  void handleDataSource(const uint8_t *d, size_t n) {
    // Format: [0x00, uid(4), attrId(1), lenLo, lenHi, data...]
    if (n < 8 || d[0] != 0x00) return;
    uint32_t uid = (uint32_t)d[1] | ((uint32_t)d[2] << 8) | ((uint32_t)d[3] << 16) | ((uint32_t)d[4] << 24);
    if (!callActive || uid != callUid) return;
    size_t pos = 5;
    while (pos + 3 <= n) {
      uint8_t attrId = d[pos++];
      uint16_t len = (uint16_t)d[pos] | ((uint16_t)d[pos + 1] << 8);
      pos += 2;
      if (pos + len > n) len = (uint16_t)(n - pos);
      if (attrId == 1 && len > 0) { // Title = Caller Name / Number
        String s;
        s.concat(reinterpret_cast<const char *>(d + pos), len);
        if (s != callerTitle) {
          callerTitle = s;
          callChanged = true;
          Serial.printf("ANCS caller=%s\n", callerTitle.c_str());
        }
      }
      pos += len;
    }
  }

  void reset(uint32_t now) {
    ++generation; if (!generation) ++generation;
    busy = false; step = Idle; available = false;
    svcStart = svcEnd = nsVal = dsVal = cpVal = nsEnd = dsEnd = nsCCCD = dsCCCD = 0;
    hasPendingQuery = false; hasPendingAction = false;
    if (callActive) { callActive = false; callerTitle = ""; callChanged = true; }
    retryAt = now;
  }

  void advance(uint32_t now) {
    switch (step) {
      case Services: step = svcStart ? Chars : Ready; break;
      case Chars: step = (nsVal && cpVal) ? (dsVal ? DsDescs : NsDescs) : Ready; break;
      case DsDescs: step = NsDescs; break;
      case NsDescs: step = dsCCCD ? DsSub : (nsCCCD ? NsSub : Ready); break;
      case DsSub: step = nsCCCD ? NsSub : Ready; break;
      case NsSub: step = Ready; available = true; Serial.println("ANCS ready"); break;
      case QueryAttr:
      case WriteAction: step = Ready; break;
      default: break;
    }
    if (step == Ready && !available) retryAt = now + 30000;
  }

  void start(uint32_t now) {
    if (step == Ready) {
      if (!available) { reset(now); return; }
      if (hasPendingAction) { hasPendingAction = false; step = WriteAction; }
      else if (hasPendingQuery) { hasPendingQuery = false; step = QueryAttr; }
      else return;
    }
    auto c = new Context{this, generation, conn};
    int rc = 0;
    busy = true;
    startedAt = now;
    const uint8_t notify[2] = {1, 0};
    switch (step) {
      case Idle: step = Services; rc = ble_gattc_disc_all_svcs(conn, onSvc, c); break;
      case Chars: rc = ble_gattc_disc_all_chrs(conn, svcStart, svcEnd, onChr, c); break;
      case DsDescs: rc = ble_gattc_disc_all_dscs(conn, dsVal, dsEnd, onDsc, c); break;
      case NsDescs: rc = ble_gattc_disc_all_dscs(conn, nsVal, nsEnd, onDsc, c); break;
      case DsSub: rc = ble_gattc_write_flat(conn, dsCCCD, notify, sizeof(notify), onWritten, c); break;
      case NsSub: rc = ble_gattc_write_flat(conn, nsCCCD, notify, sizeof(notify), onWritten, c); break;
      case QueryAttr: {
        uint8_t req[8] = {
          0x00,
          (uint8_t)(pendingQueryUid & 0xFF), (uint8_t)((pendingQueryUid >> 8) & 0xFF),
          (uint8_t)((pendingQueryUid >> 16) & 0xFF), (uint8_t)((pendingQueryUid >> 24) & 0xFF),
          0x01, 64, 0x00 // AttributeID 1 = Title, max 64 bytes
        };
        rc = ble_gattc_write_flat(conn, cpVal, req, sizeof(req), onWritten, c);
        break;
      }
      case WriteAction: {
        uint8_t req[6] = {
          0x02,
          (uint8_t)(pendingActionUid & 0xFF), (uint8_t)((pendingActionUid >> 8) & 0xFF),
          (uint8_t)((pendingActionUid >> 16) & 0xFF), (uint8_t)((pendingActionUid >> 24) & 0xFF),
          pendingAction
        };
        rc = ble_gattc_write_flat(conn, cpVal, req, sizeof(req), onWritten, c);
        break;
      }
      default: delete c; busy = false; return;
    }
    if (rc) {
      delete c; busy = false;
      if (step == QueryAttr || step == WriteAction) step = Ready;
      else { reset(now); retryAt = now + 25000; }
    }
  }
};
