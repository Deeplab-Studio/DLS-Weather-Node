#include "DLSNetwork.h"
#include <esp_netif.h>

/*
  NTP sunuculari: once IP ile (DNS gerekmez), en sonda isim.
  "could not get host from dns" hatasi (gecici DNS sorunu) saati alinamaz
  hale getiriyordu; saat olmayinca kayit gonderilemiyor (main.cpp sendWeather).
  IP'ler: 162.159.200.1 = time.cloudflare.com, 216.239.35.0 = time.google.com
*/
static const char *const NTP_SUNUCULARI[] = {
    "162.159.200.1",
    "216.239.35.0",
    "162.159.200.123",
    "pool.ntp.org",
};
static const uint8_t NTP_SUNUCU_SAYISI = sizeof(NTP_SUNUCULARI) / sizeof(NTP_SUNUCULARI[0]);

DLSNetwork::DLSNetwork() {
    _timeClient = new NTPClient(_ntpUDP, NTP_SUNUCULARI[0], 0, 60000);
    _lastReconnectAttempt = 0;
    _ledPin = -1;
    _txPower = WIFI_POWER_8_5dBm;
}

bool DLSNetwork::isValidTxPower(int v) {
    switch (v) {
        case 78: case 68: case 60: case 52: case 44: case 34: case 26: case 8:
            return true;
        default:
            return false;
    }
}

void DLSNetwork::setTxPower(wifi_power_t power) {
    if (!isValidTxPower((int)power)) {
        Serial.println("[WiFi] Gecersiz TX guc degeri, 8.5 dBm kullanilacak.");
        power = WIFI_POWER_8_5dBm;
    }
    _txPower = power;
    if (isConnected()) WiFi.setTxPower(_txPower);
}

void DLSNetwork::setLed(bool on) {
    if (_ledPin < 0) return;
#if defined(LED_IS_RGB)
    // WS2812: duz digitalWrite ile rengi kontrol edilemez
    if (on) neopixelWrite(_ledPin, 0, 24, 0);
    else neopixelWrite(_ledPin, 0, 0, 0);
#else
    digitalWrite(_ledPin, on ? HIGH : LOW);
#endif
}

void DLSNetwork::onWiFiEvent(WiFiEvent_t event) {
    switch (event) {
        case ARDUINO_EVENT_WIFI_STA_START:
            WiFi.setTxPower(_txPower);
            break;
        case ARDUINO_EVENT_WIFI_STA_CONNECTED:
            Serial.println("[WiFi] Erisim noktasina baglandi.");
            break;
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            Serial.print("[WiFi] IP: ");
            Serial.println(WiFi.localIP());
            /*
              Router DNS'i (Vodafone) ara sira cevap vermiyor: "DNS Failed for
              wx-api.dlab.tr". DHCP'den gelen DNS yerine genel DNS kullaniyoruz;
              boylece gonderim router DNS'ine bagli kalmiyor.
            */
            {
                esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
                if (netif) {
                    esp_netif_dns_info_t dns;
                    dns.ip.type = ESP_IPADDR_TYPE_V4;
                    dns.ip.u_addr.ip4.addr = (uint32_t)IPAddress(1, 1, 1, 1);
                    esp_netif_set_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns);
                    dns.ip.u_addr.ip4.addr = (uint32_t)IPAddress(8, 8, 8, 8);
                    esp_netif_set_dns_info(netif, ESP_NETIF_DNS_BACKUP, &dns);
                }
            }
            break;
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            Serial.println("[WiFi] Baglanti koptu.");
            break;
        default:
            break;
    }
}

void DLSNetwork::begin(String ssid, String pass, int ledPin) {
    _ssid = ssid;
    _pass = pass;
    _ledPin = ledPin;

    if (_ledPin >= 0) {
#if defined(LED_IS_RGB)
        // neopixelWrite pini kendisi surer
#else
        pinMode(_ledPin, OUTPUT);
        digitalWrite(_ledPin, LOW);
#endif
        setLed(false);
    }

    Serial.print("\n[WiFi] Baglaniliyor: ");
    Serial.println(_ssid);

    WiFi.onEvent(std::bind(&DLSNetwork::onWiFiEvent, this, std::placeholders::_1));

    WiFi.mode(WIFI_STA);
    if (_hostname.length() > 0) {
        WiFi.setHostname(_hostname.c_str());
    }
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);

    WiFi.begin(_ssid.c_str(), _pass.c_str());
    WiFi.setTxPower(_txPower);

    _timeClient->begin();

    _lastReconnectAttempt = millis(); // 5 dk sayaci buradan baslar
}

bool DLSNetwork::waitConnected(uint32_t timeoutMs) {
    uint32_t start = millis();
    while (millis() - start < timeoutMs) {
        if (WiFi.status() == WL_CONNECTED) return true;
        delay(100);
    }
    return WiFi.status() == WL_CONNECTED;
}

void DLSNetwork::update() {
    if (WiFi.status() == WL_CONNECTED) {
        setLed(true);

        if (!timeSynced()) {
            static unsigned long lastNtpRetry = 0;
            if (millis() - lastNtpRetry > 2000) {
                lastNtpRetry = millis();
                if (_timeClient->forceUpdate()) {
                    Serial.println("[NTP] Zaman alindi (" + String(NTP_SUNUCULARI[_ntpServerIdx]) +
                                   "): " + _timeClient->getFormattedTime());
                } else {
                    // Siradaki sunucuya gec: DNS cevap vermese bile IP'liler calisir.
                    _ntpServerIdx = (_ntpServerIdx + 1) % NTP_SUNUCU_SAYISI;
                    _timeClient->setPoolServerName(NTP_SUNUCULARI[_ntpServerIdx]);
                }
            }
        } else {
            _timeClient->update();
        }

        _lastReconnectAttempt = millis();
    } else {
        setLed(false);
        // 5 dakika boyunca baglanilamazsa yeniden baslat
        if (millis() - _lastReconnectAttempt > 300000UL) {
            Serial.println("[WiFi] 5 dakikadir baglanti yok, yeniden baslatiliyor...");
            delay(200);
            ESP.restart();
        }
    }
}

bool DLSNetwork::isConnected() {
    return WiFi.status() == WL_CONNECTED;
}

int DLSNetwork::getRSSI() {
    return isConnected() ? WiFi.RSSI() : 0;
}

unsigned long DLSNetwork::getEpochTime() {
    return _timeClient ? _timeClient->getEpochTime() : 0;
}

int DLSNetwork::getEpochDay() {
    unsigned long e = getEpochTime();
    return timeSynced() ? (int)(e / 86400UL) : 0;
}

bool DLSNetwork::timeSynced() {
    return getEpochTime() > 1600000000UL; // 2020'den sonrasi
}

int DLSNetwork::getMinutes() {
    return _timeClient ? _timeClient->getMinutes() : 0;
}

int DLSNetwork::getSeconds() {
    return _timeClient ? _timeClient->getSeconds() : 0;
}
