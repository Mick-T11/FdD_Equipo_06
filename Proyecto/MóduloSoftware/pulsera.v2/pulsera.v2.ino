#include <Arduino.h>
#include <Wire.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include "dashboard.h"
#include "oled_status.h"
#include "spectrum.h"

#if !defined(ARDUINO_ESP8266_WEMOS_D1MINI)
#error Selecciona LOLIN(WEMOS) D1 mini (clone) en Arduino IDE.
#endif

namespace {
constexpr uint32_t SAMPLE_RATE_HZ = 1000;
constexpr uint32_t FRAME_SAMPLES = 2048;
constexpr uint8_t AXES = 3;
constexpr uint8_t SAMPLE_BYTES = 12; // Accel XYZ then gyro XYZ, with temperature excluded from FIFO.
constexpr uint8_t CHUNK_SAMPLES = 8; // 96 bytes, within the ESP8266 Wire buffer.
constexpr uint32_t FRAME_TIMEOUT_MS = 3000;
constexpr uint32_t SENSOR_RETRY_MS = 2000;

constexpr uint8_t SAMPLE_RATE_DIVIDER = 0x19;
constexpr uint8_t FILTER_CONFIG = 0x1A;
constexpr uint8_t ACCEL_CONFIG = 0x1C;
constexpr uint8_t GYRO_CONFIG = 0x1B;
constexpr uint8_t FIFO_SOURCES = 0x23;
constexpr uint8_t INTERRUPT_ENABLE = 0x38;
constexpr uint8_t INTERRUPT_STATUS = 0x3A;
constexpr uint8_t USER_CONTROL = 0x6A;
constexpr uint8_t POWER_MANAGEMENT_1 = 0x6B;
constexpr uint8_t POWER_MANAGEMENT_2 = 0x6C;
constexpr uint8_t FIFO_COUNT = 0x72;
constexpr uint8_t FIFO_DATA = 0x74;
constexpr uint8_t SENSOR_ID = 0x75;
constexpr uint8_t FIFO_OVERFLOW = 0x10;

ESP8266WebServer server(80);
char wifiName[22];
char wifiPassword[17];
bool wifiReady = false;
OledStatus oled;
char panelAddress[16] = {};
uint32_t lastOledAttemptMs = 0;
uint32_t lastOledUpdateMs = 0;
uint32_t lastOledChunkMs = 0;
bool oledUpdated = false;
uint8_t mpuAddress = 0;
uint32_t lastSensorAttemptMs = 0;
uint32_t lastPollMs = 0;
uint32_t lastSampleMs = 0;
uint32_t lastFrameMs = 0;
uint32_t sequence = 0;
bool frameReady = false;
bool interrupted = false;
uint8_t writing = 0;
uint32_t sampleIndex = 0;
int64_t axisSums[6] = {};
double magnitudeSquares[2] = {};
float sensorSummaries[2][8] = {}; // Mean XYZ for each sensor, followed by vector RMS values.
uint32_t bootId = 0;
char commandToken[17];
uint32_t lastServedSequence = 0;
uint32_t quietUntilMs = 0;
constexpr uint8_t MOTOR_A1 = D6, MOTOR_A2 = D7, MOTOR_B1 = D5, MOTOR_B2 = D8;
constexpr uint8_t SLEEP_PIN = D0, FAULT_PIN = D1;
constexpr uint32_t MOTOR_PULSE_MS = 300;
constexpr uint32_t MOTOR_REST_MS = 3000;
uint32_t motorNonce = 1;
uint32_t lastMotorStopMs = 0;
bool csvReady = false;
bool motorFault = false;

void stopMotors() {
  digitalWrite(SLEEP_PIN, LOW);
  digitalWrite(MOTOR_A1, LOW);
  digitalWrite(MOTOR_A2, LOW);
  digitalWrite(MOTOR_B1, LOW);
  digitalWrite(MOTOR_B2, LOW);
}

void beginMotors() {
  stopMotors();
  for (uint8_t pin : {SLEEP_PIN, MOTOR_A1, MOTOR_A2, MOTOR_B1, MOTOR_B2}) pinMode(pin, OUTPUT);
  pinMode(FAULT_PIN, INPUT); // External 10–12 kOhm pull-up to 3V3.
  lastMotorStopMs = millis() - MOTOR_REST_MS;
}

void clearSummary() {
  for (auto& sum : axisSums) sum = 0;
  for (auto& sum : magnitudeSquares) sum = 0;
}

// Binary frames carry three raw accelerometer axes, in Xtensa little-endian order.
int16_t frames[2][FRAME_SAMPLES][AXES];

bool writeRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(mpuAddress);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readRegisters(uint8_t reg, uint8_t* output, size_t length) {
  Wire.beginTransmission(mpuAddress);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(mpuAddress, length, true) != length) {
    while (Wire.available()) Wire.read();
    return false;
  }

  for (size_t i = 0; i < length; ++i) output[i] = Wire.read();
  return true;
}

bool resetFifo() {
  uint8_t status = 0;
  return writeRegister(USER_CONTROL, 0x00)
      && writeRegister(USER_CONTROL, 0x04)
      && readRegisters(INTERRUPT_STATUS, &status, sizeof(status))
      && writeRegister(USER_CONTROL, 0x40);
}

bool beginSensor() {
  for (uint8_t candidate : {0x68, 0x69}) {
    mpuAddress = candidate;
    uint8_t id = 0;
    if (readRegisters(SENSOR_ID, &id, sizeof(id)) && id == 0x68
        && writeRegister(POWER_MANAGEMENT_1, 0x01)) {
      delay(100);
      // The 184 Hz accelerometer filter still passes vibration above its cutoff with attenuation.
      if (writeRegister(POWER_MANAGEMENT_2, 0x00)
          && writeRegister(FILTER_CONFIG, 0x01)
          && writeRegister(SAMPLE_RATE_DIVIDER, 0x00)
          && writeRegister(ACCEL_CONFIG, 0x08) // +/-4 g, 8192 counts per g
          && writeRegister(GYRO_CONFIG, 0x00) // +/-250 deg/s, 131 counts per deg/s
          && writeRegister(FIFO_SOURCES, 0x78) // Accel XYZ and gyro XYZ
          && writeRegister(INTERRUPT_ENABLE, FIFO_OVERFLOW)
          && resetFifo()) {
        lastSampleMs = millis();
        Serial.printf("MPU6050 detectado en 0x%02X.\n", candidate);
        return true;
      }
    }
  }
  mpuAddress = 0;
  return false;
}

void discardFrame() {
  if (!interrupted) ++sequence; // Expose the break even if the panel missed the 503 response.
  frameReady = false;
  interrupted = true;
  sampleIndex = 0;
  clearSummary();
}

void sensorOffline() {
  mpuAddress = 0;
  discardFrame();
  lastSensorAttemptMs = millis();
  Serial.println(F("MPU6050 sin datos. Se reintentara la conexion I2C."));
}

void sampleSensor() {
  const uint32_t now = millis();
  if (quietUntilMs) {
    if (int32_t(now - quietUntilMs) < 0) return;
    quietUntilMs = 0;
    if (!resetFifo() || !writeRegister(FIFO_SOURCES, 0x78)) {
      sensorOffline();
      return;
    }
    lastSampleMs = now;
  }
  if (!mpuAddress) {
    if (now - lastSensorAttemptMs >= SENSOR_RETRY_MS) {
      lastSensorAttemptMs = now;
      beginSensor();
    }
    return;
  }

  if (now - lastPollMs < 4) return;
  lastPollMs = now;
  uint8_t countBytes[2];
  uint8_t status = 0;
  if (!readRegisters(FIFO_COUNT, countBytes, sizeof(countBytes))
      || !readRegisters(INTERRUPT_STATUS, &status, sizeof(status))) {
    sensorOffline();
    return;
  }

  const uint16_t pendingBytes = (uint16_t(countBytes[0]) << 8) | countBytes[1];
  // Drop a window before a nearly full FIFO can overwrite its oldest samples.
  if ((status & FIFO_OVERFLOW) || pendingBytes >= 900) {
    discardFrame();
    if (resetFifo()) lastSampleMs = millis();
    else sensorOffline();
    return;
  }

  const uint8_t count = min<unsigned>(pendingBytes / SAMPLE_BYTES, CHUNK_SAMPLES);
  if (!count) {
    if (now - lastSampleMs > 100) sensorOffline();
    return;
  }

  uint8_t data[CHUNK_SAMPLES * SAMPLE_BYTES];
  if (!readRegisters(FIFO_DATA, data, count * SAMPLE_BYTES)) {
    sensorOffline();
    return;
  }

  lastSampleMs = millis();
  for (uint8_t i = 0; i < count; ++i) {
    for (uint8_t axis = 0; axis < 6; ++axis) {
      const uint8_t* bytes = data + i * SAMPLE_BYTES + 2 * axis;
      const uint16_t word = (uint16_t(bytes[0]) << 8) | bytes[1];
      const int16_t value = static_cast<int16_t>(word);
      if (axis < AXES) frames[writing][sampleIndex][axis] = value;
      axisSums[axis] += value;
      magnitudeSquares[axis / 3] += double(value) * value;
    }
    if (++sampleIndex == FRAME_SAMPLES) {
      for (uint8_t axis = 0; axis < 6; ++axis) {
        const float scale = axis < 3 ? 9.80665f / 8192.0f : 1.0f / 131.0f;
        sensorSummaries[writing][axis] = float(axisSums[axis]) / FRAME_SAMPLES * scale;
      }
      sensorSummaries[writing][6] = sqrt(magnitudeSquares[0] / FRAME_SAMPLES) * 9.80665f / 8192.0f;
      sensorSummaries[writing][7] = sqrt(magnitudeSquares[1] / FRAME_SAMPLES) / 131.0f;
      clearSummary();
      writing ^= 1;
      sampleIndex = 0;
      ++sequence;
      lastFrameMs = lastSampleMs;
      frameReady = true;
      interrupted = false;
    }
  }
}

bool sensorFrameFresh() {
  return mpuAddress && frameReady && millis() - lastFrameMs < FRAME_TIMEOUT_MS;
}

void sendFrame() {
  server.sendHeader(F("Cache-Control"), F("no-store"));
  if (!sensorFrameFresh()) {
    const char* state = !mpuAddress ? "sensor_offline" : interrupted ? "interrupted" : "waiting";
    char body[48];
    snprintf(body, sizeof(body), "{\"status\":\"%s\"}", state);
    server.send(503, F("application/json"), body);
    return;
  }

  const uint32_t header[] = {0x32564C50, bootId, sequence, SAMPLE_RATE_HZ * 1000, FRAME_SAMPLES, lastFrameMs};
  const auto& frame = frames[writing ^ 1];
  const auto& summary = sensorSummaries[writing ^ 1];
  WiFiClient client = server.client();
  client.setTimeout(80);
  server.setContentLength(sizeof(header) + sizeof(summary) + sizeof(frame));
  server.send(200, F("application/octet-stream"), "");
  if (client.write(reinterpret_cast<const uint8_t*>(header), sizeof(header)) == sizeof(header)
      && client.write(reinterpret_cast<const uint8_t*>(summary), sizeof(summary)) == sizeof(summary)
      && client.write(reinterpret_cast<const uint8_t*>(frame), sizeof(frame)) == sizeof(frame)) {
    lastServedSequence = sequence;
  }
}

bool validCommand() {
  if (server.header("X-Pulsera-Token") != commandToken) {
    server.send(403, F("application/json"), F("{\"error\":\"session\"}"));
    return false;
  }
  return true;
}

void sendState() {
  char body[256];
  const uint32_t elapsed = millis() - lastMotorStopMs;
  const uint32_t remaining = elapsed < MOTOR_REST_MS ? MOTOR_REST_MS - elapsed : 0;
  snprintf(body, sizeof(body),
      "{\"boot\":%lu,\"token\":\"%s\",\"nonce\":%lu,\"csvReady\":%s,\"fault\":%s,\"fresh\":%s,\"cooldownMs\":%lu}",
      (unsigned long)bootId, commandToken, (unsigned long)motorNonce,
      csvReady ? "true" : "false", motorFault ? "true" : "false",
      sensorFrameFresh() ? "true" : "false", (unsigned long)remaining);
  server.sendHeader(F("Cache-Control"), F("no-store"));
  server.send(200, F("application/json"), body);
}

void acknowledgeCsv() {
  if (!validCommand()) return;
  const String exported = server.arg("sequence");
  // A downloaded record must refer to an actual complete frame served in this boot.
  if (!lastServedSequence || !sensorFrameFresh() || exported.length() == 0
      || exported.length() > 10 || strspn(exported.c_str(), "0123456789") != exported.length()) {
    server.send(409, F("application/json"), F("{\"error\":\"data\"}"));
    return;
  }
  const unsigned long exportedSequence = strtoul(exported.c_str(), nullptr, 10);
  if (!exportedSequence || exportedSequence > lastServedSequence) {
    server.send(409, F("application/json"), F("{\"error\":\"data\"}"));
    return;
  }
  csvReady = true;
  sendState();
}

void pulseMotor() {
  if (!validCommand()) return;
  const String channel = server.arg("channel");
  if (channel != "A" && channel != "B") {
    server.send(400, F("application/json"), F("{\"error\":\"channel\"}"));
    return;
  }
  if (!csvReady || !sensorFrameFresh() || motorFault || millis() - lastMotorStopMs < MOTOR_REST_MS
      || server.arg("nonce") != String(motorNonce)) {
    server.send(409, F("application/json"), F("{\"error\":\"locked\"}"));
    return;
  }
  ++motorNonce; // Consume before the pulse so a repeated HTTP command cannot repeat it.
  discardFrame();
  if (!writeRegister(FIFO_SOURCES, 0x00)) {
    sensorOffline();
    server.send(503, F("application/json"), F("{\"error\":\"sensor\"}"));
    return;
  }
  digitalWrite(SLEEP_PIN, HIGH);
  delay(2);
  motorFault = digitalRead(FAULT_PIN) == LOW;
  if (!motorFault) {
    const uint32_t startedAt = millis();
    digitalWrite(channel == "A" ? MOTOR_A1 : MOTOR_B1, HIGH);
    // No HTTP requests, display writes or sensor transfers run while the motor is on.
    while (millis() - startedAt < MOTOR_PULSE_MS) {
      if (digitalRead(FAULT_PIN) == LOW) { motorFault = true; break; }
      delay(1);
    }
  }
  stopMotors();
  lastMotorStopMs = millis();
  quietUntilMs = lastMotorStopMs + 1000; // Discard spin-down and resume with a fresh FIFO window.
  if (motorFault) server.send(409, F("application/json"), F("{\"error\":\"fault\"}"));
  else sendState();
}

void updateOled() {
  const uint32_t now = millis();
  if (!oled.ok) {
    oledUpdated = false;
    if (now - lastOledAttemptMs < 2000) return;
    lastOledAttemptMs = now;
    if (!oled.begin(0x3C) && !oled.begin(0x3D)) return;
  }

  if (oled.idle() && (!oledUpdated || now - lastOledUpdateMs >= 500)) {
    const char* sensorState = !mpuAddress ? "MPU6050 SIN DATOS"
        : sensorFrameFresh() ? "MPU6050 OK" : "TOMANDO MUESTRAS";
    oled.screen("PULSERA V2", wifiReady ? wifiName : "SIN WIFI", panelAddress, sensorState);
    lastOledUpdateMs = now;
  }
  if (now - lastOledChunkMs >= 2) {
    lastOledChunkMs = now;
    oled.pump();
    if (oled.ok && oled.idle()) oledUpdated = true;
  }
}

void printStatus() {
  Serial.printf("MPU6050=%s, ventana=%lu, OLED=%s\n", sensorFrameFresh() ? "OK" : mpuAddress ? "ESPERA" : "SIN DATOS",
                static_cast<unsigned long>(sequence), oled.ok && oledUpdated ? "OK" : "SIN DATOS");
}

void printWifiDetails() {
  if (!wifiReady) {
    Serial.println(F("No se pudo iniciar la red Wi-Fi."));
    return;
  }
  Serial.printf("\nRed Wi-Fi: %s\nClave: %s\nPanel: http://%s/\n",
                wifiName, wifiPassword, panelAddress);
  Serial.println(F("Envia ? para ver la clave o ! para consultar sensores."));
}

void beginWifi() {
  WiFi.persistent(false);
  if (!WiFi.mode(WIFI_AP)) return;

  snprintf(wifiName, sizeof(wifiName), "Pulsera-%06X", unsigned(ESP.getChipId()));
  snprintf(wifiPassword, sizeof(wifiPassword), "12345678");
  wifiReady = WiFi.softAP(wifiName, wifiPassword, 1, false, 2);
  if (!wifiReady) return;
  WiFi.softAPIP().toString().toCharArray(panelAddress, sizeof(panelAddress));

  server.on("/", HTTP_GET, [] {
    server.sendHeader(F("Cache-Control"), F("no-store"));
    server.send_P(200, PSTR("text/html; charset=utf-8"), DASHBOARD_HTML);
  });
  server.on("/spectrum.js", HTTP_GET, [] {
    server.sendHeader(F("Cache-Control"), F("no-store"));
    server.send_P(200, PSTR("text/javascript; charset=utf-8"), SPECTRUM_JS);
  });
  server.on("/api/frame", HTTP_GET, sendFrame);
  server.collectHeaders("X-Pulsera-Token");
  server.on("/api/state", HTTP_GET, sendState);
  server.on("/api/export", HTTP_POST, acknowledgeCsv);
  server.on("/api/motor", HTTP_POST, pulseMotor);
  server.onNotFound([] { server.send(404, F("text/plain"), F("Ruta no encontrada.")); });
  server.begin();
}
} // namespace

void setup() {
  beginMotors();
  Serial.begin(115200);
  bootId = ESP.random();
  snprintf(commandToken, sizeof(commandToken), "%08lX%08lX", (unsigned long)ESP.random(), (unsigned long)ESP.random());
  Wire.begin(D2, D4); // SDA y SCL del montaje Plan B
  Wire.setClock(400000);
  Wire.setClockStretchLimit(2500);
  beginWifi();
  lastOledAttemptMs = millis() - 2000;
  updateOled();
  printWifiDetails();
  lastSensorAttemptMs = millis();
  if (!beginSensor()) Serial.println(F("MPU6050 sin respuesta en 0x68 y 0x69."));
}

void loop() {
  sampleSensor();
  updateOled();
  if (wifiReady) server.handleClient();
  if (Serial.available()) {
    const int command = Serial.read();
    if (command == '?') printWifiDetails();
    if (command == '!') printStatus();
  }
  yield();
}
