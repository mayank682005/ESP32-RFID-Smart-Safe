# ESP32 RFID Smart Safe

A Wi-Fi-connected smart safe built on the ESP32. It unlocks with authorized RFID cards, can be controlled remotely from a live web dashboard, senses whether the door is open or closed with a Hall effect sensor, sounds a buzzer on denied access, and logs every successful entry to a Google Sheet.

## Features

- **RFID access control** – MFRC522 reader checks scanned card UIDs against a whitelist.
- **Web dashboard** – ESP32 hosts a control page (no app needed); open it from any browser on the same network.
- **Real-time updates** – WebSocket connection keeps lock, RFID and LED status in sync across all open clients.
- **Remote unlock** – trigger the lock from the dashboard.
- **RFID enable/disable** – turn the reader on or off from the dashboard.
- **Door sensing** – Hall effect sensor reports whether the safe is locked or unlocked.
- **Intruder alert** – buzzer sounds for 3 seconds on an unauthorized card.
- **Access log** – authorized scans are sent to Google Sheets through a Google Apps Script web app.
- **PWM-dimmable LED** – on/off toggle plus a brightness slider.
- **Dual power** – runs from a battery or a DC adapter (through a buck converter) and automatically prefers the adapter when it is plugged in.

## Hardware

| Component | Purpose |
|---|---|
| ESP32 development board | Main controller, Wi-Fi, web server |
| MFRC522 RFID reader + tags/cards | Authentication |
| Solenoid lock | Locking the safe |
| IRFZ44N N-channel MOSFET | Low-side switch for the solenoid |
| BC548 NPN transistor | Gate driver for the MOSFET |
| Hall effect sensor + magnet | Door open/closed detection |
| Buzzer | Access-denied alarm |
| LED (with resistor) | Indicator / interior light |
| Buck converter module | Steps the supply down to the voltage the electronics need |
| Diode | Power-source switching (battery ↔ DC adapter) |
| Battery + DC barrel jack | Power sources |

### Pin Mapping

| Signal | ESP32 GPIO |
|---|---|
| RFID SS (SDA) | 5 |
| RFID RST | 22 |
| RFID SCK / MOSI / MISO | 18 / 23 / 19 (default SPI pins) |
| Lock control | 4 (active **LOW** = unlock) |
| LED (PWM) | 13 |
| Hall sensor | 15 |
| Buzzer | 12 |

### Lock Driver

The solenoid is switched by an **IRFZ44N MOSFET**, with a **BC548** acting as the gate driver. The ESP32 GPIO cannot drive the solenoid directly, so this stage provides the current and voltage the lock needs. In firmware, the lock pin idles **HIGH** (locked) and is pulled **LOW for 2.5 seconds** to energize the solenoid and release the lock.

### Power

The board can run from either a battery or a DC adapter. A buck converter steps the supply down for the ESP32, RFID reader and other electronics, and a diode arrangement switches over to the adapter whenever it is connected, so the battery is used only when mains power is unavailable.

## Software Requirements

- [Arduino IDE](https://www.arduino.cc/en/software) with the **ESP32 board package v3.x** (the code uses the `ledcAttach()` API introduced in core 3.0)
- Libraries (install via Library Manager):
  - `MFRC522`
  - `WebSockets` by Markus Sattler
- Bundled with the ESP32 core: `WiFi`, `WebServer`, `HTTPClient`, `WiFiClientSecure`, `SPI`

## Setup

### 1. Clone the repo

```bash
git clone https://github.com/<your-username>/<repo-name>.git
```

### 2. Configure Wi-Fi

Edit these lines in the sketch:

```cpp
const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";
```

### 3. Add authorized cards

Upload the sketch once, open the Serial Monitor at **115200 baud**, enable RFID from the dashboard and scan a card. The UID is printed as `Scanned UID: XXXXXXXX`. Add it to the whitelist:

```cpp
const String authorizedTags[] = {"CARD_UID_1", "CARD_UID_2"};
```

UIDs must be uppercase hex with no spaces.

### 4. Set up Google Sheets logging

1. Create a Google Sheet to hold the access log.
2. Open **Extensions → Apps Script** and add a script that reads the `name` query parameter and appends a row with the UID and a timestamp. For example:

   ```javascript
   function doGet(e) {
     var sheet = SpreadsheetApp.getActiveSpreadsheet().getActiveSheet();
     sheet.appendRow([new Date(), e.parameter.name]);
     return ContentService.createTextOutput("OK");
   }
   ```

3. **Deploy → New deployment → Web app**, set access to *Anyone*, and copy the web app URL.
4. Paste it into the sketch, keeping the `?name=` suffix:

   ```cpp
   const String googleScriptURL = "https://script.google.com/macros/s/<DEPLOYMENT_ID>/exec?name=";
   ```

5. Update the "View Access Log" button in the web page section with the link to your own sheet.

### 5. Upload

Select your ESP32 board and port, then upload. Open the Serial Monitor to see the assigned IP address.

## Usage

1. Open `http://<ESP32-IP>/` in a browser on the same network.
2. Use the dashboard:

| Control | Action |
|---|---|
| **Lock/Unlock** | Releases the lock for 2.5 seconds |
| **Toggle RFID** | Enables or disables the card reader |
| **Toggle LED** | Turns the LED fully on or off |
| **Brightness slider** | Dims the LED (0–1023 mapped to 8-bit PWM) |
| **View Access Log** | Opens the Google Sheet |

3. With RFID enabled, scan a card:
   - **Authorized** → lock releases for 2.5 s and the UID is logged to Google Sheets.
   - **Unauthorized** → buzzer sounds for 3 s.

## How It Works

```
 RFID card ──► MFRC522 ──SPI──► ESP32 ──► Lock driver
                                  │  ├──► Buzzer
 Hall sensor ───────────────────► │  ├──► LED (PWM)
                                  │  └──HTTPS──► Google Apps Script ──► Google Sheet
 Browser ◄──HTTP (80) / WebSocket (81)──► ESP32
```

- Port **80** serves the dashboard HTML.
- Port **81** carries WebSocket messages: the browser sends commands (`togglelock`, `togglerfid`, `toggleled`, `#<brightness>`) and the ESP32 broadcasts a status string (`hallStatus:…,rfidStatus:…,ledStatus:…`).

## Security Notes

- **Do not commit real credentials.** Keep your Wi-Fi password, Apps Script URL and authorized UIDs out of public repos (e.g. move them to a `secrets.h` listed in `.gitignore`).
- The dashboard has **no authentication** – anyone on your network can unlock the safe. Add a login or token before relying on it for anything valuable.
- Google Sheets requests use `setInsecure()`, which skips TLS certificate validation. Pin the certificate for production use.
- RFID UIDs can be cloned; treat this as a hobby/learning project, not a high-security lock.

## Known Limitations / Ideas for Improvement

- Lock and buzzer use blocking `delay()` calls, so the dashboard and RFID are unresponsive while they run (use `millis()`-based timing).
- Status is broadcast on every loop iteration; sending only on change would reduce network load.
- Authorized UIDs are hard-coded; store them in NVS/SPIFFS and add/remove cards from the dashboard.
- Add a door-open alarm using the Hall sensor, and push notifications (Telegram/email) on denied access.
- Add HTTPS and authentication to the dashboard.

## Project Structure

```
.
├── safe.ino      # Main sketch (firmware + embedded web page)
└── README.md
```

## License

Released under the [MIT License](LICENSE). *(Add a `LICENSE` file to your repo.)*
