#include <Arduino.h>

#include "../common/BuildInfo.h"

void setup() {
    Serial.begin(115200);
    Serial.printf("MSP stopwatch %s (%s)\n", kFirmwareVersion, kGitHash);
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(100));
}
