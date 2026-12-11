#include <esp_sleep.h>
#include "SleepManage.h"

void enterLightSleep(uint64_t durationMicroseconds) {
  esp_sleep_enable_timer_wakeup(durationMicroseconds);
  esp_light_sleep_start();
}