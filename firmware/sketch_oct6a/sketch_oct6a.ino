/*
 * TAPORAA BIOMETRIC TRANSIT PLATFORM
 * ESP32 + AS608 Optical Fingerprint Gate Controller Firmware
 * Version: 2.1 — Updated: 03-November-2026 (Live Release)
 *
 * Features:
 * 1. AS608 Optical Fingerprint reading and hardware search.
 * 2. Authenticated HTTP POST to /api/device/check-in and /api/device/check-out.
 * 3. DISTINCT Hardware Buzzer Sounds using tone() (PWM frequency control):
 *    - AUTHORIZED:   Rising 2-tone chime (880Hz → 1760Hz) — pleasant, clearly different
 *    - UNAUTHORIZED: 5 fast sharp alarm beeps (2000Hz) — loud & alarming
 *    - ERROR:        Low descending tone (400Hz) — indicates problem
 *    - CONFIRM:      Double short beep (1200Hz) — indicates name confirmed, proceeding
 * 4. CHECK-IN CONFIRMATION WORKFLOW:
 *    - Scan finger → lookup passenger name from backend
 *    - Display name on Serial Monitor, wait 3 seconds
 *    - Then commit check-in/check-out
 *    - Prevents accidental check-in; shows real name before committing
 * 5. Multi-Person Biometric Enrollment directly on AS608 hardware:
 *    - Type 'ENROLL 6', 'ENROLL 7' etc. in Serial Monitor (115200 baud).
 *    - Dual-placement enrollment with template generation stored in AS608 flash.
 *    - Notifies Taporaa Backend so dashboard updates live.
 * 6. Unknown Fingerprint detection — distinct alarm and backend report.
 * 7. Periodic heartbeat reporting to /api/hardware/heartbeat.
 * 8. SAFE_TEST_MODE relay protection interlock.
 *
 * BUZZER WIRING: BUZZER_PIN (GPIO 25) must be connected to a PWM-capable pin.
 * Use a passive buzzer (not active) for tone() frequency control.
 * If you only have an active buzzer, tone() will still work but at fixed frequency.
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Adafruit_Fingerprint.h>
#include "firmware_config.h"

// Hardware Serial 2 for AS608
HardwareSerial mySerial(2);
Adafruit_Fingerprint finger = Adafruit_Fingerprint(&mySerial);

unsigned long lastHeartbeatTime = 0;
const unsigned long HEARTBEAT_INTERVAL_MS = 25000;

// Deduplication: prevent multiple requests for a single finger placement
int lastScannedFingerId = -1;
unsigned long lastScanTime = 0;
const unsigned long DEBOUNCE_MS = 4000; // 4s debounce to cover confirmation window

// Forward declarations
void soundBeep(int durationMs);
void soundTone(int frequency, int durationMs);
void soundUnknownAlarm();
void soundSuccessChime();
void soundErrorChime();
void soundConfirmBeep();
bool enrollFingerprint(uint8_t id);
bool deleteFingerprint(uint8_t id);
bool emptyAllFingerprints();
void listEnrolledSlots();
void printHelpMenu();
void printStationList();
const char* getStationNameById(int id);
void checkSerialCommands();
void processTransitScan(int fingerId, int confidence);
void reportUnknownFingerprint();
void sendHeartbeat();
void notifyBackendEnrollment(int slot);
void notifyBackendDeletion(int slot);
void openGateActuator();
void connectToWiFi();

// Dynamic Terminal Station Selection
int currentStationId = STATION_ID;

const char* getStationNameById(int id) {
  switch (id) {
    case 1: return "Majestic (Central Interchange)";
    case 2: return "Indiranagar (Zone 2)";
    case 3: return "MG Road (Zone 1)";
    case 4: return "Baiyappanahalli (Zone 3)";
    case 5: return "Cubbon Park (Zone 1)";
    case 6: return "Vidhana Soudha (Zone 1)";
    case 7: return "Trinity (Zone 2)";
    case 8: return "Swami Vivekananda Road (Zone 3)";
    default: return "Custom Station";
  }
}

void printStationList() {
  Serial.println(F("\n========================================================"));
  Serial.println(F(" [METRO NETWORK STATIONS]:"));
  Serial.println(F("   1. Majestic (Central Interchange)"));
  Serial.println(F("   2. Indiranagar (Zone 2)"));
  Serial.println(F("   3. MG Road (Zone 1)"));
  Serial.println(F("   4. Baiyappanahalli (Zone 3)"));
  Serial.println(F("   5. Cubbon Park (Zone 1)"));
  Serial.println(F("   6. Vidhana Soudha (Zone 1)"));
  Serial.println(F("   7. Trinity (Zone 2)"));
  Serial.println(F("   8. Swami Vivekananda Road (Zone 3)"));
  Serial.print(F(" Active Gate Terminal: Station #"));
  Serial.print(currentStationId);
  Serial.print(F(" ("));
  Serial.print(getStationNameById(currentStationId));
  Serial.println(F(")"));
  Serial.println(F(" Tip: Type 'STATION <id>' to switch station (e.g. STATION 2)."));
  Serial.println(F("========================================================\n"));
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println(F("\n========================================================"));
  Serial.println(F("   TAPORAA TRANSIT GATE — ESP32 HARDWARE CONTROLLER    "));
  Serial.println(F("   Firmware v2.1 — Confirmation + Distinct Buzzer Tones "));
  Serial.println(F("========================================================"));

  // Initialize GPIOs
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_STATUS_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  if (RELAY_ACTIVE_LOW) {
    digitalWrite(RELAY_PIN, HIGH); // De-energize relay (gate locked)
  } else {
    digitalWrite(RELAY_PIN, LOW);
  }
  digitalWrite(LED_STATUS_PIN, LOW);

  // Initialize AS608 Sensor
  mySerial.begin(AS608_BAUD_RATE, SERIAL_8N1, AS608_RX_PIN, AS608_TX_PIN);
  finger.begin(AS608_BAUD_RATE);

  if (finger.verifyPassword()) {
    Serial.println(F("[AS608] Optical Fingerprint Sensor detected successfully."));
    finger.getParameters();
    Serial.print(F("[AS608] Sensor Capacity: "));
    Serial.println(finger.capacity);
    Serial.print(F("[AS608] Security Level: "));
    Serial.println(finger.security_level);
    finger.getTemplateCount();
    Serial.print(F("[AS608] Currently Enrolled Fingerprints: "));
    Serial.println(finger.templateCount);

    // Startup chime
    soundSuccessChime();
  } else {
    Serial.println(F("[AS608] ERROR: Could not communicate with AS608 sensor!"));
    Serial.println(F("[AS608] Check wiring: AS608 TX->GPIO16, RX->GPIO17, 3.3V/5V & GND."));
    soundErrorChime();
  }

  // Display command reference menu
  printHelpMenu();

  // Connect to Wi-Fi
  connectToWiFi();
}

void loop() {
  // 1. Maintain Wi-Fi Connection
  if (WiFi.status() != WL_CONNECTED) {
    connectToWiFi();
    return;
  }

  // 2. Check for Serial Enrollment Commands (e.g. typing 'ENROLL 6' or '6')
  checkSerialCommands();

  // 3. Periodic Heartbeat
  if (millis() - lastHeartbeatTime > HEARTBEAT_INTERVAL_MS) {
    sendHeartbeat();
    lastHeartbeatTime = millis();
  }

  // 4. Scan for Fingerprint
  readFingerprint();

  delay(50);
}

// ----------------------------------------------------------------------------
// Sound & Buzzer Routines — DISTINCT TONES for each event type
// ----------------------------------------------------------------------------

// Play a tone at specific frequency using PWM (passive buzzer required for true pitch)
void soundTone(int frequency, int durationMs) {
  if (!BUZZER_ENABLED) return;
  tone(BUZZER_PIN, frequency, durationMs);
  delay(durationMs + 10);
  noTone(BUZZER_PIN);
}

// Simple digital beep (works with both active and passive buzzers)
void soundBeep(int durationMs) {
  if (!BUZZER_ENABLED) return;
  digitalWrite(BUZZER_PIN, HIGH);
  delay(durationMs);
  digitalWrite(BUZZER_PIN, LOW);
}

// AUTHORIZED ACCESS — Pleasant rising 2-tone chime
// Low note then high note: clearly pleasant and welcoming
void soundSuccessChime() {
  Serial.println(F("[BUZZER] SUCCESS CHIME (authorized — rising 2-tone)"));
  if (!BUZZER_ENABLED) return;
  // Low note: 880 Hz (A5) for 200ms
  tone(BUZZER_PIN, 880, 200);
  delay(250);
  // High note: 1760 Hz (A6) for 300ms
  tone(BUZZER_PIN, 1760, 300);
  delay(350);
  noTone(BUZZER_PIN);
}

// UNAUTHORIZED / UNKNOWN FINGERPRINT — Loud 5-beep rapid alarm
// Very clearly different from success chime — alarming and urgent
void soundUnknownAlarm() {
  Serial.println(F("[BUZZER] ALARM! UNAUTHORIZED FINGERPRINT — 5 rapid beeps"));
  if (!BUZZER_ENABLED) return;
  digitalWrite(LED_STATUS_PIN, HIGH);
  for (int i = 0; i < 5; i++) {
    tone(BUZZER_PIN, 2000, 100); // 2000Hz = sharp, piercing alarm tone
    delay(150);
  }
  noTone(BUZZER_PIN);
  digitalWrite(LED_STATUS_PIN, LOW);
}

// ERROR / REJECTION — Single low descending tone
// Low and dull — indicates a problem without being as alarming as unknown
void soundErrorChime() {
  Serial.println(F("[BUZZER] ERROR TONE (rejection/problem)"));
  if (!BUZZER_ENABLED) return;
  tone(BUZZER_PIN, 400, 500); // 400Hz low tone for 500ms
  delay(550);
  noTone(BUZZER_PIN);
}

// CONFIRMATION WINDOW — Double short beep (name shown, proceeding in 3s)
void soundConfirmBeep() {
  if (!BUZZER_ENABLED) return;
  tone(BUZZER_PIN, 1200, 80);
  delay(120);
  tone(BUZZER_PIN, 1200, 80);
  delay(100);
  noTone(BUZZER_PIN);
}

// ----------------------------------------------------------------------------
// Wi-Fi Connection
// ----------------------------------------------------------------------------
void connectToWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.print(F("[WiFi] Connecting to: "));
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(F("."));
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(F("\n[WiFi] Connected successfully!"));
    Serial.print(F("[WiFi] Terminal IP Address: "));
    Serial.println(WiFi.localIP());
    soundSuccessChime();
    sendHeartbeat();
  } else {
    Serial.println(F("\n[WiFi] Connection timeout. Retrying in next loop..."));
  }
}

// ----------------------------------------------------------------------------
// Real AS608 Hardware Fingerprint Enrollment
// ----------------------------------------------------------------------------
bool enrollFingerprint(uint8_t id) {
  if (id < 1 || id > AS608_MAX_CAPACITY) {
    Serial.println(F("[ENROLL] Error: ID must be between 1 and 120."));
    soundErrorChime();
    return false;
  }

  Serial.println(F("\n========================================================"));
  Serial.print(F(">>> STARTING AS608 HARDWARE ENROLLMENT FOR SLOT #"));
  Serial.print(id);
  Serial.println(F(" <<<"));
  Serial.println(F("========================================================"));

  int p = -1;
  Serial.println(F("[ENROLL] Step 1: Place passenger finger firmly on the optical sensor..."));
  soundConfirmBeep();

  // Wait for finger placement (timeout 30 seconds)
  unsigned long start = millis();
  while (p != FINGERPRINT_OK) {
    p = finger.getImage();
    if (p == FINGERPRINT_OK) {
      Serial.println(F("[ENROLL] Image 1 captured successfully!"));
      soundBeep(100);
      break;
    }
    if (millis() - start > 30000) {
      Serial.println(F("[ENROLL] Timed out waiting for finger. Enrollment cancelled."));
      soundErrorChime();
      return false;
    }
    delay(100);
  }

  // Convert image 1 to characteristics
  p = finger.image2Tz(1);
  if (p != FINGERPRINT_OK) {
    Serial.println(F("[ENROLL] Image 1 conversion failed. Sensor error or messy scan."));
    soundErrorChime();
    return false;
  }

  Serial.println(F("[ENROLL] Remove finger from the sensor now..."));
  delay(1500);
  p = 0;
  while (p != FINGERPRINT_NOFINGER) {
    p = finger.getImage();
    delay(100);
  }

  Serial.println(F("\n[ENROLL] Step 2: Place the SAME finger on sensor again to verify..."));
  soundConfirmBeep();
  p = -1;
  start = millis();
  while (p != FINGERPRINT_OK) {
    p = finger.getImage();
    if (p == FINGERPRINT_OK) {
      Serial.println(F("[ENROLL] Image 2 captured successfully!"));
      soundBeep(100);
      break;
    }
    if (millis() - start > 30000) {
      Serial.println(F("[ENROLL] Timed out waiting for second placement. Enrollment cancelled."));
      soundErrorChime();
      return false;
    }
    delay(100);
  }

  // Convert image 2 to characteristics
  p = finger.image2Tz(2);
  if (p != FINGERPRINT_OK) {
    Serial.println(F("[ENROLL] Image 2 conversion failed."));
    soundErrorChime();
    return false;
  }

  // Compare both characteristics and create unified model
  Serial.println(F("[ENROLL] Comparing prints and creating template model..."));
  p = finger.createModel();
  if (p != FINGERPRINT_OK) {
    if (p == FINGERPRINT_ENROLLMISMATCH) {
      Serial.println(F("[ENROLL] ERROR: Fingerprints did not match! Please retry with the same finger."));
    } else {
      Serial.println(F("[ENROLL] Error creating biometric model."));
    }
    soundUnknownAlarm();
    return false;
  }

  // Store model into flash memory at designated slot ID
  Serial.print(F("[ENROLL] Storing template into AS608 Flash Slot #"));
  Serial.print(id);
  Serial.println(F("..."));

  p = finger.storeModel(id);
  if (p == FINGERPRINT_OK) {
    Serial.println(F("\n========================================================"));
    Serial.print(F(" [SUCCESS] FINGERPRINT COMMITTED INTO AS608 FLASH SLOT #"));
    Serial.println(id);
    Serial.println(F(" Commuter is now enrolled and will be identified instantly!"));
    Serial.println(F("========================================================\n"));
    soundSuccessChime();

    // Report enrollment success to Taporaa Backend
    notifyBackendEnrollment(id);
    return true;
  } else {
    Serial.print(F("[ENROLL] Error writing template to flash memory: 0x"));
    Serial.println(p, HEX);
    soundErrorChime();
    return false;
  }
}

// ----------------------------------------------------------------------------
// Help Menu Display
// ----------------------------------------------------------------------------
void printHelpMenu() {
  Serial.println(F("\n========================================================"));
  Serial.println(F("   TAPORAA BIOMETRIC GATE — SERIAL COMMAND REFERENCE    "));
  Serial.println(F("========================================================"));
  Serial.println(F("  LIST          : List all enrolled slots in sensor flash"));
  Serial.println(F("  ENROLL <slot> : Enroll new fingerprint (e.g. ENROLL 1, ENROLL 2)"));
  Serial.println(F("  DELETE <slot> : Erase a fingerprint from sensor (e.g. DELETE 1)"));
  Serial.println(F("  EMPTY         : WIPE ALL fingerprints from sensor memory"));
  Serial.println(F("  STATION <id>  : Switch active gate terminal station (1 to 8)"));
  Serial.println(F("  STATIONS      : List all 8 transit network stations"));
  Serial.println(F("  HELP          : Display this command menu"));
  Serial.println(F("========================================================"));
  Serial.println(F(" * Tip: Slot ID must be between 1 and 120."));
  Serial.print(F(" * Target Server: "));
  Serial.println(API_BASE_URL);
  Serial.println(F("========================================================\n"));
}

// ----------------------------------------------------------------------------
// Delete Specific Fingerprint From Sensor Flash
// ----------------------------------------------------------------------------
bool deleteFingerprint(uint8_t id) {
  if (id < 1 || id > AS608_MAX_CAPACITY) {
    Serial.println(F("[DELETE] Error: Slot ID must be between 1 and 120."));
    soundErrorChime();
    return false;
  }
  Serial.print(F("[DELETE] Erasing template from AS608 Flash Slot #"));
  Serial.print(id);
  Serial.println(F("..."));

  uint8_t p = finger.deleteModel(id);
  if (p == FINGERPRINT_OK) {
    Serial.println(F("\n========================================================"));
    Serial.print(F(" [SUCCESS] AS608 Flash Slot #"));
    Serial.print(id);
    Serial.println(F(" has been ERASED from sensor flash memory."));
    Serial.println(F(" Sensor will no longer recognize this old fingerprint."));
    Serial.println(F("========================================================\n"));
    soundSuccessChime();

    // Tell backend to remove passenger so website reflects immediately
    notifyBackendDeletion(id);
    return true;
  } else {
    Serial.print(F("[DELETE] Error erasing slot #"));
    Serial.print(id);
    Serial.print(F(": Code 0x"));
    Serial.println(p, HEX);
    soundErrorChime();
    return false;
  }
}

// ----------------------------------------------------------------------------
// Wipe ALL Fingerprints From Sensor Flash Memory
// ----------------------------------------------------------------------------
bool emptyAllFingerprints() {
  Serial.println(F("\n========================================================"));
  Serial.println(F(" [WIPING] Emptying ALL fingerprint templates from AS608 flash..."));
  Serial.println(F("========================================================"));

  uint8_t p = finger.emptyDatabase();
  if (p == FINGERPRINT_OK) {
    Serial.println(F(" [SUCCESS] AS608 sensor database has been COMPLETELY WIPED!"));
    Serial.println(F(" All old fingerprints are cleared. 0 templates remaining."));
    Serial.println(F("========================================================\n"));
    soundSuccessChime();
    return true;
  } else {
    Serial.print(F("[EMPTY] Error wiping database: Code 0x"));
    Serial.println(p, HEX);
    soundErrorChime();
    return false;
  }
}

// ----------------------------------------------------------------------------
// List Enrolled Fingerprint Slots
// ----------------------------------------------------------------------------
void listEnrolledSlots() {
  finger.getTemplateCount();
  Serial.println(F("\n========================================================"));
  Serial.print(F(" [AS608 SENSOR FLASH] Total Enrolled Templates: "));
  Serial.println(finger.templateCount);
  Serial.print(F(" [OCCUPIED SLOTS]: "));

  if (finger.templateCount == 0) {
    Serial.println(F("None (Sensor is completely empty)"));
    Serial.println(F("========================================================\n"));
    return;
  }

  bool foundAny = false;
  int maxSlots = (finger.capacity > 0 && finger.capacity <= 120) ? finger.capacity : 120;
  for (int id = 1; id <= maxSlots; id++) {
    if (finger.loadModel(id) == FINGERPRINT_OK) {
      if (foundAny) Serial.print(F(", "));
      Serial.print(F("#"));
      Serial.print(id);
      foundAny = true;
    }
  }
  if (!foundAny) {
    Serial.print(F("(Template count is "));
    Serial.print(finger.templateCount);
    Serial.print(F(", but slot query returned none)"));
  }
  Serial.println(F(""));
  Serial.println(F("========================================================\n"));
}

// ----------------------------------------------------------------------------
// Serial Monitor Command Listener
// ----------------------------------------------------------------------------
void checkSerialCommands() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.length() == 0) return;

    String upperCmd = cmd;
    upperCmd.toUpperCase();

    if (upperCmd.startsWith("ENROLL") || upperCmd.startsWith("E ") || upperCmd.startsWith("REG")) {
      int slot = -1;
      int spaceIdx = cmd.indexOf(' ');
      if (spaceIdx > 0) {
        slot = cmd.substring(spaceIdx + 1).toInt();
      }
      if (slot >= 1 && slot <= AS608_MAX_CAPACITY) {
        enrollFingerprint(slot);
      } else {
        Serial.println(F("[COMMAND] Usage: Type 'ENROLL <slot>' (e.g. ENROLL 1, ENROLL 2)"));
      }
    } else if (upperCmd.startsWith("DELETE") || upperCmd.startsWith("DEL") || upperCmd.startsWith("REMOVE") || upperCmd.startsWith("D ")) {
      int slot = -1;
      int spaceIdx = cmd.indexOf(' ');
      if (spaceIdx > 0) {
        slot = cmd.substring(spaceIdx + 1).toInt();
      }
      if (slot >= 1 && slot <= AS608_MAX_CAPACITY) {
        deleteFingerprint(slot);
      } else {
        Serial.println(F("[COMMAND] Usage: Type 'DELETE <slot>' (e.g. DELETE 1, DELETE 4)"));
      }
    } else if (upperCmd == "EMPTY" || upperCmd == "CLEAR" || upperCmd == "WIPE" || upperCmd == "DELETE ALL" || upperCmd == "RESET") {
      emptyAllFingerprints();
    } else if (upperCmd.startsWith("STATION") || upperCmd.startsWith("ST ")) {
      int spaceIdx = cmd.indexOf(' ');
      if (spaceIdx > 0) {
        int newSt = cmd.substring(spaceIdx + 1).toInt();
        if (newSt >= 1 && newSt <= 8) {
          currentStationId = newSt;
          Serial.println(F("========================================================"));
          Serial.print(F(" [STATION SWITCHED] Active Gate is now: Station #"));
          Serial.print(currentStationId);
          Serial.print(F(" — "));
          Serial.println(getStationNameById(currentStationId));
          Serial.println(F(" All touch-in and touch-out scans will occur here!"));
          Serial.println(F("========================================================\n"));
          soundSuccessChime();
        } else {
          Serial.println(F("[STATION] Invalid station ID (1 to 8). Type STATIONS to list."));
          soundErrorChime();
        }
      } else {
        printStationList();
      }
    } else if (upperCmd == "STATIONS") {
      printStationList();
    } else if (upperCmd == "LIST" || upperCmd == "SHOW" || upperCmd == "L") {
      listEnrolledSlots();
    } else if (upperCmd == "HELP" || upperCmd == "H" || upperCmd == "?") {
      printHelpMenu();
    } else if (cmd.toInt() >= 1 && cmd.toInt() <= AS608_MAX_CAPACITY) {
      // Direct slot number typed, e.g. "1" or "2"
      Serial.print(F("[COMMAND] Slot #"));
      Serial.print(cmd.toInt());
      Serial.println(F(" entered. Starting enrollment..."));
      enrollFingerprint(cmd.toInt());
    } else {
      Serial.println(F("[COMMAND] Unrecognized command. Type HELP for command list."));
    }
  }
}

// ----------------------------------------------------------------------------
// Fingerprint Scan & Recognition
// ----------------------------------------------------------------------------
void readFingerprint() {
  uint8_t p = finger.getImage();
  if (p == FINGERPRINT_NOFINGER) {
    if (millis() - lastScanTime > 1500) {
      lastScannedFingerId = -1;
    }
    return;
  }

  if (p != FINGERPRINT_OK) {
    Serial.println(F("[AS608] Optical sensor error getting image."));
    return;
  }

  // Convert image to template
  p = finger.image2Tz();
  if (p != FINGERPRINT_OK) {
    Serial.println(F("[AS608] Fingerprint image too messy or partial."));
    return;
  }

  // Search database inside AS608 flash memory
  p = finger.fingerFastSearch();

  if (p == FINGERPRINT_OK) {
    // MATCH FOUND
    int fingerId = finger.fingerID;
    int confidence = finger.confidence;

    Serial.println(F("\n--------------------------------------------------------"));
    Serial.print(F("[AS608] RECOGNIZED Fingerprint Slot #"));
    Serial.print(fingerId);
    Serial.print(F(" (Confidence: "));
    Serial.print(confidence);
    Serial.println(F(")"));

    // Debounce check
    if (fingerId == lastScannedFingerId && (millis() - lastScanTime < DEBOUNCE_MS)) {
      Serial.println(F("[AS608] Debounced: Finger still placed on sensor."));
      return;
    }

    lastScannedFingerId = fingerId;
    lastScanTime = millis();

    // Process Check-In or Check-Out with Confirmation Workflow
    processTransitScan(fingerId, confidence);

  } else if (p == FINGERPRINT_NOTFOUND) {
    // UNKNOWN / UNREGISTERED FINGERPRINT
    Serial.println(F("\n[AS608] *** SECURITY ALERT: Unknown fingerprint! No match in AS608 memory. ***"));

    if (millis() - lastScanTime < DEBOUNCE_MS) {
      return;
    }
    lastScanTime = millis();

    // 1. Immediately sound distinct alarm buzzer — 5 rapid sharp beeps
    soundUnknownAlarm();

    // 2. Report unknown fingerprint event to Taporaa Backend
    reportUnknownFingerprint();

  } else {
    Serial.print(F("[AS608] Communication error code: 0x"));
    Serial.println(p, HEX);
  }
}

// ----------------------------------------------------------------------------
// Transit Scan Processing — WITH CONFIRMATION STEP
// Step 1: Lookup passenger name (no state change)
// Step 2: Show name, wait 3 seconds (confirmation window)
// Step 3: Commit check-in or check-out
// ----------------------------------------------------------------------------
void processTransitScan(int fingerId, int confidence) {
  String gateMode = String(GATE_TYPE);
  gateMode.toLowerCase();

  // ---- STEP 1: Passenger Lookup (get name before committing) ----
  Serial.println(F("[TRANSIT] Step 1: Looking up passenger name from Taporaa backend..."));
  
  HTTPClient lookupHttp;
  String lookupUrl = String(API_BASE_URL) + "/api/device/passenger-lookup";
  
  lookupHttp.begin(lookupUrl);
  lookupHttp.addHeader("Content-Type", "application/json");
  lookupHttp.addHeader("x-device-token", DEVICE_TOKEN);
  lookupHttp.setTimeout(8000);

  StaticJsonDocument<128> lookupDoc;
  lookupDoc["fingerprint_id"] = fingerId;
  
  String lookupBody;
  serializeJson(lookupDoc, lookupBody);
  
  int lookupCode = lookupHttp.POST(lookupBody);
  String lookupResponse = lookupHttp.getString();
  lookupHttp.end();

  Serial.print(F("[LOOKUP] HTTP Code: "));
  Serial.println(lookupCode);

  String passengerName = "";
  float walletBalance = 0;
  bool hasActiveJourney = false;
  String action = (gateMode == "exit") ? "CHECK-OUT" : "CHECK-IN";

  if (lookupCode == 200) {
    StaticJsonDocument<512> lookupResult;
    DeserializationError err = deserializeJson(lookupResult, lookupResponse);
    if (!err && lookupResult["success"]) {
      passengerName = lookupResult["passenger"]["name"].as<String>();
      walletBalance = lookupResult["passenger"]["wallet_balance"].as<float>();
      hasActiveJourney = lookupResult["has_active_journey"].as<bool>();

      String entryStationName = "Station #1";
      if (hasActiveJourney && lookupResult["active_journey"].is<JsonObject>()) {
        entryStationName = lookupResult["active_journey"]["entry_station_name"].as<String>();
      }

      // Determine correct action based on active journey state
      if (hasActiveJourney) {
        action = "CHECK-OUT";
      } else {
        action = "CHECK-IN";
      }

      Serial.println(F(""));
      Serial.println(F("╔══════════════════════════════════════════════════════╗"));
      Serial.print(F("║  PASSENGER     : "));
      Serial.println(passengerName);
      Serial.print(F("║  ACTION        : "));
      Serial.println(action);
      if (hasActiveJourney) {
        Serial.print(F("║  BOARDED AT    : "));
        Serial.println(entryStationName);
        Serial.print(F("║  EXIT TERMINAL : "));
        Serial.print(getStationNameById(currentStationId));
        Serial.print(F(" (#"));
        Serial.print(currentStationId);
        Serial.println(F(")"));
      } else {
        Serial.print(F("║  BOARDING AT   : "));
        Serial.print(getStationNameById(currentStationId));
        Serial.print(F(" (#"));
        Serial.print(currentStationId);
        Serial.println(F(")"));
      }
      Serial.print(F("║  WALLET BALANCE: Rs."));
      Serial.println(walletBalance, 2);
      Serial.println(F("║  Turnstile proceeding in 3 seconds...                ║"));
      Serial.println(F("╚══════════════════════════════════════════════════════╝"));

      // Confirmation double beep
      soundConfirmBeep();
      
      // 3 second window — passenger sees their name displayed
      delay(3000);
    } else {
      Serial.println(F("[LOOKUP] Could not parse passenger data — aborting."));
      soundErrorChime();
      return;
    }
  } else if (lookupCode == 404) {
    // Passenger not recognized in database — sound alarm, do NOT proceed
    Serial.println(F("[LOOKUP] *** PASSENGER NOT IN DATABASE — UNAUTHORIZED ACCESS DENIED ***"));
    Serial.print(F("[TIP] This fingerprint is still saved in AS608 Sensor Flash Slot #"));
    Serial.print(fingerId);
    Serial.println(F("! To erase it from sensor memory, type: DELETE "));
    Serial.println(fingerId);
    soundUnknownAlarm();
    reportUnknownFingerprint();
    return;
  } else {
    Serial.print(F("[LOOKUP] Backend error: "));
    Serial.println(lookupCode);
    soundErrorChime();
    return;
  }

  // ---- STEP 2: Commit check-in or check-out ----
  Serial.print(F("[TRANSIT] Step 2: Committing "));
  Serial.println(action + "...");

  HTTPClient http;
  String url;
  if (action == "CHECK-OUT") {
    url = String(API_BASE_URL) + "/api/device/check-out";
  } else {
    url = String(API_BASE_URL) + "/api/device/check-in";
  }

  Serial.print(F("[HTTP] POST: "));
  Serial.println(url);

  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-device-token", DEVICE_TOKEN);
  http.setTimeout(10000);

  StaticJsonDocument<256> doc;
  doc["fingerprint_id"] = fingerId;
  doc["station_id"] = currentStationId;
  doc["gate_type"] = gateMode;
  doc["device_id"] = DEVICE_ID;

  String requestBody;
  serializeJson(doc, requestBody);

  int httpCode = http.POST(requestBody);
  String response = http.getString();
  http.end();

  Serial.print(F("[HTTP] Response Code: "));
  Serial.println(httpCode);
  Serial.print(F("[HTTP] Payload: "));
  Serial.println(response);

  if (httpCode == 200 || httpCode == 201) {
    StaticJsonDocument<512> resDoc;
    DeserializationError error = deserializeJson(resDoc, response);

    if (!error) {
      const char* gateCmd = resDoc["gate_command"];
      const char* displayText = resDoc["display_text"];
      float fareDeducted = resDoc["fare_deducted"] | 0.0;
      float updatedBal = resDoc["updated_balance"] | (walletBalance - fareDeducted);

      if (displayText) {
        Serial.print(F("[LCD DISPLAY] "));
        Serial.println(displayText);
      }

      if (gateCmd && String(gateCmd) == "OPEN") {
        Serial.println(F(""));
        Serial.println(F("╔══════════════════════════════════════════════════════╗"));
        if (action == "CHECK-OUT") {
          Serial.println(F("║  ✓ CHECK-OUT COMPLETED & TURNSTILE UNLOCKED!         ║"));
          Serial.print(F("║  Fare Deducted : Rs. "));
          Serial.println(fareDeducted, 2);
          Serial.print(F("║  New Balance   : Rs. "));
          Serial.println(updatedBal, 2);
        } else {
          Serial.println(F("║  ✓ CHECK-IN COMPLETED & TURNSTILE UNLOCKED!          ║"));
          Serial.print(F("║  Boarded at    : "));
          Serial.println(getStationNameById(currentStationId));
          Serial.print(F("║  Wallet Balance: Rs. "));
          Serial.println(walletBalance, 2);
        }
        Serial.println(F("╚══════════════════════════════════════════════════════╝"));
        Serial.print(F("[GATE] "));
        Serial.print(passengerName);
        Serial.println(F(" — ACCESS APPROVED. Opening turnstile."));
        soundSuccessChime();
        openGateActuator();
      } else {
        Serial.println(F("[GATE] Gate command is not OPEN. Turnstile stays locked."));
        soundErrorChime();
      }
    }
  } else if (httpCode == 409) {
    Serial.println(F("[GATE] Duplicate journey detected — already checked in."));
    soundErrorChime();
  } else {
    Serial.print(F("[GATE] Request failed or rejected by server: "));
    Serial.println(httpCode);
    soundErrorChime();
  }
}

// ----------------------------------------------------------------------------
// Security Alert Reporting
// ----------------------------------------------------------------------------
void reportUnknownFingerprint() {
  HTTPClient http;
  String url = String(API_BASE_URL) + "/api/hardware/unknown-fingerprint";

  Serial.print(F("[HTTP] Reporting Unknown Fingerprint to: "));
  Serial.println(url);

  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-device-token", DEVICE_TOKEN);
  http.setTimeout(5000);

  StaticJsonDocument<256> doc;
  doc["device_id"] = DEVICE_ID;
  doc["station_id"] = STATION_ID;

  String requestBody;
  serializeJson(doc, requestBody);

  int httpCode = http.POST(requestBody);
  Serial.print(F("[HTTP] Unknown Alert Response Code: "));
  Serial.println(httpCode);

  http.end();
}

// ----------------------------------------------------------------------------
// Heartbeat & Remote Command Polling
// ----------------------------------------------------------------------------
void sendHeartbeat() {
  HTTPClient http;
  String url = String(API_BASE_URL) + "/api/hardware/heartbeat";

  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-device-token", DEVICE_TOKEN);
  http.setTimeout(8000);

  StaticJsonDocument<256> doc;
  doc["device_id"] = DEVICE_ID;
  doc["station_id"] = STATION_ID;
  doc["role"] = GATE_TYPE;
  doc["ip"] = WiFi.localIP().toString();

  String requestBody;
  serializeJson(doc, requestBody);

  int httpCode = http.POST(requestBody);
  if (httpCode == 200) {
    String payload = http.getString();
    StaticJsonDocument<256> resDoc;
    if (!deserializeJson(resDoc, payload)) {
      // Check if web dashboard requested enrollment
      if (resDoc.containsKey("pending_enroll_slot") && resDoc["pending_enroll_slot"].as<int>() > 0) {
        int targetSlot = resDoc["pending_enroll_slot"].as<int>();
        Serial.print(F("[REMOTE] Web Dashboard requested enrollment for Slot #"));
        Serial.println(targetSlot);
        enrollFingerprint(targetSlot);
      }
    }
  }
  http.end();
}

// ----------------------------------------------------------------------------
// Backend Enrollment Sync
// ----------------------------------------------------------------------------
void notifyBackendEnrollment(int slot) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println(F("[BACKEND SYNC] Wi-Fi not connected! Cannot notify website."));
    return;
  }

  HTTPClient http;
  String url = String(API_BASE_URL) + "/api/hardware/event";
  Serial.print(F("[BACKEND SYNC] Registering commuter on website at: "));
  Serial.println(url);

  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-device-token", DEVICE_TOKEN);
  http.setTimeout(8000);

  StaticJsonDocument<256> doc;
  doc["type"] = "ENROLL_SUCCESS";
  doc["fingerprint_id"] = slot;
  doc["device_id"] = DEVICE_ID;
  doc["station_name"] = "AS608 Gate Terminal";

  String requestBody;
  serializeJson(doc, requestBody);
  int httpCode = http.POST(requestBody);
  String response = http.getString();
  http.end();

  Serial.print(F("[BACKEND SYNC] HTTP Status: "));
  Serial.println(httpCode);
  if (httpCode == 200 || httpCode == 201) {
    Serial.println(F("========================================================"));
    Serial.print(F(" [WEBSITE SYNC SUCCESS] Commuter #"));
    Serial.print(slot);
    Serial.println(F(" is now ACTIVE on the website with Rs. 250 balance!"));
    Serial.println(F(" It will appear immediately in your Admin Dashboard table."));
    Serial.println(F("========================================================\n"));
  } else {
    Serial.print(F("[BACKEND SYNC WARNING] Server response: "));
    Serial.println(response);
    Serial.print(F(" -> Check that API_BASE_URL in firmware_config.h matches: "));
    Serial.println(API_BASE_URL);
  }
}

// ----------------------------------------------------------------------------
// Backend Deletion Sync
// ----------------------------------------------------------------------------
void notifyBackendDeletion(int slot) {
  if (WiFi.status() != WL_CONNECTED) return;

  HTTPClient http;
  String url = String(API_BASE_URL) + "/api/hardware/event";

  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-device-token", DEVICE_TOKEN);
  http.setTimeout(8000);

  StaticJsonDocument<256> doc;
  doc["type"] = "ENROLL_DELETE";
  doc["fingerprint_id"] = slot;
  doc["device_id"] = DEVICE_ID;
  doc["station_name"] = "AS608 Gate Terminal";

  String requestBody;
  serializeJson(doc, requestBody);
  int httpCode = http.POST(requestBody);
  http.end();

  Serial.print(F("[BACKEND SYNC] Deletion synced with website. Code: "));
  Serial.println(httpCode);
}

// ----------------------------------------------------------------------------
// Gate Actuator Relay Control
// ----------------------------------------------------------------------------
void openGateActuator() {
  if (SAFE_TEST_MODE) {
    Serial.println(F("[SAFETY] SAFE_TEST_MODE is ACTIVE: Physical relay is disabled to protect hardware."));
    digitalWrite(LED_STATUS_PIN, HIGH);
    delay(GATE_OPEN_TIME_MS);
    digitalWrite(LED_STATUS_PIN, LOW);
    return;
  }

  Serial.println(F("[RELAY] Energizing relay module..."));
  if (RELAY_ACTIVE_LOW) {
    digitalWrite(RELAY_PIN, LOW);  // Turn ON active-low relay
  } else {
    digitalWrite(RELAY_PIN, HIGH); // Turn ON active-high relay
  }
  digitalWrite(LED_STATUS_PIN, HIGH);

  delay(GATE_OPEN_TIME_MS);

  if (RELAY_ACTIVE_LOW) {
    digitalWrite(RELAY_PIN, HIGH); // Turn OFF active-low relay
  } else {
    digitalWrite(RELAY_PIN, LOW);  // Turn OFF active-high relay
  }
  digitalWrite(LED_STATUS_PIN, LOW);
  Serial.println(F("[RELAY] Relay de-energized. Turnstile re-locked."));
}
