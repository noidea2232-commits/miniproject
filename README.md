# Taporaa Smart Transit Platform

> Automated Biometric Fare Collection & Turnstile Transit Management System powered by ESP32, AS608 Optical Fingerprint Recognition, Supabase PostgreSQL, Node.js/Express, and Vite React.

[![Live Deployment](https://img.shields.io/badge/Render-Live%20App-brightgreen?logo=render)](https://taporaa-transit.onrender.com)
[![Hardware](https://img.shields.io/badge/Hardware-ESP32%20%2B%20AS608-blue?logo=espressif)](firmware/sketch_oct6a/)
[![Database](https://img.shields.io/badge/Database-Supabase-emerald?logo=supabase)](https://supabase.com)

---

## 🌐 Live Cloud Deployment
- **Web App**: [https://taporaa-transit.onrender.com](https://taporaa-transit.onrender.com)
- **Station Operation Center (Admin)**: [https://taporaa-transit.onrender.com/admin](https://taporaa-transit.onrender.com/admin) *(Passcode: `123123`)*
- **Commuter Passenger Portal**: [https://taporaa-transit.onrender.com/passenger](https://taporaa-transit.onrender.com/passenger)
- **Device Monitor**: [https://taporaa-transit.onrender.com/monitor](https://taporaa-transit.onrender.com/monitor)
- **API Health Check**: [https://taporaa-transit.onrender.com/api/health](https://taporaa-transit.onrender.com/api/health)

---

## 📖 Complete Documentation & Operator Guides

| Document | Description |
|---|---|
| **[Arduino IDE & Serial Monitor Manual](docs/ARDUINO_IDE_SERIAL_MONITOR_MANUAL.md)** | Step-by-step guide for live hardware testing, Serial Monitor commands (`ENROLL`, `LIST`, `DELETE`, `EMPTY`), baud rate settings, and buzzer tones. |
| **[Admin & Deployment Guide](docs/DOCUMENT_A_ADMIN_AND_DEPLOYMENT_GUIDE.md)** | Complete administrator guide for Render deployment, environment configuration, and transit operations. |
| **[Passenger & Commuter Manual](docs/DOCUMENT_B_PASSENGER_USER_MANUAL.md)** | Passenger guide explaining biometric touch ticketing, fare matrix, wallet recharge, and station entry/exit. |
| **[Complete System Specification](docs/TAPORAA_COMPLETE_PROJECT_SPECIFICATION_AND_MANUAL.md)** | Comprehensive technical specification, architecture diagrams, database schema, and API endpoints. |

---

## ⚡ Quick Start: Hardware Setup & Serial Monitor

1. Open `firmware/sketch_oct6a/sketch_oct6a.ino` in **Arduino IDE**.
2. Select Board **ESP32 Dev Module** and your active **COM Port**.
3. Upload the sketch and open **Tools -> Serial Monitor** at **`115200 baud`** with **`Both NL & CR`**.
4. Supported Commands:
   - `LIST`: View all enrolled fingerprint templates stored in AS608 flash.
   - `EMPTY`: Clear all old fingerprint templates from sensor flash memory chip.
   - `ENROLL <slot>`: Enroll a new commuter (e.g. `ENROLL 1`) — automatically registers on sensor flash AND live website with ₹250 wallet balance.
   - `DELETE <slot>`: Erase a single template slot from flash memory.
   - `HELP`: Display command reference menu.

---

## 🚇 Transit Gate Operation

- **Entry (Check-In)**: Commuter places enrolled finger on AS608 optical sensor. Turnstile unlocks (`gate_command: OPEN`), rising authorization chime sounds, and active journey appears live on the Operation Center.
- **Exit (Check-Out)**: Commuter touches sensor again. System calculates zone fare, deducts it atomically from the wallet, opens turnstile, and marks journey completed.
- **Security Interlock**: Unregistered fingers trigger an instant 5-beep acoustic alarm, keep gate locked (`REJECT`), and dispatch an intrusion event to the Station Operation Center.

---

## 🔒 Security Notice
All sensitive database credentials and API keys in this public repository use placeholders and masked environment variables. Real service credentials are configured in local `.env` and Render Cloud Environment Variables.
