// Thing "Bubble Vase Wand" on device "Wand R4" (UNO R4 WiFi + gShield).
// v3 adds baseSpeed (float) and baseReverse (bool). Add both to the Thing in Arduino Cloud first.
#include <ArduinoIoTCloud.h>
#include <Arduino_ConnectionHandler.h>
#include "arduino_secrets.h"

const char DEVICE_LOGIN_NAME[] = "7e190c80-799d-4de1-8012-f7cefe02f9b6";
const char SSID[]       = SECRET_SSID;
const char PASS[]       = SECRET_OPTIONAL_PASS;
const char DEVICE_KEY[] = SECRET_DEVICE_KEY;

void onWandSpeedChange();
void onWandReverseChange();
void onBaseSpeedChange();
void onBaseReverseChange();
void onBlowerOnChange();
void onBlowerSpeedChange();

float  wandSpeed   = 38;    // wand motor rpm (0 = stop)
bool   wandReverse = false;
float  baseSpeed   = 0;     // base motor rpm (0 = stop); starts stopped
bool   baseReverse = false;
bool   blowerOn    = true;
int    blowerSpeed = 70;    // 0-100 %
String wandStatus;

void initProperties() {
  ArduinoCloud.setBoardId(DEVICE_LOGIN_NAME);
  ArduinoCloud.setSecretDeviceKey(DEVICE_KEY);
  ArduinoCloud.addProperty(wandSpeed,   READWRITE, ON_CHANGE, onWandSpeedChange);
  ArduinoCloud.addProperty(wandReverse, READWRITE, ON_CHANGE, onWandReverseChange);
  ArduinoCloud.addProperty(baseSpeed,   READWRITE, ON_CHANGE, onBaseSpeedChange);
  ArduinoCloud.addProperty(baseReverse, READWRITE, ON_CHANGE, onBaseReverseChange);
  ArduinoCloud.addProperty(blowerOn,    READWRITE, ON_CHANGE, onBlowerOnChange);
  ArduinoCloud.addProperty(blowerSpeed, READWRITE, ON_CHANGE, onBlowerSpeedChange);
  ArduinoCloud.addProperty(wandStatus,  READ,      ON_CHANGE, NULL);
}

WiFiConnectionHandler ArduinoIoTPreferredConnection(SSID, PASS);
