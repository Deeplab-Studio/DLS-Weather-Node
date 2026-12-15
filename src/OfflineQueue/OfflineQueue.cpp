#include "OfflineQueue.h"

static const char* NVS_NS = "dls-queue";
static const char* NVS_KEY = "items";

void OfflineQueue::begin() {
    _ready = _prefs.begin(NVS_NS, false);
    if (!_ready) {
        Serial.println("[Queue] NVS acilamadi, tampon devre disi.");
        _count = 0;
        return;
    }
    load();
    if (_count > 0) Serial.printf("[Queue] %u bekleyen kayit yuklendi.\n", _count);
}

void OfflineQueue::load() {
    _count = 0;
    size_t len = _prefs.getBytesLength(NVS_KEY);
    if (len == 0 || len > 8192) return;

    uint8_t* buf = (uint8_t*)malloc(len + 1);
    if (!buf) return;
    _prefs.getBytes(NVS_KEY, buf, len);
    buf[len] = 0;

    String all((char*)buf);
    free(buf);

    int start = 0;
    while (start < (int)all.length() && _count < MAX_ITEMS) {
        int nl = all.indexOf('\n', start);
        if (nl < 0) nl = all.length();
        String line = all.substring(start, nl);
        start = nl + 1;
        int tab = line.indexOf('\t');
        if (tab <= 0) continue;
        _ts[_count] = strtoul(line.substring(0, tab).c_str(), nullptr, 10);
        _items[_count] = line.substring(tab + 1);
        _count++;
    }
}

void OfflineQueue::save() {
    if (!_ready) return;
    if (_count == 0) {
        _prefs.remove(NVS_KEY);
        return;
    }
    String all;
    for (uint8_t i = 0; i < _count; i++) {
        all += String(_ts[i]);
        all += '\t';
        all += _items[i];
        all += '\n';
    }
    // String'in sonundaki NUL dahil yaz; load() sonuna 0 ekliyor.
    _prefs.putBytes(NVS_KEY, (const uint8_t*)all.c_str(), all.length());
}

bool OfflineQueue::hasTimestamp(unsigned long ts) const {
    for (uint8_t i = 0; i < _count; i++)
        if (_ts[i] == ts) return true;
    return false;
}

void OfflineQueue::push(const String& payloadJson, unsigned long ts) {
    if (!_ready || ts == 0) return;

    // Ayni timestamp zaten varsa guncelle (tekrar denemede cift kayit olmasin).
    for (uint8_t i = 0; i < _count; i++) {
        if (_ts[i] == ts) {
            _items[i] = payloadJson;
            save();
            return;
        }
    }

    if (_count >= MAX_ITEMS) {
        // En eski kaydi dusur.
        for (uint8_t i = 1; i < _count; i++) {
            _items[i - 1] = _items[i];
            _ts[i - 1] = _ts[i];
        }
        _count--;
    }

    _items[_count] = payloadJson;
    _ts[_count] = ts;
    _count++;
    save();
}

void OfflineQueue::clear() {
    _count = 0;
    save();
}
