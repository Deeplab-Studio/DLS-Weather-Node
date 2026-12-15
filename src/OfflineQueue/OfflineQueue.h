#pragma once

#include <Arduino.h>
#include <Preferences.h>

/*
  ─────────────────────────────────────────────────────────────────────────────
  ÇEVRİMDIŞI TAMPON (NVS)

  İnternet yokken (elektrik kesintisi, Wi-Fi arızası, güneş paneli düşük)
  cihaz ölçümü kaybetmesin diye son 8 ölçümü NVS'te saklar. Bağlantı
  gelince hepsi tek istekte /v1/ingest/batch ucuna gönderilir.

  Neden NVS, LittleFS değil: partition tablosu `huge_app.csv` — dosya sistemi
  bölümü yok. Partition değiştirmek sahadaki cihazlarda tam flash (ayarlar
  silinir) gerektirirdi. NVS zaten kullanılıyor (Config), ek yük yok.

  Kapasite: 8 kayıt. 15 dk aralıkla ~2 saat, 30 dk aralıkla ~4 saat.
  Dolu iken en eski kayıt düşer (yeni veri önceliklidir).

  Kayıt biçimi (blob):  "<epoch>\t<payload json>\n" satırları.
  ─────────────────────────────────────────────────────────────────────────────
*/
class OfflineQueue {
public:
    static const uint8_t MAX_ITEMS = 8;

    void begin();

    uint8_t count() const { return _count; }
    String item(uint8_t i) const { return i < _count ? _items[i] : String(); }
    bool hasTimestamp(unsigned long ts) const;

    /** Kaydı ekler (aynı timestamp varsa günceller). Doluysa en eskiyi düşürür. */
    void push(const String& payloadJson, unsigned long ts);

    /** Tüm tamponu siler (toplu gönderim başarılı olunca çağrılır). */
    void clear();

private:
    String _items[MAX_ITEMS];
    unsigned long _ts[MAX_ITEMS];
    uint8_t _count = 0;
    Preferences _prefs;
    bool _ready = false;

    void load();
    void save();
};
