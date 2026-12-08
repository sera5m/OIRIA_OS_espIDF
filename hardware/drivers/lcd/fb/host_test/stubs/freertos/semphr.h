#pragma once
/* Single-threaded host stub of a binary semaphore. */
#include "FreeRTOS.h"
typedef struct { int count; } StaticSemaphore_t;
typedef StaticSemaphore_t* SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t* b) { b->count = 0; return b; }
static inline int xSemaphoreGive(SemaphoreHandle_t s) { if (s->count) return pdFALSE; s->count = 1; return pdTRUE; }
static inline int xSemaphoreTake(SemaphoreHandle_t s, TickType_t t) { (void)t; if (!s->count) return pdFALSE; s->count = 0; return pdTRUE; }
