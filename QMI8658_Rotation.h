#pragma once
#include "wled.h"
#include <SensorQMI8658.hpp>   // lewisxhe/SensorLib @ ^0.2.2

/*
 * ══════════════════════════════════════════════════════════════════════
 *  Qmi8658Rotation Usermod  –  WLED 0.16  –  Waveshare ESP32-S3-Matrix
 * ══════════════════════════════════════════════════════════════════════
 *
 *  Funktion:
 *    Dreht alle aktiven 2-D-Segmente anhand der Beschleunigungsdaten
 *    des QMI8658 (I²C 0x6B, SDA=11, SCL=12).
 *    Vier Stufen: 0° / 90° CW / 180° / 270° CW.
 *    Zeigt die IMU-Temperatur im WLED-Info-Panel an.
 *
 *  Rotation – Achsenkonvention (Board flach, LEDs nach oben):
 *    ax >  threshold  → Board nach rechts geneigt  →  90° CW
 *    ax < -threshold  → Board nach links geneigt   → 270° CW
 *    ay < -threshold  → Board nach hinten geneigt  → 180°
 *    Sonst (Totzone)  → aktuelle Rotation beibehalten
 *
 *  Rotation wird über die eingebauten Segment-Flags realisiert:
 *    Rot   transpose  reverse  reverse_y
 *      0°      0         0         0
 *     90°      1         1         0
 *    180°      0         1         1
 *    270°      1         0         1
 *
 *  Konfigurierbare Parameter (UI → Config → Usermods → Qmi8658Rotation):
 *    enabled      – Usermod aktiv/inaktiv (default: true)
 *    threshold    – Kipp-Schwelle in g      (default: 0.35)
 *    interval_ms  – Poll-Intervall in ms    (default: 150)
 *    invert_x     – ax-Achse invertieren    (default: false)
 *    invert_y     – ay-Achse invertieren    (default: false)
 * ══════════════════════════════════════════════════════════════════════
 */

class Qmi8658Rotation : public Usermod {

  // ── Statischer Name (PROGMEM) ──────────────────────────────────────
public:
  static const char _name[];

  // ── Private Felder ────────────────────────────────────────────────
private:
  SensorQMI8658 _imu;

  bool     _imuOk          = false;
  float    _temperature     = NAN;     // zuletzt gelesene Temperatur (°C)
  uint8_t  _rotation        = 0;       // aktuelle Rotationsstufe (0–3)
  uint32_t _lastUpdateMs    = 0;

  // Konfiguration (mit Defaults)
  bool     _enabled         = true;
  float    _tiltThreshold   = 0.35f;   // g
  uint16_t _intervalMs      = 150;     // ms
  bool     _invertX         = false;
  bool     _invertY         = false;

  // ── Hilfsmethoden ────────────────────────────────────────────────

  /**
   * Setzt die drei Rotations-Flags eines Segments.
   * Alle anderen Flags (on, selected, mirror, …) bleiben unberührt.
   *
   *  rot  transpose  reverse  reverse_y
   *   0°      0         0         0
   *  90°      1         0         0
   * 180°      0         0         1
   * 270°      1         0         1
   */
  static void applyRotation(Segment &seg, uint8_t rot) {
    seg.transpose = false;
    seg.reverse   = false;
    seg.reverse_y = false;
    switch (rot & 0x03) {
      case 1:                          // 90°
        seg.reverse_y = true;
        break;
      case 2:                          // 180°
        seg.reverse_y = true;
        seg.transpose = true;
        break;
      case 3:                          // 270°
        break;
      default:                         // 0° USB port facing down 
        seg.transpose = true;  
        break;
    }
  }

  /**
   * Berechnet aus den Beschleunigungswerten die Rotationsstufe.
   * Innerhalb der Totzone wird die aktuelle Stufe beibehalten.
   */
  uint8_t accToRotation(float ax, float ay) const {
    const float cx = _invertX ? -ax : ax;
    const float cy = _invertY ? -ay : ay;

    if (fabsf(cx) >= fabsf(cy)) {
      // X-Achse dominant
      if (cx >  _tiltThreshold) return 1;   //  90° CW
      if (cx < -_tiltThreshold) return 3;   // 270° CW
    } else {
      // Y-Achse dominant
      if (cy < -_tiltThreshold) return 2;   // 180°
      if (cy >  _tiltThreshold) return 0;   //   0° aufrecht
    }
    return _rotation;  // Totzone → keine Änderung
  }

  // ── Usermod-Interface ────────────────────────────────────────────

public:

  // ──────────────────────────────────────────────────────────────────
  void setup() override {
    if (!_enabled) return;

    // Wire wird von WLED bereits via I2CSCLPIN/I2CSDAPIN initialisiert;
    // kein erneutes Wire.begin() nötig.
    if (!_imu.init(Wire, I2CSDAPIN, I2CSCLPIN, 0x6B)) {
      DEBUG_PRINTLN(F("[Qmi8658Rotation] QMI8658 Init FAILED – check I2C wiring"));
      return;
    }

    _imu.configAccelerometer(
      SensorQMI8658::ACC_RANGE_4G,
      SensorQMI8658::ACC_ODR_62_5Hz
    );
    _imu.enableAccelerometer();

    _imuOk = true;
    DEBUG_PRINTLN(F("[Qmi8658Rotation] QMI8658 bereit"));
  }

  // ──────────────────────────────────────────────────────────────────
  void loop() override {
    if (!_enabled || !_imuOk) return;
    if (millis() - _lastUpdateMs < _intervalMs) return;
    _lastUpdateMs = millis();

    float ax, ay, az;
    if (!_imu.getAccelerometer(ax, ay, az)) return;

    _temperature = _imu.getTemperature_C();

    const uint8_t newRot = accToRotation(ax, ay);
    if (newRot == _rotation) return;   // keine Änderung → fertig

    _rotation = newRot;

    // Rotation auf alle aktiven 2-D-Segmente anwenden
    const uint8_t n = strip.getSegmentsNum();
    for (uint8_t i = 0; i < n; i++) {
      Segment &seg = strip.getSegment(i);
      if (seg.isActive() && seg.is2D()) {
        applyRotation(seg, _rotation);
      }
    }
  }

  // ──────────────────────────────────────────────────────────────────
  // Info-Panel: Temperatur + aktuelle Rotation
  // ──────────────────────────────────────────────────────────────────
  void addToJsonInfo(JsonObject &root) override {
    if (!_imuOk) return;

    JsonObject user = root[F("u")];
    if (user.isNull()) user = root.createNestedObject(F("u"));

    // Temperatur-Zeile
    JsonArray tempArr = user.createNestedArray(F("IMU Temp"));
    if (!isnan(_temperature)) {
      // ArduinoJson serialisiert float direkt; 1 Dezimalstelle via String
      char buf[8];
      snprintf_P(buf, sizeof(buf), PSTR("%.1f"), _temperature);
      tempArr.add(buf);
      tempArr.add(F("°C"));
    } else {
      tempArr.add(F("---"));
      tempArr.add(F("°C"));
    }

    // Rotations-Zeile (Diagnose)
    JsonArray rotArr = user.createNestedArray(F("IMU Rot"));
    rotArr.add(static_cast<uint16_t>(_rotation) * 90u);
    rotArr.add(F("°"));
  }

  // ──────────────────────────────────────────────────────────────────
  // Konfiguration speichern / laden  (WLED Config → Usermods-Tab)
  // ──────────────────────────────────────────────────────────────────
  void addToConfig(JsonObject &root) override {
    JsonObject top = root.createNestedObject(FPSTR(_name));
    top[F("enabled")]     = _enabled;
    top[F("threshold")]   = _tiltThreshold;
    top[F("interval_ms")] = _intervalMs;
    top[F("invert_x")]    = _invertX;
    top[F("invert_y")]    = _invertY;
  }

  bool readFromConfig(JsonObject &root) override {
    JsonObject top = root[FPSTR(_name)];
    if (top.isNull()) return false;

    bool allPresent = true;
    allPresent &= getJsonValue(top[F("enabled")],     _enabled);
    allPresent &= getJsonValue(top[F("threshold")],   _tiltThreshold);
    allPresent &= getJsonValue(top[F("interval_ms")], _intervalMs);
    allPresent &= getJsonValue(top[F("invert_x")],    _invertX);
    allPresent &= getJsonValue(top[F("invert_y")],    _invertY);
    return allPresent;
  }

  // ──────────────────────────────────────────────────────────────────
  uint16_t getId() override { return 59; }  // USERMOD_ID_IMUBALANCE (lokal vergeben, kein offizieller Slot)
};

// ── PROGMEM-Definition steht in Qmi8658Rotation.cpp ────────────────