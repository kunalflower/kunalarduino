// thingProperties.h -- links this sketch to the "Bubble Vase Spin" Thing
// in Arduino Cloud (device "Spin": now the ESP32 DevKit in the base).
//
// Each variable below must also exist in the Thing with the SAME name and type.
// The five base* / hug* variables are new for the radar job.
// The old spin* variables in that Thing are left alone; the turntable now
// lives on the Wand R4 (baseSpeed / baseReverse), so this sketch ignores them.

#include <ArduinoIoTCloud.h>
#include <Arduino_ConnectionHandler.h>
#include "arduino_secrets.h"

const char DEVICE_LOGIN_NAME[] = "f31121c2-88c0-4c46-b03e-54ad6928455c";  // "Spin"
const char SSID[]       = SECRET_SSID;
const char PASS[]       = SECRET_OPTIONAL_PASS;
const char DEVICE_KEY[] = SECRET_DEVICE_KEY;

// Read-only: the base tells the Cloud what it sees.
String baseStatus;   // one-line summary, e.g. "base v1 | radars 1 2 3 | people 2 | hug YES"
int    peopleCount;  // people seen by all 3 radars together
int    nearestAngle; // where the closest person stands, 0-359 degrees (CAD angles of the base)
int    nearestDist;  // how far away they are, in cm from the vase centre
bool   hugOn;        // true while two people stand close together

// Read-write: you can tune it from the dashboard without re-uploading.
int    hugGap;       // how close two people must be to count as a hug, in cm (default 50)

void onHugGapChange();

void initProperties() {
  ArduinoCloud.setBoardId(DEVICE_LOGIN_NAME);
  ArduinoCloud.setSecretDeviceKey(DEVICE_KEY);
  ArduinoCloud.addProperty(baseStatus,   READ,      ON_CHANGE, NULL);
  ArduinoCloud.addProperty(peopleCount,  READ,      ON_CHANGE, NULL);
  ArduinoCloud.addProperty(nearestAngle, READ,      ON_CHANGE, NULL);
  ArduinoCloud.addProperty(nearestDist,  READ,      ON_CHANGE, NULL);
  ArduinoCloud.addProperty(hugOn,        READ,      ON_CHANGE, NULL);
  ArduinoCloud.addProperty(hugGap,       READWRITE, ON_CHANGE, onHugGapChange);
}

WiFiConnectionHandler ArduinoIoTPreferredConnection(SSID, PASS);
