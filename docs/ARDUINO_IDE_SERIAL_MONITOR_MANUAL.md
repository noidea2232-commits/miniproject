# TAPORAA BIOMETRIC TRANSIT SYSTEM
## Arduino IDE & Serial Monitor Operator Manual
**Quick Reference for Live Demonstration, Hardware Testing & Turnstile Operation**

---

### 1. Connecting the ESP32 in Arduino IDE

1. Plug your **ESP32 Dev Module** into your computer using a Micro-USB data cable.
2. Open **Arduino IDE**.
3. Go to **Tools -> Board -> ESP32 Arduino** and select **ESP32 Dev Module**.
4. Go to **Tools -> Port** and select your active COM port (e.g., `COM3` or `COM4`).
5. Open the sketch:
   `firmware/sketch_oct6a/sketch_oct6a.ino`
6. Click the **Upload** button ($\rightarrow$).
7. Once upload is complete (*Leaving... Hard resetting via RTS pin...*), open:
   **Tools -> Serial Monitor** (or press `Ctrl + Shift + M`).
8. In the bottom-right corner of the Serial Monitor:
   - Set Baud Rate to: **`115200 baud`** *(Crucial: any other speed shows gibberish)*.
   - Set Line Ending to: **`Both NL & CR`** or **`Newline`**.

---

### 2. Interactive Serial Monitor Commands

You can type any of the following commands into the top input bar of the Serial Monitor and hit **Enter**:

| Command | Action | When to Use |
|---|---|---|
| **`LIST`** | Displays every occupied slot in the optical sensor flash memory (e.g. `[OCCUPIED SLOTS]: #1, #2`). | Use to verify which fingerprints are currently stored inside the sensor. |
| **`EMPTY`**<br>*(or `CLEAR` or `WIPE`)* | **Wipes ALL fingerprints** from the AS608 flash memory chip in 1 second. | Use to completely erase old test data and start fresh from 0 templates. |
| **`DELETE <slot>`**<br>*(e.g. `DELETE 10`)* | Erases one specific fingerprint template from sensor flash. | Use to remove a single commuter or test finger. |
| **`ENROLL <slot>`**<br>*(e.g. `ENROLL 1`)* | Starts guided dual-tap enrollment for slot #1. Saves to sensor flash **AND automatically registers on the website** with ₹250 initial balance. | Use to add a new commuter to both the hardware sensor and the website. |
| **`STATION <id>`**<br>*(e.g. `STATION 2`)* | **Switches active gate terminal station** on the fly (1: Majestic, 2: Indiranagar, 3: MG Road, etc.). | Use during desktop testing to simulate boarding at Majestic and exiting at Indiranagar! |
| **`STATIONS`** | Lists all 8 metro network stations with IDs and line zones. | To view available station numbers. |
| **`HELP`** | Prints the command reference menu and current target server URL. | Anytime you want to review commands. |

---

### 3. Step-by-Step Hardware Demonstration

#### Step A: Clear Any Old Test Fingerprints
1. In Serial Monitor, type:
   ```text
   EMPTY
   ```
   and press Enter.
2. The sensor responds:
   > `[SUCCESS] AS608 sensor database has been COMPLETELY WIPED! 0 templates remaining.`
3. Type `LIST` $\rightarrow$ Sensor confirms: `None (Sensor is completely empty)`.

---

#### Step B: Enroll a New Commuter (e.g. Commuter #1)
1. In Serial Monitor, type:
   ```text
   ENROLL 1
   ```
   and press Enter.
2. The optical sensor glows green. Serial Monitor displays:
   > `[ENROLL] Step 1: Place passenger finger firmly on the optical sensor...`
   - Place your index finger flat and firmly on the glass prism.
3. Serial Monitor displays:
   > `[ENROLL] Step 2: Remove finger, then place the SAME finger again...`
   - Lift your finger for 1 second, then place the same finger back on the prism.
4. Serial Monitor displays:
   > `[SUCCESS] FINGERPRINT COMMITTED INTO AS608 FLASH SLOT #1`  
   > `[WEBSITE SYNC SUCCESS] Commuter #1 is now ACTIVE on the website with Rs. 250 balance!`
5. Open your live website: [https://taporaa-transit.onrender.com/admin](https://taporaa-transit.onrender.com/admin)  
   *(Passcode: `123123`)*  
   - **Commuter #1** appears in the Registered Passengers table with **₹250.00** active balance!

---

#### Step C: Station Entry (Check-In)
1. Touch your enrolled finger to the sensor.
2. The buzzer plays a **double-chirp confirmation chime (1200 Hz)**.
3. The Serial Monitor displays:
   ```text
   ╔══════════════════════════════════════╗
   ║  PASSENGER: Commuter #1              ║
   ║  BALANCE  : Rs. 250                  ║
   ║  ACTION   : CHECK-IN                 ║
   ║  Proceeding in 3 seconds...          ║
   ╚══════════════════════════════════════╝
   ```
4. After 3 seconds:
   - The buzzer plays the **pleasant rising authorization chime (880 Hz -> 1760 Hz)**.
   - Gate command is issued: `OPEN`. The motorized barrier opens!
   - Serial Monitor prints: `[GATE] Commuter #1 — ACCESS APPROVED. Opening turnstile.`
5. Look at your live website at [https://taporaa-transit.onrender.com/admin](https://taporaa-transit.onrender.com/admin):
   - The **Active Commuters** counter increments to **1**.
   - The **Live Journeys** table displays the active journey in real time!
   - On the passenger portal ([https://taporaa-transit.onrender.com/passenger](https://taporaa-transit.onrender.com/passenger)), selecting Commuter #1 shows the live active journey banner!

---

#### Step D: Station Exit (Check-Out & Fare Deduction)

You can check out using **Method 1 (Hardware Sensor)** or **Method 2 (Web Dashboard)**:

##### Method 1: Using the Hardware Fingerprint Sensor
1. *(Optional Desktop Testing Tip)*: If you want to simulate traveling to a different station, type:
   ```text
   STATION 2
   ```
   in the Serial Monitor and press Enter. The gate switches to **Indiranagar (#2)**.
2. Touch the same enrolled finger to the optical sensor.
3. The system automatically detects the active journey and switches to **CHECK-OUT**!
4. The Serial Monitor displays the real-time boarding, destination, and fare preview:
   ```text
   ╔══════════════════════════════════════════════════════╗
   ║  PASSENGER     : Commuter #1
   ║  ACTION        : CHECK-OUT
   ║  BOARDED AT    : Majestic (Central Interchange)
   ║  EXIT TERMINAL : Indiranagar (Zone 2) (#2)
   ║  WALLET BALANCE: Rs. 250.00
   ║  Turnstile proceeding in 3 seconds...                ║
   ╚══════════════════════════════════════════════════════╝
   ```
5. After 3 seconds:
   - Trip fare (₹15.00) is deducted from the wallet.
   - The Serial Monitor prints the completion summary:
     ```text
     ╔══════════════════════════════════════════════════════╗
     ║  ✓ CHECK-OUT COMPLETED & TURNSTILE UNLOCKED!         ║
     ║  Fare Deducted : Rs. 15.00
     ║  New Balance   : Rs. 235.00
     ╚══════════════════════════════════════════════════════╝
     ```
   - The buzzer plays the pleasant authorization chime.
   - The turnstile barrier opens (`gate_command: OPEN`).
   - On the live website ([https://taporaa-transit.onrender.com/admin](https://taporaa-transit.onrender.com/admin)), the journey moves to **COMPLETED** and the commuter's balance shows **₹235.00**!

---

##### Method 2: 1-Click Check Out from the Station Operation Center (Web Dashboard)
1. Open the Admin Dashboard: [https://taporaa-transit.onrender.com/admin](https://taporaa-transit.onrender.com/admin) *(Passcode: `123123`)*.
2. Navigate to **Journeys & Turnstiles**.
3. For any active commuter with status `IN_PROGRESS`, click the cyan **Check Out** button in the **Turnstile Action** column.
4. A modal appears:
   - Select your Destination Station (e.g. Indiranagar, MG Road).
   - View the calculated fare and estimated balance.
   - Click **Authorize Exit & Deduct Fare**!
5. The journey is immediately completed and the wallet ledger is updated!

---

#### Step E: Unauthorized Intrusion Alert
1. Place an **unregistered finger** (a finger you did not enroll) on the sensor.
2. The AS608 sensor fails to match.
3. The buzzer immediately sounds **5 fast sharp alarm beeps (2000 Hz)**.
4. The turnstile stays firmly locked (`gate_command: REJECT`).
5. Serial Monitor prints:
   > `[AS608] *** SECURITY ALERT: Unknown fingerprint! No match in AS608 memory. ***`
6. A security alert is immediately sent to the Station Operation Center web dashboard!

---

### 4. Switching Between Live Render and Local Testing

Inside `firmware/sketch_oct6a/firmware_config.h`, you can switch server targets anytime:

```cpp
// OPTION A (Live Cloud - Active Render Deployment):
#define API_BASE_URL "https://taporaa-transit.onrender.com"

// OPTION B (Local Testing on your home Wi-Fi):
// #define API_BASE_URL "http://10.150.1.14:3000"
```

---

### 5. Quick Troubleshooting

| Issue | Cause | Solution |
|---|---|---|
| Serial Monitor displays strange characters or `???` | Incorrect baud rate | Set bottom-right dropdown to **`115200 baud`**. |
| `[AS608] ERROR: Could not communicate with AS608 sensor!` | Loose UART wires | Verify: AS608 Yellow (TX) $\rightarrow$ ESP32 GPIO 16 (RX2), White (RX) $\rightarrow$ ESP32 GPIO 17 (TX2), Red $\rightarrow$ VIN (5V), Black $\rightarrow$ GND. |
| `[WiFi] Connection timeout` | Incorrect Wi-Fi SSID / password | Check `WIFI_SSID` and `WIFI_PASS` in `firmware_config.h`. Note: ESP32 requires 2.4 GHz Wi-Fi. |
| Sensor recognized old finger that is not in database | Template was still stored in AS608 onboard chip | Type `EMPTY` in Serial Monitor to wipe sensor flash completely. |
