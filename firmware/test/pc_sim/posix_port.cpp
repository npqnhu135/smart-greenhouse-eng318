// =====================================================================
//  Runs the real firmware tasks on a PC: a tiny FreeRTOS + Arduino shim on
//  POSIX threads. No I2C devices and no Wi-Fi here, so the build uses the
//  simulated sensors and prints telemetry to the terminal.
//  Type a command + Enter to send it, like the dashboard would:
//    sim_dry  sim_hot  sim_humid  sim_fault  sim_reset  manual  pump_on  fan_on  auto
// =====================================================================
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <esp_timer.h>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
#include <map>
#include <cstdlib>
#include <iostream>
#include <string>
#include "../../src/app/app.h"
#include "../../src/app/timing.h"
using namespace std::chrono;
static auto t0 = steady_clock::now();
unsigned long millis(){ return duration_cast<milliseconds>(steady_clock::now()-t0).count(); }
unsigned long micros(){ return duration_cast<microseconds>(steady_clock::now()-t0).count(); }
void delay(unsigned long ms){ std::this_thread::sleep_for(milliseconds(ms)); }
void pinMode(int,int){} void digitalWrite(int,int){} int digitalRead(int){return 1;}
SerialC Serial; EspC ESP;
static std::mutex outMtx;
void SerialC::begin(int){} int SerialC::available(){return 0;} int SerialC::read(){return -1;} void SerialC::println(const char*s){ std::lock_guard<std::mutex> l(outMtx); puts(s); fflush(stdout);}
int SerialC::printf(const char*f,...){ std::lock_guard<std::mutex> l(outMtx); va_list a; va_start(a,f); int n=vprintf(f,a); va_end(a); fflush(stdout); return n;}
uint32_t EspC::getFreeHeap(){return 200000;} void EspC::restart(){ puts("RESTART"); exit(3);}
void analogReadResolution(int){} uint32_t analogReadMilliVolts(int){return 1900;}
// ---- I2C on the PC: an emulated OhStem/Seeed 4-channel relay answers at 0x11, nothing else ----
// It decodes the same bytes the real module gets ({0x10, mask}, {0x13} -> firmware), so the
// relay driver and the actuator layer run their real code paths in the PC build.
static uint8_t pcAddr = 0, pcBuf[8], pcLen = 0, pcRelayMask = 0, pcRelayCmd = 0;
static const uint8_t PC_RELAY_ADDR = 0x11;
TwoWire Wire; bool TwoWire::begin(int,int,uint32_t){return true;}
void TwoWire::beginTransmission(uint8_t a){ pcAddr = a; pcLen = 0; }
size_t TwoWire::write(const uint8_t* d,size_t n){ for(size_t i=0;i<n && pcLen<sizeof pcBuf;i++) pcBuf[pcLen++]=d[i]; return n; }
uint8_t TwoWire::endTransmission(bool){
  if (pcAddr != PC_RELAY_ADDR) return 2;                       // NACK: no device at this address
  if (pcLen >= 1) pcRelayCmd = pcBuf[0];
  if (pcLen == 2 && pcBuf[0] == 0x10 && pcBuf[1] != pcRelayMask) {
    pcRelayMask = pcBuf[1];
    printf("[pc-relay 0x11] CH1=%d CH2=%d CH3(fan)=%d CH4(pump)=%d\n", pcRelayMask & 1, (pcRelayMask >> 1) & 1,
           (pcRelayMask >> 2) & 1, (pcRelayMask >> 3) & 1);
  }
  return 0;
}
uint8_t TwoWire::requestFrom(uint8_t a,uint8_t n){ pcAddr = a; return (a == PC_RELAY_ADDR && pcRelayCmd == 0x13 && n == 1) ? 1 : 0; }
int TwoWire::read(){ return pcAddr == PC_RELAY_ADDR ? 0x01 : 0; }                 // firmware version 1
WiFiC WiFi; void WiFiC::mode(int){} void WiFiC::begin(const char*,const char*){} int WiFiC::status(){return 0;} bool WiFiC::disconnect(){return true;} int WiFiC::RSSI(){return 0;}
PubSubClient::PubSubClient(WiFiClient&){} void PubSubClient::setServer(const char*,uint16_t){} void PubSubClient::setCallback(void(*)(char*,byte*,unsigned int)){}
bool PubSubClient::setBufferSize(uint16_t){return true;} bool PubSubClient::connect(const char*,const char*,const char*,const char*,uint8_t,bool,const char*){return false;}
bool PubSubClient::publish(const char*,const char*){return false;} bool PubSubClient::subscribe(const char*){return false;} bool PubSubClient::connected(){return false;} bool PubSubClient::loop(){return false;}
// queues
struct Q{ std::mutex m; std::condition_variable cv; std::deque<std::vector<char>> d; size_t len, sz; };
QueueHandle_t xQueueCreate(UBaseType_t l,UBaseType_t s){ auto q=new Q; q->len=l; q->sz=s; return q;}
static bool waitFor(std::unique_lock<std::mutex>& lk, std::condition_variable& cv, TickType_t t, std::function<bool()> p){
  if(t==portMAX_DELAY){ cv.wait(lk,p); return true;} return cv.wait_for(lk, milliseconds(t), p);}
BaseType_t xQueueSend(QueueHandle_t h,const void*v,TickType_t){ Q*q=(Q*)h; std::lock_guard<std::mutex> l(q->m); if(q->d.size()>=q->len) return 0; q->d.emplace_back((const char*)v,(const char*)v+q->sz); q->cv.notify_all(); return 1;}
BaseType_t xQueueOverwrite(QueueHandle_t h,const void*v){ Q*q=(Q*)h; std::lock_guard<std::mutex> l(q->m); q->d.clear(); q->d.emplace_back((const char*)v,(const char*)v+q->sz); q->cv.notify_all(); return 1;}
BaseType_t xQueueReceive(QueueHandle_t h,void*v,TickType_t t){ Q*q=(Q*)h; std::unique_lock<std::mutex> l(q->m); if(!waitFor(l,q->cv,t,[&]{return !q->d.empty();})) return 0; memcpy(v,q->d.front().data(),q->sz); q->d.pop_front(); return 1;}
// mutexes + binary semaphores (one handle type, like FreeRTOS)
struct Sem{ bool binary; std::timed_mutex m; std::mutex bm; std::condition_variable cv; bool full=false; };
SemaphoreHandle_t xSemaphoreCreateMutex(){ auto s=new Sem; s->binary=false; return s; }
SemaphoreHandle_t xSemaphoreCreateBinary(){ auto s=new Sem; s->binary=true; return s; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t h,TickType_t t){ Sem*s=(Sem*)h;
  if(!s->binary){ if(t==portMAX_DELAY){s->m.lock();return 1;} return s->m.try_lock_for(milliseconds(t)); }
  std::unique_lock<std::mutex> l(s->bm); if(!waitFor(l,s->cv,t,[&]{return s->full;})) return 0; s->full=false; return 1; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t h){ Sem*s=(Sem*)h;
  if(!s->binary){ s->m.unlock(); return 1; }
  std::lock_guard<std::mutex> l(s->bm); if(s->full) return 0; s->full=true; s->cv.notify_all(); return 1; }
BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t h,BaseType_t*){ return xSemaphoreGive(h); }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(){ return new std::recursive_timed_mutex; }
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t h,TickType_t t){ return ((std::recursive_timed_mutex*)h)->try_lock_for(milliseconds(t));}
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t h){ ((std::recursive_timed_mutex*)h)->unlock(); return 1;}
// esp_timer: a thread that calls the callback every period
esp_err_t esp_timer_create(const esp_timer_create_args_t* a, esp_timer_handle_t* h){ *h=new esp_timer_create_args_t(*a); return ESP_OK; }
esp_err_t esp_timer_start_periodic(esp_timer_handle_t h, uint64_t us){ auto a=(esp_timer_create_args_t*)h;
  std::thread([=]{ auto next=steady_clock::now(); for(;;){ next+=microseconds(us); std::this_thread::sleep_until(next); a->callback(a->arg);} }).detach(); return ESP_OK; }
// tasks
struct T{ std::mutex m; std::condition_variable cv; uint32_t notes=0; };
static thread_local T* self=nullptr;
static thread_local int selfCore=0;
BaseType_t xPortGetCoreID(){ return selfCore; }
BaseType_t xTaskCreatePinnedToCore(void(*f)(void*),const char*,uint32_t,void*p,UBaseType_t,TaskHandle_t*h,BaseType_t core){ T*t=new T; if(h)*h=t; int c=(core==tskNO_AFFINITY)?0:(int)core; std::thread([=]{ self=t; selfCore=c; f(p);}).detach(); return 1;}
BaseType_t xTaskCreate(void(*f)(void*),const char*n,uint32_t st,void*p,UBaseType_t pr,TaskHandle_t*h){ return xTaskCreatePinnedToCore(f,n,st,p,pr,h,tskNO_AFFINITY); }
void vTaskDelete(TaskHandle_t){ for(;;) std::this_thread::sleep_for(hours(1)); }
void vTaskDelay(TickType_t t){ delay(t);} TickType_t xTaskGetTickCount(){ return millis(); }
void vTaskDelayUntil(TickType_t* prev,TickType_t inc){ *prev+=inc; long w=(long)*prev-(long)millis(); if(w>0) delay(w);}
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t){ return 1000; }
void xTaskNotifyGive(TaskHandle_t h){ T*t=(T*)h; std::lock_guard<std::mutex> l(t->m); t->notes++; t->cv.notify_all();}
uint32_t ulTaskNotifyTake(BaseType_t clr,TickType_t to){ T*t=self; std::unique_lock<std::mutex> l(t->m); waitFor(l,t->cv,to,[&]{return t->notes>0;}); uint32_t n=t->notes; if(clr) t->notes=0; else if(n) t->notes--; return n;}
void setup(); void loop();
int main(int argc,char**argv){
  int secs = argc > 1 ? atoi(argv[1]) : 0;          // 0 = run until Ctrl+C / end of input
  setup();
  std::thread([]{ std::string line; while (std::getline(std::cin, line)) {
    Command c = parseCommand(line.c_str());
    if (c == Command::NONE) { Serial.printf("? unknown command '%s'\n", line.c_str()); continue; }
    if (c < Command::SIM_DRY) timing::commandUs = micros();
    xQueueSend(c >= Command::SIM_DRY ? app::qSimCmd : app::qCommand, &c, 0); } }).detach();
  if (secs) delay(secs * 1000UL); else for (;;) delay(1000);
  return 0; }
