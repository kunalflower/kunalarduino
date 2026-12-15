# kunalarduino

All of Kunal's Arduino sketches, one folder per project:

    bubble-vase/BubbleVase_Base/   base Nano ESP32 ("Spin"): 3 radars -> people + hug

Each sketch folder has a `board.txt` (its FQBN) and optionally `libraries.txt` (extra libraries, one per line).
`arduino_secrets.h` is never committed; the upload workflow writes it from GitHub secrets.

## Uploading (over Wi-Fi, no USB, no Mac)
Actions -> "Upload sketch" -> Run workflow, with `sketch` = folder and `device` = board short name.
The Arduino connector's upload command starts the same workflow from any chat.

## Secrets (Settings -> Secrets and variables -> Actions)
| Secret | What |
|---|---|
| ARDUINO_CLIENT_ID / ARDUINO_CLIENT_SECRET | Arduino Cloud API key (cloud.arduino.cc -> API keys) |
| WIFI_SSID / WIFI_PASS | Wi-Fi the boards join |
| DEVICE_ID_<NAME> | the board's device ID, e.g. DEVICE_ID_SPIN |
| DEVICE_KEY_<NAME> | the board's secret key, e.g. DEVICE_KEY_SPIN |

Board short names so far: SPIN (base Nano ESP32).
