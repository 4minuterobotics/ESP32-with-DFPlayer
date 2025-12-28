/*
  ESP32 Hub Starter (DFPlayer Mini MP3)
  - Plays MP3 tracks from DFPlayer's microSD card
  - Triggers via Serial commands (and optional buttons)
  - Good “hub baseline” before you add wireless sensors (ESP-NOW, etc.)

  DFPlayer microSD structure (recommended):
    /mp3/0001.mp3
    /mp3/0002.mp3
    /mp3/0003.mp3
  DFPlayer plays by track number in /mp3 (0001..3000)

  SERIAL COMMANDS (open Serial Monitor @ 115200, line endings "Newline"):
    1   -> play track 1
    2   -> play track 2
    3   -> play track 3
    p   -> pause
    r   -> resume
    s   -> stop
    +   -> volume up
    -   -> volume down
*/

#include <Arduino.h>
#include "DFRobotDFPlayerMini.h"

// -------------------- PIN CONFIG --------------------
// ESP32 UART2 default pins are often RX=16, TX=17 (works on many dev boards)
static const int DF_RX_PIN = 16; // ESP32 RX2  <- DFPlayer TX
static const int DF_TX_PIN = 17; // ESP32 TX2  -> DFPlayer RX (see note below)

static const int DF_BUSY_PIN = -1; // Optional: DFPlayer BUSY pin (LOW while playing). If not used, set to -1.
static const int BTN_DOOR_PIN  = 25; // Optional button trigger
static const int BTN_MOTION_PIN = 26; // Optional button trigger

// DFPlayer RX is *sometimes* picky. Many people add a ~1k resistor in series on ESP32->DFPlayer RX,
// or a simple divider (e.g., 1k + 2k) to drop 3.3V UART down a bit. Often 3.3V works fine though.

// -------------------- GLOBALS --------------------
HardwareSerial DFSerial(2);          // UART2
DFRobotDFPlayerMini dfplayer;

int volumeLevel = 22; // 0..30 (start comfy)

// Map "events" to track numbers (these are filenames /mp3/0001.mp3 etc.)
enum EventType { EVT_DOOR_OPEN, EVT_MOTION, EVT_WARNING };

int trackForEvent(EventType e) {
  switch (e) {
    case EVT_DOOR_OPEN: return 1; // /mp3/0001.mp3
    case EVT_MOTION:    return 2; // /mp3/0002.mp3
    case EVT_WARNING:   return 3; // /mp3/0003.mp3
    default:            return 1;
  }
}

bool isDfPlaying() {
  if (DF_BUSY_PIN < 0) return false;     // If you didn't wire BUSY, we can't know reliably
  return digitalRead(DF_BUSY_PIN) == LOW; // LOW while playing
}

void playEvent(EventType e) {
  int track = trackForEvent(e);

  // If you want interrupt-style behavior (new event overrides current), stop first:
  dfplayer.stop();
  delay(50);

  Serial.printf("Playing track %d for event %d\n", track, (int)e);
  dfplayer.playMp3Folder(track); // plays /mp3/####.mp3
}

void printHelp() {
  Serial.println("\nCommands:");
  Serial.println("  1/2/3  -> play track 1/2/3");
  Serial.println("  p      -> pause");
  Serial.println("  r      -> resume");
  Serial.println("  s      -> stop");
  Serial.println("  + / -  -> volume up/down");
  Serial.println("  h      -> help\n");
}

void setup() {
  Serial.begin(115200);
  delay(200);

  // Optional buttons
  pinMode(BTN_DOOR_PIN, INPUT_PULLUP);
  pinMode(BTN_MOTION_PIN, INPUT_PULLUP);

  // Optional BUSY pin
  if (DF_BUSY_PIN >= 0) {
    pinMode(DF_BUSY_PIN, INPUT_PULLUP);
  }

  // Start UART2 for DFPlayer
  DFSerial.begin(9600, SERIAL_8N1, DF_RX_PIN, DF_TX_PIN);
  delay(200);

  Serial.println("ESP32 DFPlayer Hub starting...");

  // Init DFPlayer
  if (!dfplayer.begin(DFSerial)) {
    Serial.println("ERROR: DFPlayer Mini not found / not responding.");
    Serial.println("Check wiring: ESP32 RX<-DF TX, ESP32 TX->DF RX, GND common, power stable.");
    while (true) { delay(1000); }
  }

  dfplayer.setTimeOut(500);
  dfplayer.EQ(DFPLAYER_EQ_NORMAL);
  dfplayer.outputDevice(DFPLAYER_DEVICE_SD);

  dfplayer.volume(volumeLevel); // 0..30
  Serial.printf("DFPlayer ready. Volume=%d\n", volumeLevel);

  printHelp();
  Serial.println("Tip: Put MP3s as /mp3/0001.mp3, /mp3/0002.mp3, ... on the DFPlayer microSD.\n");
}

void handleSerialCommands() {
  if (!Serial.available()) return;

  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "1") playEvent(EVT_DOOR_OPEN);
  else if (cmd == "2") playEvent(EVT_MOTION);
  else if (cmd == "3") playEvent(EVT_WARNING);
  else if (cmd == "p") { dfplayer.pause(); Serial.println("Paused"); }
  else if (cmd == "r") { dfplayer.start(); Serial.println("Resumed"); }
  else if (cmd == "s") { dfplayer.stop(); Serial.println("Stopped"); }
  else if (cmd == "+") {
    volumeLevel = min(30, volumeLevel + 1);
    dfplayer.volume(volumeLevel);
    Serial.printf("Volume=%d\n", volumeLevel);
  }
  else if (cmd == "-") {
    volumeLevel = max(0, volumeLevel - 1);
    dfplayer.volume(volumeLevel);
    Serial.printf("Volume=%d\n", volumeLevel);
  }
  else if (cmd == "h") printHelp();
  else {
    Serial.println("Unknown command. Type 'h' for help.");
  }
}

void handleButtons() {
  static uint32_t lastDoorMs = 0;
  static uint32_t lastMotionMs = 0;

  // Basic debounce / rate limit
  const uint32_t debounceMs = 250;

  if (digitalRead(BTN_DOOR_PIN) == LOW && millis() - lastDoorMs > debounceMs) {
    lastDoorMs = millis();
    playEvent(EVT_DOOR_OPEN);
  }

  if (digitalRead(BTN_MOTION_PIN) == LOW && millis() - lastMotionMs > debounceMs) {
    lastMotionMs = millis();
    playEvent(EVT_MOTION);
  }
}

void loop() {
  handleSerialCommands();
  handleButtons();

  // Example: if you wired BUSY, you can print state changes
  static bool lastPlaying = false;
  if (DF_BUSY_PIN >= 0) {
    bool nowPlaying = isDfPlaying();
    if (nowPlaying != lastPlaying) {
      lastPlaying = nowPlaying;
      Serial.printf("DFPlayer state: %s\n", nowPlaying ? "PLAYING" : "IDLE");
    }
  }

  delay(10);
}
