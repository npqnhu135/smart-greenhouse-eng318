#pragma once
#define WIFI_STA 1
#define WL_CONNECTED 3
struct WiFiC{ void mode(int); void begin(const char*,const char*); int status(); bool disconnect(); int RSSI(); }; extern WiFiC WiFi;
struct WiFiClient{};
