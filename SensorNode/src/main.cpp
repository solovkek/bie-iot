#include <M5Stack.h>
#include <WiFi.h>
#include <WiFiClient.h>

#include <PubSubClient.h>
#include <ArduinoJson.h>

#include <Wire.h>
#include <Adafruit_SGP30.h>
#include <Adafruit_ADS1X15.h>

//wifi configuration
static const char* WIFI_SSID = "M5_GATEWAY_AP";
static const char* WIFI_PASS = "12345678";

//MQTT configuration
static const char* MQTT_HOST    = "192.168.4.1";
static const uint16_t MQTT_PORT = 1883;

//Topics for db
static const char* TOPIC_CO2    = "project/co2";
static const char* TOPIC_VOLT   = "project/voltage";
static const char* TOPIC_CONFIG = "project/config";

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

Adafruit_SGP30 sgp;
Adafruit_ADS1115 ads;

static float co2_ppm   = NAN;
static float voltage_v = NAN;
static float tvoc_ppb  = NAN;

static uint32_t voltage_period_ms = 2000;
static uint32_t last_screen      = 0;
static uint32_t last_sensor_retry = 0;
static uint32_t last_co2_send     = 0;
static uint32_t last_volt_send    = 0;

// config limits
static const uint32_t VOLTAGE_PERIOD_MIN   = 100;
static const uint32_t VOLTAGE_PERIOD_MAX   = 60000;

// voltage sanity limits
static const float VOLTAGE_MIN_V           = 0.0f;
static const float VOLTAGE_MAX_V           = 6.2f;

static bool sgpSensor = false;
static bool adsSensor = false;

void draw_screen(bool mqttOk){
  M5.Lcd.fillScreen(BLACK);
  M5.Lcd.setCursor(0, 0);
  M5.Lcd.setTextSize(2);

  M5.Lcd.printf("CO2: ");
  if (isfinite(co2_ppm)) M5.Lcd.printf("%.0f ppm\n", co2_ppm);
  else M5.Lcd.printf("NA\n");

  M5.Lcd.printf("Volt: ");
  if (isfinite(voltage_v)) M5.Lcd.printf("%.3f V\n", voltage_v);
  else M5.Lcd.printf("NA\n");

  M5.Lcd.printf("V per: %lu ms\n", (unsigned long)voltage_period_ms);
  M5.Lcd.printf("MQTT: %s\n", mqttOk ? "ok" : "no");

  M5.Lcd.setTextSize(1);
  M5.Lcd.printf("CO2 sensor: %s  Voltmeter: %s\n", sgpSensor ? "ok" : "fail", adsSensor ? "ok" : "fail");
}

void mqtt_callback(char* topic, byte* payload, unsigned int length){
  if (strcmp(topic, TOPIC_CONFIG) != 0) return;

  JsonDocument doc;
  if (deserializeJson(doc, payload, length)) return;

  if (doc["voltage_period_ms"].is<uint32_t>()){
    uint32_t newPeriod = doc["voltage_period_ms"].as<uint32_t>();
    if (newPeriod >= VOLTAGE_PERIOD_MIN && newPeriod <= VOLTAGE_PERIOD_MAX) {
      voltage_period_ms = newPeriod;
    }
  }
}

// non blocking MQTT reconnect
void mqtt_if_connected(){
  static uint32_t lastTry = 0;

  if (mqtt.connected()) return;

  uint32_t now = millis();
  if (now - lastTry < 2000) return;
  lastTry = now;

  String clientId = "node_";
  clientId += String((uint32_t)ESP.getEfuseMac(), HEX);

  if (mqtt.connect(clientId.c_str())) {
    mqtt.subscribe(TOPIC_CONFIG);
  }
}

void wifi_if_connected(){
  if (WiFi.status() == WL_CONNECTED) return;

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 8000) {
    delay(250);
  }
}

void check_sensors(){
  uint32_t now = millis();
  if (now - last_sensor_retry < 3000) return;
  last_sensor_retry = now;

  if (!sgpSensor) {
    sgpSensor = sgp.begin();
    if (sgpSensor) sgp.IAQinit();
  }

  if (!adsSensor) {
    adsSensor = ads.begin(0x49);
    if (adsSensor) ads.setGain(GAIN_TWOTHIRDS);
  }
}

void read_sgp(){
  if (!sgpSensor) return;
  if (sgp.IAQmeasure()) {
    co2_ppm = (float)sgp.eCO2;
    tvoc_ppb = (float)sgp.TVOC;
  }
}

void read_ads(){
  if (!adsSensor) return;

  int16_t raw = ads.readADC_SingleEnded(2);
  float v = ads.computeVolts(raw);

  // basic sanity clamp
  if (v < VOLTAGE_MIN_V) v = VOLTAGE_MIN_V;
  if (v > VOLTAGE_MAX_V) v = VOLTAGE_MAX_V;

  voltage_v = v;
}

void publish_float(const char* topic, float v){
  if (!mqtt.connected()) return;
  if (!isfinite(v)) return;

  char buf[24];
  dtostrf(v, 0, 3, buf);
  mqtt.publish(topic, buf, false);
}

void setup(){
  M5.begin();

  M5.Lcd.fillScreen(BLACK);
  M5.Lcd.setTextColor(WHITE, BLACK);

  Wire.begin(21, 22);

  // try once at boot
  sgpSensor = sgp.begin();
  if (sgpSensor) sgp.IAQinit();

  adsSensor = ads.begin(0x48);
  if (adsSensor) ads.setGain(GAIN_TWOTHIRDS);

  wifi_if_connected();

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(mqtt_callback);

  draw_screen(false);
}

void loop(){
  wifi_if_connected();
  mqtt_if_connected();
  mqtt.loop();

  uint32_t now = millis();

  // keep trying if something was not detected
  if (!sgpSensor || !adsSensor) {
    check_sensors();
  }

  if (now - last_co2_send >= 2000){
    last_co2_send = now;
    read_sgp();
    publish_float(TOPIC_CO2, co2_ppm);
  }

  if (now - last_volt_send >= voltage_period_ms){
    last_volt_send = now;
    read_ads();
    publish_float(TOPIC_VOLT, voltage_v);
  }

  if (now - last_screen >= 500){
    last_screen = now;
    draw_screen(mqtt.connected());
  }
}
