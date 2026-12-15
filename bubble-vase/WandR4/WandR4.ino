// Bubble Vase on UNO R4 WiFi + gShield v5b, controlled from Arduino Cloud.
// v3: two motors.
//   X slot = BASE stepper:  STEP D2, DIR D5
//   Y slot = WAND stepper:  STEP D3, DIR D6
//   Shared enable D8 (LOW = on). MS0/MS1 open = 8x -> 1600 steps/rev (motor shaft).
// Blower: D9 -> MOSFET driver "In".
// Both motors are stepped from one 20 kHz hardware timer, so Wi-Fi never makes them stutter.
// Reverse uses the v2 fix: ramp stops at exactly 0, then DIR flips, then it ramps back up.
// baseSpeed starts at 0, so the base never moves on power-up until you set it in the Cloud.
#include "thingProperties.h"
#include "FspTimer.h"

const int X_STEP = 2, X_DIR = 5;   // base
const int Y_STEP = 3, Y_DIR = 6;   // wand
const int EN_PIN  = 8;
const int FAN_PIN = 9;
const float STEPS_PER_REV = 1600.0;
const float TICK_HZ = 20000.0;
const float WAND_ACCEL = 800.0;    // steps/s per second
const float BASE_ACCEL = 400.0;    // gentler: the base carries the whole shell

struct Axis {
  int stepPin, dirPin;
  volatile uint32_t phaseInc;
  volatile long stepsSent;
  uint32_t acc;
  bool high;
  float curHz;
  bool dirState;
};

Axis base = {X_STEP, X_DIR, 0, 0, 0, false, 0, false};
Axis wand = {Y_STEP, Y_DIR, 0, 0, 0, false, 0, false};
FspTimer stepTimer;

static inline void tickAxis(Axis &a) {
  uint32_t prev = a.acc;
  a.acc += a.phaseInc;
  if (a.acc < prev) {
    a.high = !a.high;
    digitalWrite(a.stepPin, a.high);
    if (a.high) a.stepsSent++;
  }
}

void stepISR(timer_callback_args_t *) {
  tickAxis(base);
  tickAxis(wand);
}

void setRate(Axis &a, float hz) {
  a.phaseInc = (uint32_t)(2.0 * hz * 4294967296.0 / TICK_HZ);
}

// Ramp one axis toward target (signed steps/s), flipping DIR only at standstill.
void rampAxis(Axis &a, float target, float accel, float dt) {
  float step = accel * dt;
  float prevHz = a.curHz;
  if (a.curHz < target) a.curHz = min(a.curHz + step, target);
  else if (a.curHz > target) a.curHz = max(a.curHz - step, target);
  if ((prevHz > 0 && a.curHz < 0) || (prevHz < 0 && a.curHz > 0)) a.curHz = 0;
  if (a.curHz == 0) setRate(a, 0);
  bool wantDir = (a.curHz != 0) ? (a.curHz < 0) : (target != 0 ? target < 0 : a.dirState);
  if (wantDir != a.dirState && prevHz * a.curHz <= 0) {
    a.dirState = wantDir;
    digitalWrite(a.dirPin, a.dirState ? HIGH : LOW);
  }
  setRate(a, fabs(a.curHz));
}

void applyFan() {
  int pct = constrain(blowerSpeed, 0, 100);
  analogWrite(FAN_PIN, blowerOn ? map(pct, 0, 100, 0, 255) : 0);
}

void onWandSpeedChange()   {}
void onWandReverseChange() {}
void onBaseSpeedChange()   {}
void onBaseReverseChange() {}
void onBlowerOnChange()    { applyFan(); }
void onBlowerSpeedChange() { applyFan(); }

void setup() {
  Serial.begin(115200);
  int outs[] = {X_STEP, X_DIR, Y_STEP, Y_DIR, EN_PIN, FAN_PIN, LED_BUILTIN};
  for (int p : outs) pinMode(p, OUTPUT);
  digitalWrite(EN_PIN, LOW);
  digitalWrite(X_STEP, LOW); digitalWrite(X_DIR, LOW);
  digitalWrite(Y_STEP, LOW); digitalWrite(Y_DIR, LOW);
  applyFan();

  uint8_t type;
  int8_t ch = FspTimer::get_available_timer(type);
  if (ch < 0) ch = FspTimer::get_available_timer(type, true);
  stepTimer.begin(TIMER_MODE_PERIODIC, type, ch, TICK_HZ, 0.0f, stepISR);
  stepTimer.setup_overflow_irq();
  stepTimer.open();
  stepTimer.start();

  initProperties();
  ArduinoCloud.begin(ArduinoIoTPreferredConnection);
}

void loop() {
  ArduinoCloud.update();

  static unsigned long lastRamp = 0;
  unsigned long now = millis();
  if (now - lastRamp >= 5) {
    float dt = (now - lastRamp) / 1000.0;
    lastRamp = now;

    float wT = constrain(wandSpeed, 0, 120) * STEPS_PER_REV / 60.0;
    if (wandReverse) wT = -wT;
    rampAxis(wand, wT, WAND_ACCEL, dt);

    float bT = constrain(baseSpeed, 0, 120) * STEPS_PER_REV / 60.0;
    if (baseReverse) bT = -bT;
    rampAxis(base, bT, BASE_ACCEL, dt);

    bool moving = fabs(wand.curHz) > 1 || fabs(base.curHz) > 1;
    digitalWrite(LED_BUILTIN, moving ? HIGH : LOW);
  }

  static unsigned long lastStatus = 0;
  if (now - lastStatus > 2000) {
    lastStatus = now;
    String s = String("wand ") + String(fabs(wand.curHz) * 60.0 / STEPS_PER_REV, 1) + " rpm" + (wandReverse ? " rev" : "")
             + " | base " + String(fabs(base.curHz) * 60.0 / STEPS_PER_REV, 1) + " rpm" + (baseReverse ? " rev" : "")
             + " | blower " + (blowerOn ? "on " : "off ") + String(constrain(blowerSpeed, 0, 100)) + "%";
    if (s != wandStatus) wandStatus = s;
  }
}
