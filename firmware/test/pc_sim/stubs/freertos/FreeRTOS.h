#pragma once
#include <stdint.h>
typedef int BaseType_t; typedef unsigned int UBaseType_t; typedef uint32_t TickType_t;
typedef void* QueueHandle_t; typedef void* SemaphoreHandle_t; typedef void* TaskHandle_t;
#define pdTRUE 1
#define pdFALSE 0
#define portMAX_DELAY 0xffffffff
#define pdMS_TO_TICKS(x) (x)
#define configASSERT(x)
#define portYIELD_FROM_ISR()
#define tskNO_AFFINITY 0x7FFFFFFF
BaseType_t xPortGetCoreID();
