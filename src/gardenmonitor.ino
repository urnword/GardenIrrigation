#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <WiFi.h>
#include <PubSubClient.h>

// --- WiFi & MQTT Configuration ---
const char* ssid = "hotsiput";
const char* password = "12345678";
const char* mqtt_server = "broker.hivemq.com";
const int   mqtt_port = 1883;

WiFiClient espClient;
PubSubClient client(espClient);

// --- TFT & Touch Configuration (From RNT) ---
#define XPT2046_IRQ 36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK 25
#define XPT2046_CS 33

SPIClass touchscreenSPI = SPIClass(VSPI);
XPT2046_Touchscreen touchscreen(XPT2046_CS, XPT2046_IRQ);
TFT_eSPI tft = TFT_eSPI();

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240

// --- Custom Colors ---
#define COL_GREEN tft.color565(0, 199, 0)
#define COL_RED   tft.color565(199, 0, 0)
#define COL_BLUE  tft.color565(0, 120, 199)
#define COL_DARK  tft.color565(38, 38, 38)
#define COL_WHITE TFT_WHITE
#define COL_GREY  tft.color565(102, 102, 102)

// --- State Variables ---
bool relay_on = false;
bool mode_auto = true;
bool forceDraw = true; 
unsigned long lastTouchTime = 0;

void setup_wifi() {
  tft.fillScreen(COL_DARK);
  tft.setTextColor(COL_WHITE, COL_DARK);
  tft.drawCentreString("Connecting to WiFi...", 160, 110, 2);
  
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }
  forceDraw = true; // Force a full UI redraw once connected
}

void mqtt_callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  if (String(topic) == "/zedizu2108/relay/status") {
    if (message == "ON") {
      relay_on = true;
      mode_auto = false;
      forceDraw = true;
    } else if (message == "OFF") {
      relay_on = false;
      mode_auto = false;
      forceDraw = true;
    } else if (message == "AUTO") {
      mode_auto = true;
      forceDraw = true;
    }
  }
}

void reconnect() {
  while (!client.connected()) {
    if (client.connect("CYDDashboardClient")) {
      client.subscribe("/zedizu2108/relay/status");
    } else {
      delay(5000);
    }
  }
}

void drawDashboard() {
  if (!forceDraw) return; // Only redraw when a state changes to prevent flickering
  
  tft.fillScreen(COL_DARK);

  // Title
  tft.setTextColor(COL_WHITE, COL_DARK);
  tft.drawCentreString("RELAY DASHBOARD", 160, 20, 2);
  tft.drawLine(10, 44, 310, 44, COL_GREY);

  // TOGGLE Button
  uint16_t toggle_color = relay_on ? COL_GREEN : COL_RED;
  tft.fillRect(40, 60, 100, 80, toggle_color);
  tft.drawRect(40, 60, 100, 80, COL_WHITE);
  tft.setTextColor(COL_WHITE, toggle_color);
  tft.drawCentreString(relay_on ? "ON" : "OFF", 90, 80, 4);
  tft.drawCentreString("TOGGLE", 90, 118, 2);

  // AUTO Button
  uint16_t auto_color = mode_auto ? COL_BLUE : COL_GREY;
  tft.fillRect(180, 60, 100, 80, auto_color);
  tft.drawRect(180, 60, 100, 80, COL_WHITE);
  tft.setTextColor(COL_WHITE, auto_color);
  tft.drawCentreString("AUTO", 230, 88, 4);
  tft.drawCentreString(mode_auto ? "active" : "manual", 230, 118, 2);

  // Status Bar
  tft.drawLine(10, 160, 310, 160, COL_GREY);
  
  tft.setTextColor(COL_GREY, COL_DARK);
  tft.drawString("Relay:", 10, 170, 2);
  tft.setTextColor(relay_on ? COL_GREEN : COL_RED, COL_DARK);
  tft.drawString(relay_on ? "ON" : "OFF", 70, 170, 2);

  tft.setTextColor(COL_GREY, COL_DARK);
  tft.drawString("Mode:", 10, 192, 2);
  tft.setTextColor(mode_auto ? COL_BLUE : COL_GREY, COL_DARK);
  tft.drawString(mode_auto ? "auto" : "manual", 65, 192, 2);

  forceDraw = false;
}

void handleTouch() {
  if (touchscreen.tirqTouched() && touchscreen.touched()) {
    if (millis() - lastTouchTime < 300) return; // Debounce touch inputs
    
    TS_Point p = touchscreen.getPoint();
    
    // RNT's precise touchscreen calibration mapping
    int touch_x = map(p.x, 200, 3700, 1, SCREEN_WIDTH);
    int touch_y = map(p.y, 240, 3800, 1, SCREEN_HEIGHT);

    // Check TOGGLE Button Bounds (x: 40-140, y: 60-140)
    if (touch_x >= 40 && touch_x <= 140 && touch_y >= 60 && touch_y <= 140) {
      client.publish("/zedizu2108/relay/control", "TOGGLE");
      Serial.println("Published: TOGGLE");
      lastTouchTime = millis();
    }
    
    // Check AUTO Button Bounds (x: 180-280, y: 60-140)
    if (touch_x >= 180 && touch_x <= 280 && touch_y >= 60 && touch_y <= 140) {
      client.publish("/zedizu2108/relay/control", "AUTO");
      Serial.println("Published: AUTO");
      
      // Optimistic UI update (makes it feel instantly responsive)
      mode_auto = true; 
      forceDraw = true;
      
      lastTouchTime = millis();
    }
  }
}

void setup() {
  Serial.begin(115200);

  // Initialize Touch (From RNT)
  touchscreenSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  touchscreen.begin(touchscreenSPI);
  touchscreen.setRotation(1);

  // Initialize TFT (From RNT)
  tft.init();
  tft.setRotation(1);
  tft.invertDisplay(true);
  
  // Setup Network & Services
  setup_wifi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(mqtt_callback);
}

void loop() {
  if (!client.connected()) {
    reconnect();
  }
  client.loop();
  
  handleTouch();
  drawDashboard();
}