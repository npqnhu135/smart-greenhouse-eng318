#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <functional>
#define HIGH 1
#define LOW 0
#define INPUT_PULLUP 5
#define OUTPUT 3
#define FALLING 2
#define IRAM_ATTR
typedef uint8_t byte;
unsigned long millis(); unsigned long micros(); void delay(unsigned long);
void pinMode(int,int); void digitalWrite(int,int); int digitalRead(int);
uint16_t analogRead(int); void analogReadResolution(int); uint32_t analogReadMilliVolts(int);
int digitalPinToInterrupt(int); void attachInterrupt(int, void(*)(), int);
template<class T,class L,class H> T constrain(T x,L l,H h){return x<l?l:(x>h?h:x);}
struct SerialC{ int available(); int read(); void begin(int); void println(const char*); int printf(const char*,...) __attribute__((format(printf,2,3)));} ;
extern SerialC Serial;
struct EspC{ uint32_t getFreeHeap(); void restart(); }; extern EspC ESP;
