# BIE-IOT Semester Project: Air Quality & Voltage Monitor

## 1. Project Overview

In the project we use two M5Stack Fire nodes, one is a **Sensor Node** and the second is **Gateway**. The system monitors **air quality (eCO₂)** and **voltage levels**, exchanges data locally via **MQTT**, and dynamically adapts its behavior using a **closed local control loop**.

The Gateway operates as a **WiFi Access Point and local MQTT Broker**. When internet access is available, the Gateway also forwards all collected data to an **InfluxDB** instance for long-term storage and visualization, and if there is no internet the core functionality is saved.

The key idea is **adaptive sampling**: the nodes do voltage measurements on the Sensor Node automatically faster or slower based on the current air quality level.

---

## 2. System Architecture

### Architecture

```
+-------------------+        MQTT        +-------------------+        HTTP/MQTT
|   Sensor Node     | <----------------> |      Gateway      | <---------------->
|   (ESP32)         |   (local WiFi)     |   (ESP32)         |   InfluxDB
+-------------------+                    +-------------------+
        |                                            |
        |  SGP30 (eCO2)                              |  WiFi AP + STA
        |  ADC (Voltage)                             |  MQTT Broker
        |  Display                                   |  Control Logic
```

* Sensor Node connects only to the Gateway
* Gateway performs all decision-making
* Internet is optional and used only for data export

---

## 3. Components Description

### 3.1 Sensor Node

**Responsibilities:**

* Periodically measure:

  * **eCO₂ concentration** using the SGP30 sensor
  * **Voltage level** using the ESP32 ADC
* Publish measurements to MQTT topics
* Receive configuration updates from the Gateway
* Display runtime information on a local screen

**Connectivity:**

* Connects to Gateway WiFi AP
* Uses Gateway MQTT Broker (port 1883)

**Displayed information:**

* Current eCO₂ value (ppm)
* Measured voltage (V)
* Active voltage sampling period (ms)
* WiFi / MQTT connection status

---

### 3.2 Gateway

**Responsibilities:**

* Acts as **WiFi Access Point** for Sensor Nodes
* Connects as a station to external WiFi (`BI-IOT`)
* Runs a **local MQTT broker** (PicoMQTT)
* Subscribes to Node data topics
* Executes **control logic** based on eCO₂ levels
* Publishes configuration updates to Nodes
* Forwards all data to **InfluxDB** for visualization

---

## 4. Control Logic

### Control Policy

| eCO₂ Level (ppm) | Priority | Voltage Sampling Period |
| ---------------- | -------- | ----------------------- |
| < 800            | Low      | 5000 ms                 |
| 800 – 1200       | Medium   | 2000 ms                 |
| > 1200           | High     | 500 ms                  |

### Configuration Message Format

The Gateway publishes a JSON object to the configuration topic:

```json
{
  "voltage_period_ms": 2000
}
```

The Sensor Node applies the new configuration **immediately at runtime**, without reboot.

---

## 5. MQTT Topics

### Data Topics (Sensor Node → Gateway)

* `biiot/<id>/eco2` – eCO₂ concentration in ppm
* `biiot/<id>/voltage` – measured voltage value

### Configuration Topic (Gateway → Sensor Node)

* `biiot/<id>/config` – JSON configuration object

`<id>` uniquely identifies the Sensor Node.

---

## 6. Project Structure

The repository contains two independent PlatformIO projects and a shared module:

```
├── gateway/      # Source code for the Gateway (WiFi AP, MQTT Broker, Control Logic)
├── node/         # Source code for the Sensor Node (Sensors, Display, MQTT Client)
├── shared/       # Shared headers (MQTT topics, JSON helpers)
└── README.md     # Project documentation
```

---

## 7. Testing Scenarios

### Scenario 1 – Normal Air Quality

**Input:** eCO₂ < 800 ppm
**Expected Behavior:**

* Gateway sends `voltage_period_ms = 5000`
* Node performs slow voltage sampling

---

### Scenario 2 – Degraded Air Quality

**Input:** eCO₂ between 800 and 1200 ppm
**Expected Behavior:**

* Gateway sends `voltage_period_ms = 2000`
* Node increases voltage sampling rate

---

### Scenario 3 – Poor Air Quality

**Input:** eCO₂ > 1200 ppm
**Expected Behavior:**

* Gateway sends `voltage_period_ms = 500`
* Node switches to rapid voltage sampling

---

### Scenario 4 – Network Independence

**Input:** Internet connection unavailable
**Expected Behavior:**

* Local MQTT communication continues
* Control loop remains fully operational
* Only data forwarding to InfluxDB is affected

---