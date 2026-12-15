/*
  Bubble Vase - BASE on an ESP32 DevKit (ESP32-WROOM-32)  (Arduino Cloud device "Spin")
  v1-devkit, 2026-12-15: same job as BubbleVase_Base, moved off the dead Nano ESP32.

  WHAT THIS BOARD DOES
  The base doesn't move anything any more (both motors ride on top, on the Wand R4).
  Its one job is to SENSE: it listens to the three HLK-LD2450 mmWave radars in the
  base, works out where people are standing around the vase, and tells Arduino Cloud:
    - how many people are around      -> peopleCount
    - where the closest one is        -> nearestAngle (deg) + nearestDist (cm)
    - whether two people are hugging  -> hugOn
    - a one-line summary              -> baseStatus
  The top boards (Wand R4, Rainbow) can then react to those variables.

  HOW THE SKETCH IS ORGANISED (read it in this order)
    1. Settings you might change   (pins, radar angles, hug rules)
    2. Reading one radar           (the LD2450 sends a 30-byte "frame" ~10x a second)
    3. Radar -> vase coordinates   (turn each radar's view into one shared map)
    4. Merging + hug logic         (the same person seen by two radars = one person)
    5. setup() and loop()

  BOARD SETTINGS (Arduino IDE / arduino-cli)
    Board: "ESP32 Dev Module" (esp32 by Espressif)   FQBN esp32:esp32:esp32
    Pin numbers below are GPIO numbers = the "Dxx" labels printed on the DevKit.

  WHY NO SERIAL MONITOR ON THIS BOARD
    The classic ESP32 has exactly 3 serial ports (UARTs). We need all 3 for the
    radars, so UART0 (normally the USB Serial Monitor) is moved to pins 34/33 for
    radar 3. Watch baseStatus in Arduino Cloud instead. USB uploading still works:
    the chip's built-in loader uses its own pins at reset.
*/

#include "thingProperties.h"

// ============================================================================
// 1. SETTINGS
// ============================================================================

const char* VERSION = "base v1-devkit";

// Which pins each radar is wired to. Only the radar's TX -> Nano RX wire is
// really needed (the radar talks, we listen). The Nano TX pin is set anyway in
// case we ever want to send the radar commands.
struct RadarWiring {
  HardwareSerial* port;   // which hardware UART inside the ESP32 reads it
  int  rxPin;             // Nano pin that receives (wired to radar TX)
  int  txPin;             // Nano pin that sends    (wired to radar RX)
  float angleDeg;         // where the radar sits in the base, CAD angle (0 deg = Perma-Proto side)
  bool flipX;             // set true if left/right comes out mirrored for this radar
};

RadarWiring radarWiring[3] = {
  { &Serial1, 26, 27,  60.0, false },   // radar 1: TX -> D26
  { &Serial2, 16, 17, 180.0, false },   // radar 2: TX -> RX2 (GPIO16)
  { &Serial0, 34, 33, 300.0, false },   // radar 3: TX -> D34 (this is the USB-console UART, moved)
};
// If a radar shows people on the wrong side of the vase, swap its angleDeg
// with the radar it was confused with. Wave at one radar at a time and watch
// which number lights up in baseStatus.

const long  RADAR_BAUD      = 256000;  // LD2450 factory speed
const float RADAR_MOUNT_R   = 94.0;    // mm from vase centre to the radar face
const float MAX_RANGE_MM    = 3000.0;  // ignore anything further than 3 m
const float SAME_PERSON_MM  = 300.0;   // two radars seeing points this close = same person
const unsigned long RADAR_TIMEOUT_MS = 1000;  // no frame for 1 s = radar unplugged

// Hug rules: two people closer than hugGap (cm) for HUG_HOLD_MS -> hugOn = true.
// It turns off again only after they've been apart for HUG_RELEASE_MS, so a
// wobbly reading doesn't make it flicker.
const int           HUG_GAP_DEFAULT_CM = 50;
const float         HUG_MAX_RANGE_MM   = 2000.0;  // only count hugs within 2 m of the vase
const unsigned long HUG_HOLD_MS        = 1500;
const unsigned long HUG_RELEASE_MS     = 2000;

// Don't flood the Cloud: send new values at most twice a second, and round
// them so tiny jitters don't count as a change.
const unsigned long PUBLISH_EVERY_MS = 500;

// ============================================================================
// 2. READING ONE RADAR
// ============================================================================
//
// The LD2450 sends this 30-byte frame about 10 times a second:
//   AA FF 03 00 | target 1 (8 bytes) | target 2 (8) | target 3 (8) | 55 CC
// Each target is four 16-bit numbers, low byte first:
//   x (mm, left/right), y (mm, straight out), speed (cm/s), resolution (mm)
// Odd detail: the top bit is a SIGN flag, not normal two's complement.
//   top bit 1 -> positive value = raw - 32768
//   top bit 0 -> negative value = -raw
// An empty slot (no one there) is all zeros.

struct Target {
  bool  valid;
  float x, y;     // mm, in the radar's own view
};

struct Person { float X, Y; };   // mm, on the vase-centred map (section 3)
// (Both structs live up here on purpose: the Arduino IDE quietly adds
//  declarations for your functions just above the first function, so any
//  type a function uses has to be defined before that point.)

struct Radar {
  uint8_t frame[30];
  int     pos = 0;                 // how many bytes of the current frame we have
  Target  targets[3];
  unsigned long lastFrameMs = 0;   // when we last got a full, good frame
  bool alive() { return lastFrameMs && millis() - lastFrameMs < RADAR_TIMEOUT_MS; }
};

Radar radars[3];

const uint8_t HEADER[4] = { 0xAA, 0xFF, 0x03, 0x00 };
const uint8_t TAIL[2]   = { 0x55, 0xCC };

int16_t decodeSigned(uint8_t lo, uint8_t hi) {
  uint16_t raw = lo | (hi << 8);
  if (raw & 0x8000) return (int16_t)(raw - 0x8000);
  return -(int16_t)raw;
}

void parseFrame(Radar& r) {
  for (int t = 0; t < 3; t++) {
    const uint8_t* b = &r.frame[4 + t * 8];
    bool empty = true;
    for (int i = 0; i < 8; i++) if (b[i]) empty = false;
    r.targets[t].valid = !empty;
    if (empty) continue;
    r.targets[t].x = decodeSigned(b[0], b[1]);
    r.targets[t].y = decodeSigned(b[2], b[3]);
    if (r.targets[t].y <= 0 || r.targets[t].y > MAX_RANGE_MM) r.targets[t].valid = false;
  }
  r.lastFrameMs = millis();
}

// Feed every byte that has arrived into a small "state machine":
// first wait for the 4 header bytes in a row, then collect the rest, then
// check the 2 tail bytes. Anything that doesn't match -> start over.
// This way we never get stuck half-way through a frame.
void readRadar(int i) {
  HardwareSerial* port = radarWiring[i].port;
  Radar& r = radars[i];
  while (port->available()) {
    uint8_t c = port->read();
    if (r.pos < 4) {
      if (c == HEADER[r.pos]) r.frame[r.pos++] = c;
      else r.pos = (c == HEADER[0]) ? 1 : 0;
      continue;
    }
    r.frame[r.pos++] = c;
    if (r.pos == 30) {
      if (r.frame[28] == TAIL[0] && r.frame[29] == TAIL[1]) parseFrame(r);
      r.pos = 0;
    }
  }
  if (!r.alive()) for (auto& t : r.targets) t.valid = false;  // unplugged -> forget old people
}

// ============================================================================
// 3. RADAR VIEW -> VASE MAP
// ============================================================================
//
// Each radar only knows "x to my side, y straight ahead of me".
// To compare radars we put everyone on ONE map centred on the vase:
//   forward = the direction the radar faces (out from the centre, at angleDeg)
//   side    = 90 degrees to its left
//   point   = (mount radius + y) * forward  +  x * side

Person toVase(int radar, const Target& t) {
  float a = radarWiring[radar].angleDeg * DEG_TO_RAD;
  float x = radarWiring[radar].flipX ? -t.x : t.x;
  float fwdX = cos(a),  fwdY = sin(a);
  float sideX = -sin(a), sideY = cos(a);
  float d = RADAR_MOUNT_R + t.y;
  return { d * fwdX + x * sideX, d * fwdY + x * sideY };
}

// ============================================================================
// 4. MERGING + HUG LOGIC
// ============================================================================

Person people[9];   // 3 radars x 3 targets at most
int    nPeople = 0;

float distance(const Person& a, const Person& b) { return hypot(a.X - b.X, a.Y - b.Y); }

// Collect every target from every radar. If a new point is within
// SAME_PERSON_MM of someone we already have, it's the same person seen by
// the neighbouring radar (their views overlap at the edges): average them.
void buildPeopleList() {
  nPeople = 0;
  for (int r = 0; r < 3; r++) {
    for (int t = 0; t < 3; t++) {
      if (!radars[r].targets[t].valid) continue;
      Person p = toVase(r, radars[r].targets[t]);
      bool merged = false;
      for (int k = 0; k < nPeople; k++) {
        if (distance(people[k], p) < SAME_PERSON_MM) {
          people[k].X = (people[k].X + p.X) / 2;
          people[k].Y = (people[k].Y + p.Y) / 2;
          merged = true;
          break;
        }
      }
      if (!merged && nPeople < 9) people[nPeople++] = p;
    }
  }
}

// Is there any pair of people, both near the vase, standing closer than hugGap?
// Note: if two people are pressed together the radar may see them as ONE
// target. That's something to test for real (see the test list in README).
bool twoPeopleClose() {
  float gapMm = hugGap * 10.0;
  for (int i = 0; i < nPeople; i++)
    for (int j = i + 1; j < nPeople; j++) {
      bool nearVase = hypot(people[i].X, people[i].Y) < HUG_MAX_RANGE_MM &&
                      hypot(people[j].X, people[j].Y) < HUG_MAX_RANGE_MM;
      if (nearVase && distance(people[i], people[j]) < gapMm) return true;
    }
  return false;
}

unsigned long closeSinceMs = 0, apartSinceMs = 0;
bool hugState = false;

void updateHug() {
  unsigned long now = millis();
  if (twoPeopleClose()) {
    apartSinceMs = 0;
    if (!closeSinceMs) closeSinceMs = now;
    if (now - closeSinceMs >= HUG_HOLD_MS) hugState = true;
  } else {
    closeSinceMs = 0;
    if (!apartSinceMs) apartSinceMs = now;
    if (now - apartSinceMs >= HUG_RELEASE_MS) hugState = false;
  }
}

// Runs when you change hugGap on the dashboard. A brand-new Cloud variable
// starts at 0, so anything silly falls back to the default.
void onHugGapChange() {
  if (hugGap < 10 || hugGap > 300) hugGap = HUG_GAP_DEFAULT_CM;
}

// ============================================================================
// 5. SETUP + LOOP
// ============================================================================

void publish() {
  // nearest person
  int nearest = -1;
  float best = 1e9;
  for (int i = 0; i < nPeople; i++) {
    float d = hypot(people[i].X, people[i].Y);
    if (d < best) { best = d; nearest = i; }
  }
  peopleCount = nPeople;
  hugOn = hugState;
  if (nearest >= 0) {
    int ang = (int)lround(atan2(people[nearest].Y, people[nearest].X) * RAD_TO_DEG);
    nearestAngle = ((ang + 360) % 360) / 5 * 5;      // round to 5 degrees
    nearestDist  = (int)(best / 10) / 5 * 5;          // cm, rounded to 5 cm
  } else {
    nearestAngle = -1;                               // -1 = nobody there
    nearestDist  = -1;
  }

  String radarsAlive = "";
  for (int r = 0; r < 3; r++) radarsAlive += radars[r].alive() ? String(r + 1) : String("-");
  baseStatus = String(VERSION) + " | radars " + radarsAlive +
               " | people " + peopleCount +
               (nearest >= 0 ? " | nearest " + String(nearestAngle) + "deg " + nearestDist + "cm" : "") +
               " | hug " + (hugOn ? "YES" : "no");

}

void setup() {
  delay(500);

  hugGap = HUG_GAP_DEFAULT_CM;
  for (int i = 0; i < 3; i++)
    radarWiring[i].port->begin(RADAR_BAUD, SERIAL_8N1, radarWiring[i].rxPin, radarWiring[i].txPin);

  initProperties();
  ArduinoCloud.begin(ArduinoIoTPreferredConnection);
  setDebugMessageLevel(DBG_NONE);   // Cloud debug text would go out UART0 = radar 3's port
}

unsigned long lastPublishMs = 0;

void loop() {
  ArduinoCloud.update();                // keeps Wi-Fi + Cloud alive, handles OTA
  for (int i = 0; i < 3; i++) readRadar(i);
  buildPeopleList();
  updateHug();

  if (millis() - lastPublishMs >= PUBLISH_EVERY_MS) {
    lastPublishMs = millis();
    publish();
  }
}
