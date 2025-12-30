#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include "UbidotsEsp32Mqtt.h"

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "RTClib.h"

#include <OneWire.h>
#include <DallasTemperature.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define SCREEN_ADDRESS 0x3C
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

RTC_DS3231 rtc;
File dataFile;

#define ONE_WIRE_BUS 33
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

#define TURBIDITY_PIN 39
#define TDS_PIN 35

#define VREF 3.3
#define ADC_MAX 4095.0
#define SAMPLE 30

const char *UBIDOTS_TOKEN = "ISI_TOKEN";
const char *DEVICE_LABEL = "monitoring-kolam-lele";
const char *VAR_TEMP = "Temperature";
const char *VAR_NTU  = "Turbidity";
const char *VAR_TDS  = "TDS";

Ubidots ubidots(UBIDOTS_TOKEN);

const int PUBLISH_FREQUENCY = 25000;
unsigned long timer;

void callback(char *topic, byte *payload, unsigned int length) {
  Serial.print("Pesan [");
  Serial.print(topic);
  Serial.print("] ");
  for (int i = 0; i < length; i++) {
    Serial.print((char)payload[i]);
  }
  Serial.println();
}

void setup() {
  Serial.begin(115200);

  WiFiManager wm;
  sensors.begin();
  Wire.begin();

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  if (!wm.autoConnect("WiFIName", "password")) {
    Serial.println("Gagal konek WiFi, restart...");
    ESP.restart();
  } else {
    Serial.println("connected...yeey :)");
  }

  // OLED
  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println(F("SSD1306 allocation failed"));
    for (;;);
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("MONITORING AIR");
  display.println("KOLAM LELE");
  display.display();
  delay(2000);

  // RTC
  if (!rtc.begin()) {
    display.clearDisplay();
    display.setTextColor(WHITE);
    display.setTextSize(2);
    display.setCursor(10, 26);
    display.print("RTC ERROR");
    display.display();
    while (1);
    
  }

 
  SPI.begin(18, 19, 23, 5);   // SCK, MISO, MOSI, CS

  if (!SD.begin(5)) {
    display.clearDisplay();
    display.setTextColor(WHITE);
    display.setTextSize(2);
    display.setCursor(10, 26);
    display.print("SD Card gagal");
    display.display();
    while (1);
  }
  

  if (!SD.exists("/data_air.csv")) {
    dataFile = SD.open("/data_air.csv", FILE_WRITE);
    dataFile.println("Tanggal,Waktu,Suhu,NTU,TDS");
    dataFile.close();
  }

  ubidots.setCallback(callback);
  ubidots.setup();
  ubidots.reconnect();

  timer = millis();
}

void loop() {

  if (!ubidots.connected()) {
    ubidots.reconnect();
  }

  DateTime now = rtc.now();
  char waktu[25];
  sprintf(waktu, "%04d/%02d/%02d %02d:%02d:%02d",
          now.year(), now.month(), now.day(),
          now.hour(), now.minute(), now.second());

  sensors.requestTemperatures();
  float suhu = sensors.getTempCByIndex(0);

  int adcTurb = analogRead(TURBIDITY_PIN);
  float voltNTU = (adcTurb / ADC_MAX) * VREF;
  float NTU = -1120.4 * pow(voltNTU, 2) + 5742.3 * voltNTU - 4352.9;
  if (NTU < 0) NTU = 0;

  long adcSum = 0;
  for (int i = 0; i < SAMPLE; i++) {
    adcSum += analogRead(TDS_PIN);
    delay(10);
  }

  float adcAvg = adcSum / (float)SAMPLE;
  float voltTDS = adcAvg * (VREF / ADC_MAX);
  float tdsValue = (133.42 * pow(voltTDS, 3)
                   -255.86 * pow(voltTDS, 2)
                   +857.39 * voltTDS) * 0.5;
  if (tdsValue < 0) tdsValue = 0;

  Serial.println(waktu);
  Serial.print("Suhu : "); Serial.println(suhu);
  Serial.print("NTU  : "); Serial.println(NTU);
  Serial.print("TDS  : "); Serial.println(tdsValue);
  Serial.print("adcAvg  : "); Serial.println(adcAvg);
  Serial.print("voltTDS : "); Serial.println(voltTDS);

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(waktu);

  display.setCursor(0, 15);
  display.print("Suhu: "); display.print(suhu, 1); display.println(" C");

  display.setCursor(0, 30);
  display.print("NTU : "); display.print(NTU, 0);

  display.setCursor(0, 45);
  display.print("TDS : "); display.print(tdsValue, 0); display.println(" ppm");

  display.display();

  dataFile = SD.open("/data_air.csv", FILE_APPEND);
  if (dataFile) {
    dataFile.print(now.year()); dataFile.print("-");
    dataFile.print(now.month()); dataFile.print("-");
    dataFile.print(now.day()); dataFile.print(",");

    dataFile.print(now.hour()); dataFile.print(":");
    dataFile.print(now.minute()); dataFile.print(":");
    dataFile.print(now.second()); dataFile.print(",");

    dataFile.print(suhu); dataFile.print(",");
    dataFile.print(NTU); dataFile.print(",");
    dataFile.println(tdsValue);
    dataFile.close();
  }

  if (millis() - timer >= PUBLISH_FREQUENCY) {
    ubidots.add(VAR_TEMP, suhu);
    ubidots.add(VAR_NTU, NTU);
    ubidots.add(VAR_TDS, tdsValue);
    ubidots.publish(DEVICE_LABEL);
    timer = millis();
  }

  ubidots.loop();
  delay(1000);
}

