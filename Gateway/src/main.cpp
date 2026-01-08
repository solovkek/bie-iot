#include <M5Stack.h>
#include <WiFi.h>
#include <WiFiClient.h>

#include <PicoMQTT.h>

#include <ArduinoJson.h>

#include <InfluxDbClient.h>
#include <InfluxDbCloud.h>

using ::String;

static const char* AP_SSID = "M5_GATEWAY_AP"; 
static const char* AP_PASS = "12345678";

// my WiFi
static const char* STA_SSID = "Andrew's iPhone";
static const char* STA_PASS = "solovand";

static const char* TOPIC_CO2 = "project/co2";
static const char* TOPIC_VOLT = "project/voltage";
static const char* TOPIC_CONFIG  = "project/config";

static const uint16_t MQTT_PORT = 1883;

static const char* INFLUXDB_ORG = "BIE-IOT";
static const char* INFLUXDB_URL = "https://eu-central-1-1.aws.cloud2.influxdata.com";
static const char* INFLUXDB_TOKEN = "YDG4AMcMV3T4Fil_MxoLaeENvEt7GuTPDCD2mTGDjmLq5kTuVpulpJcoUfefEkb_QqRLLnyKPFGhZ_TO86e4eQ==";
static const char* INFLUXDB_BUCKET = "test-bucket";

InfluxDBClient influx(INFLUXDB_URL, INFLUXDB_ORG, INFLUXDB_BUCKET, INFLUXDB_TOKEN);
Point pCo2("co2");
Point pVolt("voltage");

PicoMQTT::Server mqttBroker;

static float last_co2 = NAN;
static float last_volt = NAN;
static uint32_t last_voltage_period_ms = 2000;

static bool influx_ok = false;
static uint32_t influx_fail = 0;


void publish_config(uint32_t periodMs){
  JsonDocument doc;
  doc["voltage_period_ms"] = periodMs;

  char out[128];
  serializeJson(doc, out, sizeof(out));

  mqttBroker.publish(TOPIC_CONFIG, out);
  last_voltage_period_ms = periodMs;
}

void try_influx_write(){
  if(WiFi.status() != WL_CONNECTED){
    influx_ok = false;
    return;
  }

  influx_ok = influx.validateConnection();
  if(!influx_ok){
    influx_fail++;
    return;
  }

  if(isfinite(last_co2)){
    pCo2.clearFields();
    pCo2.addField("ppm", last_co2);
    influx.writePoint(pCo2);
  }

  if(isfinite(last_volt)){
    pVolt.clearFields();
    pVolt.addField("v", last_volt);
    influx.writePoint(pVolt);
  }
}

uint32_t choose_voltage_period_ms(float co2Ppm){
  if(!isfinite(co2Ppm))
    return 2000;
  if(co2Ppm < 800.0f)
    return 5000;
  if(co2Ppm < 1200.0f)
    return 2000;
  
  return 500;
}

void start_wifi_ap(){
  WiFi.mode(WIFI_AP_STA);
  bool ok = WiFi.softAP(AP_SSID, AP_PASS);

  M5.Lcd.println(ok ? "AP ok" : "AP fail");
  M5.Lcd.setTextSize(1);
  M5.Lcd.print("AP IP: ");
  M5.Lcd.println(WiFi.softAPIP());
  M5.Lcd.setTextSize(2);
}

void connect_sta(){
  M5.Lcd.println("STA connect");
  WiFi.begin(STA_SSID, STA_PASS);

  uint32_t t0 = millis();
  while(WiFi.status() != WL_CONNECTED && millis() - t0 < 10000){
    delay(200);
    M5.Lcd.print(".");
  }

  M5.Lcd.println();

  if(WiFi.status() == WL_CONNECTED){
    M5.Lcd.print("STA IP: ");
    M5.Lcd.println(WiFi.localIP());
  }
  else{
    M5.Lcd.println("STA no conn");
  }
}

void set_mqtt_broker(){
  mqttBroker.subscribe(TOPIC_CO2, [](const char* topic, const char* payload){
    float v = atof(payload);
    last_co2 = v;

    uint32_t newPeriod = choose_voltage_period_ms(last_co2);
    if(newPeriod != last_voltage_period_ms)
      publish_config(newPeriod);
  });

  mqttBroker.subscribe(TOPIC_VOLT, [](const char* topic, const char* payload){
    float v = atof(payload);
    last_volt = v;
  });

  mqttBroker.begin();
  publishConfig(last_voltage_period_ms);
}

void setup() {
  M5.begin();

  influx.setInsecure();

  M5.Lcd.fillScreen(BLACK);
  M5.Lcd.setTextColor(WHITE, BLACK);
  M5.Lcd.setTextSize(2);
  M5.Lcd.setCursor(0, 0);
  M5.Lcd.println("Gateway");
  M5.Lcd.println("Starting");

  start_wifi_ap();
  connect_sta();

  influx.setWriteOptions(WriteOptions().batchSize(1).bufferSize(10));
  setup_mqtt_broker();

  Serial.println("Gateway ok");
}

void loop() {
  mqttBroker.loop();

  static uint32_t lastInfluxTry = 0;
  if(millis() - lastInfluxTry >= 3000){
    lastInfluxTry = millis();
    try_influx_write();

    M5.Lcd.setTextSize(1);
    M5.Lcd.setCursor(0, 180);
    M5.Lcd.printf("CO2: ");
    if (isfinite(last_co2)) M5.Lcd.printf("%.0f   \n", last_co2);
    else M5.Lcd.printf("NA   \n");

    M5.Lcd.printf("Voltage: ");
    if (isfinite(last_volt)) M5.Lcd.printf("%.3f   \n", last_volt);
    else M5.Lcd.printf("NA   \n");

    M5.Lcd.setCursor(0, 210);
    M5.Lcd.printf("INFLUX: %s %lu   ", influx_ok ? "ok" : "fail", (unsigned long)influx_fail);
    M5.Lcd.setTextSize(2); 
  }

  static uint32_t lastStaRetry = 0;
  if(WiFi.status() != WL_CONNECTED && millis() - lastStaRetry >= 15000){
    lastStaRetry = millis();
    connectSta();
  }
}
