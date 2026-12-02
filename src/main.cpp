#include <Arduino.h>

SemaphoreHandle_t estopSemaphore = NULL;
QueueHandle_t telemetryQueue = NULL;
bool emergencyLocked = false;

const uint8_t TEMP_PIN = 34;
const uint8_t FAN_PIN = 18;
const uint8_t ESTOP_PIN = 4;

void IRAM_ATTR emergencyStopISR() {
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  xSemaphoreGiveFromISR(estopSemaphore, &xHigherPriorityTaskWoken);
  portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

struct TelemetryPacket {
  uint16_t adcValue;
  uint16_t temperatureDeciC;
  uint8_t dutyPercent;
};

void ControlTask(void *pvParameters) {
  for (;;) {
    if (xSemaphoreTake(estopSemaphore, pdMS_TO_TICKS(20)) == pdTRUE) {
      emergencyLocked = true;
    }
    if (emergencyLocked) {
      analogWrite(FAN_PIN, 0);
    } else {
      const uint16_t adcValue = analogRead(TEMP_PIN);
      const uint16_t temperatureDeciC = adcValue / 4095.0f * 1000;
      uint8_t dutyPercent = 0;

      if (adcValue <= 1023) {
        dutyPercent = 0;
        analogWrite(FAN_PIN, 0);
      } else if (adcValue <= 2047) {
        dutyPercent = 50;
        analogWrite(FAN_PIN, 127);
      } else {
        dutyPercent = 100;
        analogWrite(FAN_PIN, 255);
      }

      const TelemetryPacket packet = {adcValue, temperatureDeciC, dutyPercent};
      xQueueSend(telemetryQueue, &packet, 0);
    }
  }
}

void TelemetryTask(void *pvParameters) {
  TelemetryPacket packet;
  for (;;) {
    if (xQueueReceive(telemetryQueue, &packet, portMAX_DELAY) == pdTRUE) {
      Serial.print("ADC: ");
      Serial.print(packet.adcValue);
      Serial.print(" | Temp: ");
      Serial.print(packet.temperatureDeciC / 10.0f, 1);
      Serial.print(" C | Fan PWM: ");
      Serial.print(packet.dutyPercent);
      Serial.println("%");
    }
  }
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);

  pinMode(FAN_PIN, OUTPUT);
  pinMode(ESTOP_PIN, INPUT_PULLUP);

  estopSemaphore = xSemaphoreCreateBinary();
  telemetryQueue = xQueueCreate(5, sizeof(TelemetryPacket));

  attachInterrupt(digitalPinToInterrupt(ESTOP_PIN), emergencyStopISR, FALLING);

  xTaskCreate(ControlTask, "Control", 4096, NULL, 2, NULL);
  xTaskCreate(TelemetryTask, "Telemetry", 4096, NULL, 1, NULL);
}

void loop() {
  vTaskDelete(NULL);
}