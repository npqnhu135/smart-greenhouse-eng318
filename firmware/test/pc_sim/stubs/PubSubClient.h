#pragma once
#include "WiFi.h"
#include <stdint.h>
typedef uint8_t byte;
struct PubSubClient{ PubSubClient(WiFiClient&); void setServer(const char*,uint16_t); void setCallback(void(*)(char*,byte*,unsigned int));
 bool setBufferSize(uint16_t); void setSocketTimeout(uint16_t); bool connect(const char*,const char*,const char*,const char*,uint8_t,bool,const char*);
 bool publish(const char*,const char*); bool publish(const char*,const char*,bool); bool subscribe(const char*); bool connected(); bool loop(); int state(); };
