#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>

#define RXD2 16
#define TXD2 17

#define BLYNK_TEMPLATE_ID "TMPL6mw5BcC0k"
#define BLYNK_TEMPLATE_NAME "Monitoring Nutrisi Tanah"
#define BLYNK_AUTH_TOKEN "8sI_rIVlNcU81iW60RfPUAwqDBMpAcqv"

#include <BlynkSimpleEsp32.h>

const char* ssid = "AgamJohor";
const char* password = "10101010";
const char* mqtt_server = "10.27.16.77";

// LCD 16x2
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Modbus request
const byte requestFrame[] = {
  0x01, 0x03, 0x00, 0x00,
  0x00, 0x07, 0x04, 0x08
};

// Response buffer
byte response[19];

uint16_t Nitrogen;
uint16_t Fosfor;
uint16_t Kalium;
uint16_t pH;
uint16_t Suhu;
uint16_t Kelembaban;
uint16_t Konduktivitas_Listrik;

// ============================
// STATUS NUTRISI
// ============================

String statusNitrogen(uint16_t n) {

  if (n < 3000)
    return "Kurang";
  else if (n <= 7000)
    return "Ideal";
  else
    return "Berlebih";
}

String statusFosfor(uint16_t p) {

  if (p < 15)
    return "Kurang";
  else if (p <= 30)
    return "Ideal";
  else
    return "Berlebih";
}

String statusKalium(uint16_t k) {

  if (k < 180)
    return "Kurang";
  else if (k <= 400)
    return "Ideal";
  else
    return "Berlebih";
}

void setup() {

  Serial.begin(115200);

  // RS485
  Serial2.begin(4800, SERIAL_8N1, RXD2, TXD2);

  // I2C ESP32
  Wire.begin(21, 22);

  // LCD
  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("Soil Sensor");

  lcd.setCursor(0, 1);
  lcd.print("Initializing");

  delay(2000);

  Serial.println("7 in 1 Soil Sensor");

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, password);
}

void readSensor() {

  // Bersihkan buffer serial
  while (Serial2.available()) {
    Serial2.read();
  }

  // Kirim request Modbus
  Serial2.write(requestFrame, sizeof(requestFrame));

  delay(500);

  // Check response
  if (Serial2.available() >= 19) {

    Serial2.readBytes(response, 19);

    // Validasi response
    if (response[0] == 0x01 && response[1] == 0x03) {

      Kelembaban = (response[3] << 8) | response[4];

      Suhu = (response[5] << 8) | response[6];

      Konduktivitas_Listrik = (response[7] << 8) | response[8];

      pH = (response[9] << 8) | response[10];

      Nitrogen = (response[11] << 8) | response[12];

      Fosfor = (response[13] << 8) | response[14];

      Kalium = (response[15] << 8) | response[16];

      // ==========================
      // SERIAL MONITOR
      // ==========================

      Serial.println("===== SENSOR =====");

      Serial.print("Humidity : ");
      Serial.print(Kelembaban / 10.0);
      Serial.println(" %");

      Serial.print("Temp     : ");
      Serial.print(Suhu / 10.0);
      Serial.println(" C");

      Serial.print("EC       : ");
      Serial.print(Konduktivitas_Listrik);
      Serial.println(" us/cm");

      Serial.print("pH       : ");
      Serial.println(pH / 10.0);

      Serial.print("Nitrogen : ");
      Serial.print(Nitrogen);
      Serial.print(" ppm (");
      Serial.print(statusNitrogen(Nitrogen));
      Serial.println(")");

      Serial.print("Fosfor   : ");
      Serial.print(Fosfor);
      Serial.print(" ppm (");
      Serial.print(statusFosfor(Fosfor));
      Serial.println(")");

      Serial.print("Kalium   : ");
      Serial.print(Kalium);
      Serial.print(" ppm (");
      Serial.print(statusKalium(Kalium));
      Serial.println(")");

      Serial.println("==================");

      // ==========================
      // LCD PAGE 1
      // ==========================

      lcd.clear();

      lcd.setCursor(0, 0);
      lcd.print("H:");
      lcd.print(Kelembaban / 10.0);
      lcd.print("%");

      lcd.setCursor(9, 0);
      lcd.print("pH:");
      lcd.print(pH / 10.0);

      lcd.setCursor(0, 1);
      lcd.print("T:");
      lcd.print(Suhu / 10.0);

      lcd.setCursor(8, 1);
      lcd.print("EC:");
      lcd.print(Konduktivitas_Listrik);

      delay(1500);
      Blynk.run();

      // ==========================
      // LCD PAGE 2
      // ==========================

      lcd.clear();

      lcd.setCursor(0, 0);
      lcd.print("N:");
      lcd.print(Nitrogen);

      lcd.setCursor(0, 1);
      lcd.print(statusNitrogen(Nitrogen));

      delay(1500);
      Blynk.run();

      // ==========================
      // LCD PAGE 3
      // ==========================

      lcd.clear();

      lcd.setCursor(0, 0);
      lcd.print("P:");
      lcd.print(Fosfor);

      lcd.setCursor(0, 1);
      lcd.print(statusFosfor(Fosfor));

      delay(1500);
      Blynk.run();

      // ==========================
      // LCD PAGE 4
      // ==========================

      lcd.clear();

      lcd.setCursor(0, 0);
      lcd.print("K:");
      lcd.print(Kalium);

      lcd.setCursor(0, 1);
      lcd.print(statusKalium(Kalium));

      delay(1500);
      Blynk.run();

    } else {

      Serial.println("Invalid Response");

      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Invalid Data");
    }

  } else {

    Serial.println("Sensor Offline");

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Sensor Offline");
  }
}

void loop() {

  Blynk.run();

  readSensor();

  // ==========================
  // KIRIM KE BLYNK
  // ==========================

  Blynk.virtualWrite(V0, Nitrogen);
  Blynk.virtualWrite(V1, Fosfor);
  Blynk.virtualWrite(V2, Kalium);

  Blynk.virtualWrite(V3, pH / 10.0);
  Blynk.virtualWrite(V4, Suhu / 10.0);
  Blynk.virtualWrite(V5, Kelembaban / 10.0);
  Blynk.virtualWrite(V6, Konduktivitas_Listrik);

  delay(1000);
}