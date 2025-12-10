#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>

#include <M5GFX.h>
#include "M5UnitENV.h"

SHT3X sht3x;
QMP6988 qmp;

M5GFX display;
M5Canvas canvas(&display);

// ********* KONFIG *********
const char* NODE_ID       = "RH02";              // <-- GØR UNIK PR. NODE
const char* WIFI_SSID     = "Central-RH-Server"; // <-- skal matche server-SSID
const char* WIFI_PASSWORD = "12345678";
const char* SERVER_URL    = "http://192.168.4.1/ingest";

// RH threshold til farveskift (samme som før)
const int RH_THRESHOLD = 50;

// Sampling-interval (minutter) for SENDING til server
const uint16_t SAMPLE_INTERVAL_MIN = 5;
const unsigned long SAMPLE_INTERVAL_MS = SAMPLE_INTERVAL_MIN * 60000UL;
// ***************************

unsigned long lastSampleTime = 0;

// Lille hjælpefunktion til status-tekst på skærm (uden at ændre permanent RH-visning)
void drawStatus(const char* msg) {
    canvas.fillScreen(BLACK);
    canvas.setTextColor(WHITE);
    canvas.setTextSize(1);
    canvas.setFont(nullptr);  // default bitmap-font til status
    canvas.setCursor(5, 5);
    canvas.println("Node:");
    canvas.println(NODE_ID);
    canvas.println();
    canvas.println(msg);
    canvas.pushSprite(0, 0);
}

void connectWiFi() {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    drawStatus("Connecting WiFi...");
    Serial.printf("Connecting to %s\n", WIFI_SSID);

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
        delay(500);
        Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        String msg = "WiFi OK\nIP: ";
        msg += WiFi.localIP().toString();
        drawStatus(msg.c_str());
        Serial.print("Connected, IP: ");
        Serial.println(WiFi.localIP());
    } else {
        drawStatus("WiFi FAILED");
        Serial.println("WiFi connection failed");
    }

    delay(1500); // kort pause før vi går tilbage til RH-display
}

bool sendMeasurement(float h, float t, float p) {
    if (WiFi.status() != WL_CONNECTED) {
        connectWiFi();
        if (WiFi.status() != WL_CONNECTED) {
            Serial.println("Still not connected, skip send");
            return false;
        }
    }

    HTTPClient http;
    http.begin(SERVER_URL);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");

    // form body: node=...&h=...&t=...&p=...
    String body;
    body.reserve(80);
    body  = "node="; body += NODE_ID;
    body += "&h=";   body += String(h, 1);
    body += "&t=";   body += String(t, 1);
    body += "&p=";   body += String(p, 1);

    Serial.print("POST: ");
    Serial.println(body);

    int code = http.POST(body);
    if (code > 0) {
        Serial.printf("HTTP %d\n", code);
        String payload = http.getString();
        Serial.print("Resp: ");
        Serial.println(payload);
    } else {
        Serial.printf("HTTP error: %d\n", code);
    }
    http.end();

    return (code == 200);
}

void setup() {
    Serial.begin(115200);
    delay(2000);

    // Display-init (samme stil som din oprindelige)
    display.begin();
    display.setRotation(0);
    display.setBrightness(128);

    canvas.createSprite(display.width(), display.height());
    canvas.setTextColor(WHITE);
    canvas.setTextSize(2);
    canvas.fillScreen(BLACK);
    canvas.setCursor(5, 5);
    canvas.println("Starting...");
    canvas.pushSprite(0, 0);

    // Sensor-init
    if (!qmp.begin(&Wire, QMP6988_SLAVE_ADDRESS_L, 2, 1, 400000U)) {
        Serial.println("Couldn't find QMP6988");
    }
    if (!sht3x.begin(&Wire, SHT3X_I2C_ADDR, 2, 1, 400000U)) {
        Serial.println("Couldn't find SHT3X");
    }

    connectWiFi();

    // Vi starter måle-timeren nu – første send efter interval
    lastSampleTime = millis();
}

void loop() {
    // Opdatér sensordata
    sht3x.update();
    qmp.update();

    // ****** ORIGINAL RH-DISPLAY-STYLE ******
    canvas.fillScreen(BLACK);

    int humidity = (int)sht3x.humidity;
    char humidityStr[8];
    snprintf(humidityStr, sizeof(humidityStr), "%d", humidity);

    canvas.setTextSize(2);
    canvas.setFont(&fonts::Font7);
    canvas.setTextDatum(middle_center);

    if (humidity >= RH_THRESHOLD) {
        canvas.setTextColor(RED);
    } else {
        canvas.setTextColor(WHITE);
    }

    canvas.drawString(humidityStr, display.width() / 2, display.height() / 2);
    canvas.pushSprite(0, 0);
    // ***************************************

    // SEND til server med givet interval
    unsigned long now = millis();
    if (now - lastSampleTime >= SAMPLE_INTERVAL_MS) {
        lastSampleTime = now;

        float h = sht3x.humidity;
        float t = sht3x.cTemp;
        float p = qmp.pressure / 100.0; // mbar

        Serial.printf("Measure: RH=%.1f T=%.1f P=%.1f\n", h, t, p);

        drawStatus("Sending...");
        bool ok = sendMeasurement(h, t, p);
        if (ok) {
            drawStatus("Last send OK");
        } else {
            drawStatus("Send failed");
        }

        delay(1000); // kort visning af status
    }

    delay(500);  // opdater display ca. 2 gange i sekundet
}
