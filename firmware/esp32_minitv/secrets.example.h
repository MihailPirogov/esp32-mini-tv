#pragma once
// Copy this file to secrets.h and fill in your values. secrets.h is git-ignored.
// Wi-Fi can also be added later in the captive portal (AP "MiniTV-Setup") or at http://minitv.local
#define SECRET_WIFI_SSID "your-ssid"
#define SECRET_WIFI_PASS "your-wifi-password"
#define SECRET_AP_PASS   "change-me-8+chars"   // password of the setup access point, min 8 chars
// Relay stream in your local network (no key needed for private IPs)
#define SECRET_URL_LAN   "http://RELAY_LAN_HOST:8090/metr.mjpg"
// Relay stream from the Internet (key from the relay's key file)
#define SECRET_URL_EXT   "http://YOUR_SERVER:8090/metr.mjpg?key=YOUR_KEY"
