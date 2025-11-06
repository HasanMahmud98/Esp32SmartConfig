#include <WiFi.h>
#include "esp_wifi.h"
#include "esp_smartconfig.h"
#include <Preferences.h>

#define BUTTON_PIN 27
#define CONFIG_TIMEOUT 10000  // 10s SmartConfig window

// Example: 16 ASCII bytes (must be exactly 16 bytes)
static const char ESPTouchV2_KEY[32] = "123456789ABCDEFG"; // 16 chars + null
Preferences prefs;
String ssid, password;
bool smartConfigRunning = false;
unsigned long configStartTime = 0;
bool newCredentialsReceived = false;

// =====================================================================
// Save & Load Wi-Fi credentials
// =====================================================================
void saveCredentials(const String &s, const String &p) {
  prefs.begin("wifi", false);
  prefs.putString("ssid", s);
  prefs.putString("pass", p);
  prefs.end();
  Serial.println("✅ Credentials saved to NVS");
}

bool loadCredentials() {
  prefs.begin("wifi", true);
  ssid = prefs.getString("ssid", "");
  password = prefs.getString("pass", "");
  prefs.end();
  return (ssid.length() > 0);
}

void clearCredentials() {
  prefs.begin("wifi", false);
  prefs.remove("ssid");
  prefs.remove("pass");
  prefs.end();
  Serial.println("🗑️ Credentials cleared");
}

// =====================================================================
// Connect to Wi-Fi
// =====================================================================
bool connectWiFi(const String &s, const String &p) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(s.c_str(), p.c_str());
  Serial.printf("Connecting to %s...\n", s.c_str());

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\n✅ Connected! IP: %s\n", WiFi.localIP().toString().c_str());
    return true;
  } else {
    Serial.println("\n❌ Failed to connect.");
    return false;
  }
}

// =====================================================================
// SmartConfig event handler
// =====================================================================
void smartconfig_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
  switch (event_id) {
    case SC_EVENT_SCAN_DONE:
      Serial.println("SmartConfig: Scan done");
      break;

    case SC_EVENT_FOUND_CHANNEL:
      Serial.println("SmartConfig: Found channel");
      break;

    case SC_EVENT_GOT_SSID_PSWD: {
      Serial.println("SmartConfig: Got SSID and password");
      wifi_config_t *wifi_config = (wifi_config_t *)event_data;

      ssid = String((char *)wifi_config->sta.ssid);
      password = String((char *)wifi_config->sta.password);

      //newCredentialsReceived = true;
      //connectWiFi(ssid, password);
      //WiFi.begin(ssid.c_str(), password.c_str());

      break;
    }

    case SC_EVENT_SEND_ACK_DONE:
      Serial.println("SmartConfig: ACK sent, done!");
      esp_smartconfig_stop();
      smartConfigRunning = false;
              if (WiFi.status() == WL_CONNECTED) {
                newCredentialsReceived = true;
           Serial.printf("\n✅ Connected! IP: %s\n", WiFi.localIP().toString().c_str());
           Serial.printf("📶 SSID: %s\n🔑 PASS: %s\n", ssid.c_str(), password.c_str());
           saveCredentials(ssid, password);
                  //return true;
           } else {
             Serial.println("\n❌ Failed to connect.");
             //return false;
                   }
      break;
  }
}

// =====================================================================
// Start SmartConfig
// =====================================================================
//esptouchv1
/*void startSmartConfig() {
  Serial.println("🟡 Starting SmartConfig...");
  WiFi.disconnect(true, true);
  delay(500);

  smartConfigRunning = true;
  newCredentialsReceived = false;
  configStartTime = millis();

  WiFi.mode(WIFI_STA);

  esp_smartconfig_set_type(SC_TYPE_ESPTOUCH);
  smartconfig_start_config_t cfg = SMARTCONFIG_START_CONFIG_DEFAULT();
  cfg.enable_log = true;

  esp_event_handler_register(SC_EVENT, ESP_EVENT_ANY_ID, &smartconfig_event_handler, NULL);

  esp_err_t err = esp_smartconfig_start(&cfg);
  if (err == ESP_OK)
    Serial.println("✅ SmartConfig started successfully.");
  else
    Serial.printf("❌ SmartConfig start failed! err=0x%x\n", err);
}*/

// Esptouhv2
void startSmartConfig() {
  Serial.println("🟡 Starting SmartConfig (esp-touch v2)...");
  WiFi.disconnect(true, true);
  delay(500);

  smartConfigRunning = true;
  newCredentialsReceived = false;
  configStartTime = millis();

  WiFi.mode(WIFI_STA);

  // 1) Tell smartconfig to use ESPTouch v2
  esp_err_t r = esp_smartconfig_set_type(SC_TYPE_ESPTOUCH_V2);
  if (r != ESP_OK) {
    Serial.printf("❌ esp_smartconfig_set_type failed: 0x%x\n", r);
    return;
  }

  // 2) Prepare start config and enable v2 crypto with 16-byte key
  smartconfig_start_config_t cfg = SMARTCONFIG_START_CONFIG_DEFAULT();
  cfg.enable_log = true;

  // Enable AES encryption for ESPTouch v2
  cfg.esp_touch_v2_enable_crypt = true;

  // Provide the AES key (must be length 16)
  // The API expects a char* to a 16-byte key.
  cfg.esp_touch_v2_key = (char *)ESPTouchV2_KEY;

  // register event handler
  esp_event_handler_register(SC_EVENT, ESP_EVENT_ANY_ID, &smartconfig_event_handler, NULL);

  esp_err_t err = esp_smartconfig_start(&cfg);
  if (err == ESP_OK)
    Serial.println("✅ SmartConfig (v2) started successfully.");
  else
    Serial.printf("❌ SmartConfig start failed! err=0x%x\n", err);
}


// =====================================================================
// Setup
// =====================================================================
void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT);

  if (loadCredentials()) {
    Serial.printf("Stored SSID: %s\n", ssid.c_str());
    connectWiFi(ssid, password);
  } else {
    Serial.println("No stored Wi-Fi credentials.");
  }

  Serial.println("Hold button 3s to enter SmartConfig mode...");
}

// =====================================================================
// Loop
// =====================================================================
void loop() {
  static unsigned long buttonPressStart = 0;

  // --- Button handling ---
  if (digitalRead(BUTTON_PIN) == HIGH) {
    if (buttonPressStart == 0) buttonPressStart = millis();
    if (millis() - buttonPressStart >= 3000 && !smartConfigRunning) {
      Serial.println("🟢 Button held 3s: Entering SmartConfig mode...");
      startSmartConfig();
    }
  } else {
    buttonPressStart = 0;
  }

  // --- SmartConfig Timeout ---
  if (smartConfigRunning && millis() - configStartTime > CONFIG_TIMEOUT) {
    Serial.println("⚠️ SmartConfig timeout.");
    esp_smartconfig_stop();
    smartConfigRunning = false;

    // If no new credentials received, try old ones
    if (!newCredentialsReceived && loadCredentials()) {
      Serial.println("⏳ Retrying old Wi-Fi credentials...");
      connectWiFi(ssid, password);
    }
  }

  delay(100);
} 