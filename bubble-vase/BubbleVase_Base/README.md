# Bubble Vase base sketch (v1, 2026-12-15)

Board: Nano ESP32 "Spin" in Arduino Cloud (Thing "Bubble Vase Spin"). Pin Numbering: By GPIO number (legacy).
Job: read the 3 LD2450 radars and publish peopleCount, nearestAngle, nearestDist, hugOn, baseStatus; hugGap (cm) is tunable.
Compiled clean on 2026-12-15 (36% flash, 21% RAM) against esp32 core 3.3.4 + ArduinoIoTCloud 2.10.0.

## Wiring it assumes
| Radar | Nano RX (radar TX) | Nano TX (radar RX) | Sits at |
|---|---|---|---|
| 1 | D0 | D1 | 60° |
| 2 | D5 | D6 | 180° |
| 3 | D7 | D8 | 300° |
Change `radarWiring[]` at the top of the .ino if yours differs.

## Before upload
1. Add 6 variables to the "Bubble Vase Spin" Thing: baseStatus (String, read), peopleCount, nearestAngle, nearestDist (Int, read), hugOn (Bool, read), hugGap (Int, read+write).
2. Fill arduino_secrets.h with the Wi-Fi password and Spin's device secret key (copy from the old Spin sketch).

## Test list (in this order)
1. baseStatus shows `radars 123`: all three are talking. A `-` means that radar's TX wire or 5 V is off.
2. Stand in front of one radar at a time: nearestAngle should read about 60, 180, 300. If two swap, swap their angleDeg.
3. Walk left to right past one radar: the angle should rise (counter-clockwise from above). If it falls, set that radar's flipX = true.
4. Two people 1 m apart, then step together: does peopleCount stay 2? If it drops to 1 when you hug, the hug rule needs changing (e.g. "2 people, then 1 person at the spot where they met").
