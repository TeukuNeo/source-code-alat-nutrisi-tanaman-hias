#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>

#define RXD2 16
#define TXD2 17
#define LED_KURANG 27
#define LED_IDEAL 26
#define LED_BERLEBIH 25
#define BUZZER_PIN 18

// ===== KALIBRASI NPK =====
// Ganti faktor berikut sesuai dengan hasil uji laboratorium atau alat referensi.
// Jika sensor sudah mengeluarkan ppm, set semua ke 1.0.
#define KALIBRASI_N 1.0f  // misal: 0.95 jika pembacaan terlalu tinggi 5%
#define KALIBRASI_P 1.0f
#define KALIBRASI_K 1.0f

const char* ssid = "AgamJohor";
const char* password = "10101010";

const char* mqtt_server = "5669f244265842758bfbeaeb30ba143e.s1.eu.hivemq.cloud";
const int mqtt_port = 8883;
const char* mqtt_username = "TeukuNeoQuinn";
const char* mqtt_password = "T3UKUquinn*";

unsigned long lastWifiReconnect = 0;
const unsigned long wifiReconnectInterval = 10000;  // 10 detik
unsigned long lastMQTTReconnect = 0;
const unsigned long mqttReconnectInterval = 5000;

unsigned long lcdMillis = 0;

const unsigned long lcdInterval = 2000;

byte lcdPage = 0;

// ===== TIMER PENGUKURAN =====
bool probeDiTanah = false;

unsigned long waktuMulai = 0;

const unsigned long DURASI_TIMER = 5000;  // 5 detik

enum MeasurementState {
  MENUNGGU_PROBE,
  MENGUKUR,
  TAMPIL_HASIL
};

MeasurementState measurementState = MENUNGGU_PROBE;

enum BuzzerMode {

  BUZZER_OFF,

  BUZZER_BOOT,

  BUZZER_PROBE,

  BUZZER_IDEAL_ONCE,

  BUZZER_KURANG,

  BUZZER_BERLEBIH

};

BuzzerMode buzzerMode = BUZZER_OFF;
unsigned long buzzerTimer = 0;
bool buzzerState = false;
bool probeBeepDone = false;
bool buzzerOutput = false;
unsigned long buzzerLastChange = 0;
byte buzzerStep = 0;

WiFiClientSecure espClient;
PubSubClient client(espClient);

// LCD 16x2
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Modbus request
const byte requestFrame[] = {
  0x01, 0x03, 0x00, 0x00,
  0x00, 0x07, 0x04, 0x08
};

// Response buffer
byte response[19];

uint16_t nitrogen = 0;
uint16_t fosfor = 0;
uint16_t kalium = 0;

float ph = 0;
float suhu = 0;
float kelembaban = 0;
float ec = 0;

// ============================
// STATUS TANAH
// ============================

int kurang = 0;
int ideal = 0;
int berlebih = 0;

// ============================
// TIMER
// ============================

unsigned long previousMillis = 0;
const long intervalSensor = 3000;
const long intervalStandby = 3000;
const long intervalMeasuring = 80;

// ============================
// STATUS NUTRISI
// ============================

String kondisiTanah() {
  if (kurang > ideal && kurang > berlebih) {
    return "Kurang";
  } else if (berlebih > kurang && berlebih > ideal) {
    return "Berlebih";
  } else {
    return "Ideal";
  }
}

String statusNitrogen(uint16_t n) {
  if (n < 300)
    return "Kurang";
  else if (n > 600)
    return "Berlebih";
  else
    return "Ideal";
}

String statusFosfor(uint16_t p) {
  if (p < 10)
    return "Kurang";
  else if (p > 25)
    return "Berlebih";
  else
    return "Ideal";
}

String statusKalium(uint16_t k) {
  if (k < 176)
    return "Kurang";
  else if (k > 312)
    return "Berlebih";
  else
    return "Ideal";
}

String statusSuhu(float temperature) {
  if (temperature < 13) {
    return "Kurang";
  } else if (temperature > 25) {
    return "Berlebih";
  } else {
    return "Ideal";
  }
}

String statusKelembaban(float humidity) {
  if (humidity < 55) {
    return "Kurang";
  } else if (humidity > 80) {
    return "Berlebih";
  } else {
    return "Ideal";
  }
}

String statusPH(float potentialHydrogen) {
  if (potentialHydrogen < 5.5) {
    return "Kurang";
  } else if (potentialHydrogen > 7.0) {
    return "Berlebih";
  } else {
    return "Ideal";
  }
}

String statusKonduktivitasListrik(float ec) {
  if (ec < 2) {
    return "Kurang";
  } else if (ec > 4) {
    return "Berlebih";
  } else {
    return "Ideal";
  }
}

// =========================
// WIFI CONNECT
// =========================

void connectWiFi() {
  Serial.print("Connecting WiFi");

  if (WiFi.status() == WL_CONNECTED)
    return;

  WiFi.begin(ssid, password);

  Serial.println();
  Serial.println("WiFi Connected");
  Serial.println(WiFi.localIP());
}

// =========================
// MQTT CONNECT
// =========================

void reconnectMQTT() {

  while (!client.connected()) {

    Serial.println("Mencoba MQTT...");

    if (client.connect("ESP32Client_SmartMonitoring", mqtt_username, mqtt_password)) {

      Serial.println("MQTT Connected");

    } else {

      Serial.print("MQTT Failed : ");
      Serial.println(client.state());

      Serial.println("Retry MQTT 5 detik...");
      delay(5000);
    }
  }
}

// =========================
// LCD DISPLAY
// =========================

void tampilLCD() {

  if (millis() - lcdMillis < lcdInterval)
    return;

  lcdMillis = millis();

  lcd.clear();

  switch (lcdPage) {

    case 0:

      lcd.setCursor(0, 0);
      lcd.print("H:");
      lcd.print(kelembaban, 1);
      lcd.print("%");

      lcd.setCursor(9, 0);
      lcd.print("pH:");
      lcd.print(ph, 1);

      lcd.setCursor(0, 1);
      lcd.print("T:");
      lcd.print(suhu, 1);

      lcd.setCursor(8, 1);
      lcd.print("EC:");
      lcd.print(ec, 1);

      break;

    case 1:

      lcd.setCursor(0, 0);
      lcd.print("Nitrogen");

      lcd.setCursor(0, 1);
      lcd.print(nitrogen);
      lcd.print(" ppm");

      break;

    case 2:

      lcd.setCursor(0, 0);
      lcd.print("Fosfor");

      lcd.setCursor(0, 1);
      lcd.print(fosfor);
      lcd.print(" ppm");

      break;

    case 3:

      lcd.setCursor(0, 0);
      lcd.print("Kalium");

      lcd.setCursor(0, 1);
      lcd.print(kalium);
      lcd.print(" ppm");

      break;

    case 4:

      lcd.setCursor(0, 0);
      lcd.print("Status");

      lcd.setCursor(0, 1);
      lcd.print(kondisiTanah());

      break;
  }

  lcdPage++;

  if (lcdPage > 4)
    lcdPage = 0;
}

// =========================
// MQTT PUBLISH
// =========================

void publishMQTT() {
  client.publish("smartmonitoring/tanah/kondisi", kondisiTanah().c_str());

  client.publish("smartmonitoring/tanah/nitrogen", String(nitrogen).c_str());

  client.publish("smartmonitoring/tanah/fosfor", String(fosfor).c_str());

  client.publish("smartmonitoring/tanah/kalium", String(kalium).c_str());

  client.publish("smartmonitoring/tanah/ph", String(ph).c_str());

  client.publish("smartmonitoring/tanah/suhu", String(suhu).c_str());

  client.publish("smartmonitoring/tanah/kelembaban", String(kelembaban).c_str());

  client.publish("smartmonitoring/tanah/ec", String(ec).c_str());
}

void updateLED(String kondisi) {
  digitalWrite(LED_KURANG, LOW);
  digitalWrite(LED_IDEAL, LOW);
  digitalWrite(LED_BERLEBIH, LOW);

  if (kondisi == "Kurang") {
    digitalWrite(LED_KURANG, HIGH);
  } else if (kondisi == "Ideal") {
    digitalWrite(LED_IDEAL, HIGH);
  } else if (kondisi == "Berlebih") {
    digitalWrite(LED_BERLEBIH, HIGH);
  }
}

void blinkSemuaLED() {
  static unsigned long lastBlink = 0;
  static bool ledState = false;

  if (millis() - lastBlink >= 300) {
    lastBlink = millis();

    ledState = !ledState;

    digitalWrite(LED_KURANG, ledState);
    digitalWrite(LED_IDEAL, ledState);
    digitalWrite(LED_BERLEBIH, ledState);
  }
}

void readSensor() {

  while (Serial2.available()) {
    Serial2.read();
  }

  Serial2.write(requestFrame, sizeof(requestFrame));

  delay(100);

  if (Serial2.available() >= 19) {

    Serial2.readBytes(response, 19);

    if (response[0] == 0x01 && response[1] == 0x03) {

      kelembaban =
        ((response[3] << 8) | response[4]) / 10.0;

      suhu =
        ((response[5] << 8) | response[6]) / 10.0;

      ec =
        ((response[7] << 8) | response[8]) / 1000.0;

      ph =
        ((response[9] << 8) | response[10]) / 10.0;

      // Baca nilai mentah
      uint16_t rawN = (response[11] << 8) | response[12];
      uint16_t rawP = (response[13] << 8) | response[14];
      uint16_t rawK = (response[15] << 8) | response[16];

      // Terapkan kalibrasi (bisa juga menggunakan rumus linear: ppm = a * raw + b)
      nitrogen = (uint16_t)(rawN * KALIBRASI_N);
      fosfor = (uint16_t)(rawP * KALIBRASI_P);
      kalium = (uint16_t)(rawK * KALIBRASI_K);

      // =====================
      // DETEKSI PROBE
      // =====================

      // Probe baru ditancapkan
      if (measurementState == MENUNGGU_PROBE && kelembaban > 5) {
        mulaiPengukuran();
        return;
      }

      // Probe dicabut
      if (kelembaban <= 5) {

        kembaliKeStandby();
        return;
      }

      // =====================
      // VALIDASI DATA
      // =====================

      if (ph > 14 || suhu > 100 || kelembaban > 100 || ec > 20) {

        Serial.println("Invalid Sensor Value");
        return;
      }

      // Selama masih proses timer,
      // jangan tampilkan status apapun
      if (measurementState != TAMPIL_HASIL) {
        return;
      }

      // =====================
      // RESET STATUS
      // =====================

      kurang = 0;
      ideal = 0;
      berlebih = 0;

      // =====================
      // HITUNG STATUS
      // =====================

      String statusList[7] = {
        statusNitrogen(nitrogen),
        statusFosfor(fosfor),
        statusKalium(kalium),
        statusSuhu(suhu),
        statusKelembaban(kelembaban),
        statusPH(ph),
        statusKonduktivitasListrik(ec)
      };

      for (int i = 0; i < 7; i++) {

        if (statusList[i] == "Kurang") {
          kurang++;
        }

        else if (statusList[i] == "Ideal") {
          ideal++;
        }

        else {
          berlebih++;
        }
      }

      // =====================
      // SERIAL MONITOR
      // =====================

      Serial.println("===== SENSOR =====");

      Serial.print("Humidity : ");
      Serial.print(kelembaban);
      Serial.println(" %");

      Serial.print("Temp     : ");
      Serial.print(suhu);
      Serial.println(" C");

      Serial.print("EC       : ");
      Serial.print(ec);
      Serial.println(" mS/cm");

      Serial.print("pH       : ");
      Serial.println(ph);

      Serial.print("Nitrogen : ");
      Serial.print(nitrogen);
      Serial.println(" ppm");

      Serial.print("Fosfor   : ");
      Serial.print(fosfor);
      Serial.println(" ppm");

      Serial.print("Kalium   : ");
      Serial.print(kalium);
      Serial.println(" ppm");

      Serial.print("Kondisi  : ");
      Serial.println(kondisiTanah());

      Serial.println("==================");

      updateIndikator();

      if (client.connected()) {
        publishMQTT();
      }

    } else {

      Serial.println("Invalid Response");
    }

  } else {

    Serial.println("Sensor Offline");

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Sensor Offline");
  }
}

void mulaiPengukuran() {
  measurementState = MENGUKUR;
  buzzerMode = BUZZER_PROBE;
  waktuMulai = millis();
  digitalWrite(LED_KURANG, LOW);
  digitalWrite(LED_IDEAL, LOW);
  digitalWrite(LED_BERLEBIH, LOW);
  lcd.clear();
}

void tampilTimer() {
  static int detikLama = -1;

  int detik = (millis() - waktuMulai) / 1000;

  if (detik != detikLama) {
    detikLama = detik;

    lcd.clear();

    lcd.setCursor(0, 0);
    lcd.print("Mengukur Tanah");

    lcd.setCursor(0, 1);
    lcd.print("Timer : ");
    lcd.print(detik);
    lcd.print("/5");
  }
}

void updateBuzzer() {
  unsigned long now = millis();

  switch (buzzerMode) {

    case BUZZER_BOOT:

      if (!buzzerOutput) {

        digitalWrite(BUZZER_PIN, HIGH);

        buzzerOutput = true;

        buzzerLastChange = now;
      }

      if (now - buzzerLastChange >= 80) {

        digitalWrite(BUZZER_PIN, LOW);

        buzzerOutput = false;

        buzzerMode = BUZZER_OFF;
      }

      break;

    case BUZZER_PROBE:

      if (!buzzerOutput) {

        digitalWrite(BUZZER_PIN, HIGH);

        buzzerOutput = true;

        buzzerLastChange = now;
      }

      if (now - buzzerLastChange >= 250) {

        digitalWrite(BUZZER_PIN, LOW);

        buzzerOutput = false;

        buzzerMode = BUZZER_OFF;
      }

      break;

    case BUZZER_IDEAL_ONCE:

      if (!buzzerOutput) {

        digitalWrite(BUZZER_PIN, HIGH);

        buzzerOutput = true;

        buzzerLastChange = now;
      }

      if (now - buzzerLastChange >= 120) {

        digitalWrite(BUZZER_PIN, LOW);

        buzzerOutput = false;

        buzzerMode = BUZZER_OFF;
      }

      break;

    case BUZZER_KURANG:

      if (buzzerOutput) {

        // Bunyi hanya 50 ms
        if (now - buzzerLastChange >= 50) {

          digitalWrite(BUZZER_PIN, LOW);

          buzzerOutput = false;

          buzzerLastChange = now;
        }

      } else {

        // Tunggu 2 detik sebelum bunyi berikutnya
        if (now - buzzerLastChange >= 2000) {

          digitalWrite(BUZZER_PIN, HIGH);

          buzzerOutput = true;

          buzzerLastChange = now;
        }
      }

      break;

    case BUZZER_BERLEBIH:

      switch (buzzerStep) {

        case 0:

          digitalWrite(BUZZER_PIN, HIGH);

          buzzerLastChange = now;

          buzzerStep = 1;

          break;

        case 1:

          if (now - buzzerLastChange >= 100) {

            digitalWrite(BUZZER_PIN, LOW);

            buzzerLastChange = now;

            buzzerStep = 2;
          }

          break;

        case 2:

          if (now - buzzerLastChange >= 100) {

            digitalWrite(BUZZER_PIN, HIGH);

            buzzerLastChange = now;

            buzzerStep = 3;
          }

          break;

        case 3:

          if (now - buzzerLastChange >= 100) {

            digitalWrite(BUZZER_PIN, LOW);

            buzzerLastChange = now;

            buzzerStep = 4;
          }

          break;

        case 4:

          if (now - buzzerLastChange >= 1500) {

            buzzerStep = 0;
          }

          break;
      }

      break;
  }
}

void setBuzzerMode(BuzzerMode mode) {
  if (buzzerMode == mode)
    return;

  buzzerMode = mode;

  buzzerOutput = false;
  buzzerStep = 0;
  buzzerLastChange = millis();

  digitalWrite(BUZZER_PIN, LOW);
}

void batalkanPengukuran() {

  measurementState = MENUNGGU_PROBE;

  setBuzzerMode(BUZZER_OFF);

  nitrogen = 0;
  fosfor = 0;
  kalium = 0;

  ph = 0;
  suhu = 0;
  kelembaban = 0;
  ec = 0;

  digitalWrite(LED_KURANG, LOW);
  digitalWrite(LED_IDEAL, LOW);
  digitalWrite(LED_BERLEBIH, LOW);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Silahkan");

  lcd.setCursor(0, 1);
  lcd.print("Tancapkan Probe");
}

void kembaliKeStandby() {
  measurementState = MENUNGGU_PROBE;
  setBuzzerMode(BUZZER_OFF);

  nitrogen = 0;
  fosfor = 0;
  kalium = 0;

  suhu = 0;
  ph = 0;
  ec = 0;
  kelembaban = 0;

  kurang = 0;
  ideal = 0;
  berlebih = 0;

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Silahkan");

  lcd.setCursor(0, 1);
  lcd.print("Tancapkan Probe");
}

void updateIndikator() {
  String kondisi = kondisiTanah();

  updateLED(kondisi);

  if (kondisi == "Kurang") {
    setBuzzerMode(BUZZER_KURANG);
  } else if (kondisi == "Ideal") {
    setBuzzerMode(BUZZER_IDEAL_ONCE);
  } else {
    setBuzzerMode(BUZZER_BERLEBIH);
  }
}

// =========================
// SETUP
// =========================

void setup() {
  delay(3000);

  Serial.begin(115200);

  Serial2.begin(4800, SERIAL_8N1, RXD2, TXD2);
  pinMode(LED_BERLEBIH, OUTPUT);
  pinMode(LED_IDEAL, OUTPUT);
  pinMode(LED_KURANG, OUTPUT);

  // Awal alat menyala
  digitalWrite(LED_BERLEBIH, LOW);
  digitalWrite(LED_IDEAL, LOW);
  digitalWrite(LED_KURANG, LOW);

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  Wire.begin(21, 22);

  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("Monitoring");

  lcd.setCursor(0, 1);
  lcd.print("Nutrisi Tanah");

  delay(2000);

  connectWiFi();

  espClient.setInsecure();

  client.setServer(mqtt_server, mqtt_port);

  client.setKeepAlive(60);

  Serial.println("System Ready");
}

void loop() {
  // =====================
  // WIFI
  // =====================

  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - lastWifiReconnect >= wifiReconnectInterval) {
      lastWifiReconnect = millis();
      connectWiFi();
    }
  }

  // =====================
  // MQTT
  // =====================

  if (WiFi.status() == WL_CONNECTED) {
    if (!client.connected()) {
      if (millis() - lastMQTTReconnect >= mqttReconnectInterval) {
        lastMQTTReconnect = millis();
        reconnectMQTT();
      }
    } else {
      client.loop();
    }
  }

  unsigned long currentMillis = millis();

  updateBuzzer();

  unsigned long sensorInterval =
    (measurementState == MENUNGGU_PROBE)
      ? intervalStandby
      : intervalMeasuring;

  switch (measurementState) {

    case MENUNGGU_PROBE:

      blinkSemuaLED();

      if (currentMillis - previousMillis >= sensorInterval) {
        previousMillis = currentMillis;

        readSensor();
      }

      break;


    case MENGUKUR:

      tampilTimer();

      // Baca sensor setiap 200 ms selama countdown
      if (currentMillis - previousMillis >= sensorInterval) {

        previousMillis = currentMillis;

        readSensor();
      }

      // Jika readSensor() mengubah state menjadi MENUNGGU_PROBE,
      // hentikan proses countdown
      if (measurementState != MENGUKUR) {
        break;
      }

      if (currentMillis - waktuMulai >= DURASI_TIMER) {

        measurementState = TAMPIL_HASIL;
      }

      break;


    case TAMPIL_HASIL:
      tampilLCD();

      if (currentMillis - previousMillis >= sensorInterval) {

        previousMillis = currentMillis;

        readSensor();
      }

      break;
  }
}