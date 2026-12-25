// tasks/task_comms.cpp - Wi-Fi + MQTT link to the Raspberry Pi (element E14).
// Offline mode (WIFI_SSID empty): telemetry JSON is printed to Serial instead,
// and commands are read from Serial, so the Pi can use a USB cable (LINK=serial).
#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include "../app/app.h"
#include "../app/timing.h"
#include "../config.h"
#include "../core/codecs.h"

static WiFiClient net;
static PubSubClient mqtt(net);

static void onMessage(char* topic, byte* payload, unsigned int len) {
  char text[24];
  unsigned int n = len < sizeof(text) - 1 ? len : sizeof(text) - 1;
  memcpy(text, payload, n);
  text[n] = 0;
  Command c = parseCommand(text);
  if (c == Command::NONE) { Serial.printf("[comms] unknown command '%s'\n", text); return; }
  bool sim = c >= Command::SIM_DRY;
  if (!sim) timing::commandUs = micros();   // E04: command -> actuator latency starts here
  xQueueSend(sim ? app::qSimCmd : app::qCommand, &c, 0);
  Serial.printf("[comms] command %s (%s)\n", text, topic);
}

static bool online() { return strlen(WIFI_SSID) > 0; }

// Offline mode: commands arrive as text lines on the USB serial port (pi/gateway LINK=serial).
static void pollSerialCommands() {
  static char line[24];
  static size_t n = 0;
  while (Serial.available() > 0) {
    char ch = (char)Serial.read();
    if (ch == '\n' || ch == '\r') {
      if (n) { line[n] = 0; onMessage((char*)"serial", (byte*)line, n); n = 0; }
    } else if (n < sizeof(line) - 1) {
      line[n++] = ch;
    }
  }
}

static void keepConnected() {
  static uint32_t lastTry = 0;
  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - lastTry > 5000) { lastTry = millis(); WiFi.disconnect(); WiFi.begin(WIFI_SSID, WIFI_PASS); }
    return;
  }
  if (!mqtt.connected() && millis() - lastTry > 3000) {
    lastTry = millis();
    // Last Will: if the ESP32 drops off, the broker publishes "0" on greenhouse/online for us.
    if (mqtt.connect(MQTT_CLIENT, nullptr, nullptr, TOPIC_ONLINE, 0, true, "0")) {
      mqtt.publish(TOPIC_ONLINE, "1", true);
      mqtt.subscribe(TOPIC_CMD);
      Serial.println("[comms] MQTT connected");
    }
  }
}

void taskComms(void*) {
  app::noteCore(app::T_COMMS);
  if (online()) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setCallback(onMessage);
    mqtt.setBufferSize(512);
  } else {
    Serial.println("[comms] offline mode: telemetry on Serial (set WIFI_SSID in config.h for MQTT)");
  }

  char json[512];
  uint32_t lastTelemetry = 0;
  for (;;) {
    // Wake up when control notifies a state change, or after 100 ms to service MQTT.
    bool event = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100)) > 0;
    if (online()) { keepConnected(); mqtt.loop(); }
    else pollSerialCommands();

    bool periodic = millis() - lastTelemetry >= SENSOR_PERIOD_MS;
    if (event || periodic) {
      Snapshot s = app::snapshot();
      s.wifi = WiFi.status() == WL_CONNECTED;
      s.mqtt = mqtt.connected();
      formatTelemetry(json, sizeof json, s, millis() / 1000);
      if (online() && s.mqtt) mqtt.publish(event ? TOPIC_EVENT : TOPIC_TELEMETRY, json);
      else Serial.printf("%s %s\n", event ? "EVT" : "TEL", json);   // offline: Serial line
      if (periodic) lastTelemetry = millis();
      app::update([&](Snapshot& st) { st.wifi = s.wifi; st.mqtt = s.mqtt; });
    }
    app::heartbeat(app::T_COMMS);
  }
}
