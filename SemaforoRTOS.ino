// ============================================================================
// PRACTICA ALTERNATIVA: SEMAFORO INTELIGENTE + CRUCE PEATONAL (FREERTOS)
// Plataforma : ESP32 DevKitC v4 (Arduino-ESP32 / Wokwi)
//
// Estructura modular ligera (4 archivos de codigo):
//   - SemaforoRTOS.ino   : inicializacion de pines y creacion de tareas
//   - ConfigSemaforo.h   : pines seguros ESP32, prioridades, pilas y tipos
//   - TareasSemaforo.h   : handles, configuraciones y prototipos de tareas
//   - TareasSemaforo.cpp : logica de tareas, spinlock portMUX_TYPE y supervisor
// ============================================================================

#include "ConfigSemaforo.h"
#include "TareasSemaforo.h"

void setup() {
  Serial.begin(115200);
  delay(800);

  // Configurar GPIOs seguros antes de iniciar las tareas
  pinMode(PIN_ROJO,     OUTPUT);
  pinMode(PIN_AMARILLO, OUTPUT);
  pinMode(PIN_VERDE,    OUTPUT);
  pinMode(PIN_PEATON,   OUTPUT);

  digitalWrite(PIN_ROJO,     LOW);
  digitalWrite(PIN_AMARILLO, LOW);
  digitalWrite(PIN_VERDE,    LOW);
  digitalWrite(PIN_PEATON,   LOW);

  Serial.println();
  Serial.println("===========================================================================");
  Serial.println("   SEMAFORO INTELIGENTE + CRUCE PEATONAL CON FREERTOS (ESP32)");
  Serial.println("===========================================================================");

  // 1) Dos instancias de la MISMA funcion (TareaCarril) con distinto pvParameters,
  //    fijadas al Core 1 con xTaskCreatePinnedToCore().
  BaseType_t resVeh = xTaskCreatePinnedToCore(
    TareaCarril,            // pvTaskCode (funcion reutilizada)
    "SemVehicular",         // pcName
    PILA_CARRIL,            // usStackDepth (2048 B)
    (void *)&cfgVehicular,  // pvParameters (struct estatico)
    PRIO_VEHICULAR,         // uxPriority (2, sube a 3 en Hora Pico)
    &hVehicular,            // pxCreatedTask (handle guardado)
    1                       // Core 1
  );

  BaseType_t resPeat = xTaskCreatePinnedToCore(
    TareaCarril,
    "SemPeatonal",
    PILA_CARRIL,
    (void *)&cfgPeatonal,
    PRIO_PEATONAL,          // uxPriority (1)
    &hPeatonal,
    1
  );

  // 2) Tarea temporal de diagnostico de LEDs: handle NULL porque se autoelimina.
  BaseType_t resPrueba = xTaskCreatePinnedToCore(
    TareaPruebaLuces,
    "PruebaLuces",
    PILA_PRUEBA_LUZ,
    NULL,
    PRIO_PRUEBA_LUZ,        // uxPriority (3)
    NULL,                   // Sin handle: se borra con vTaskDelete(NULL)
    1
  );

  // 3) Tarea Supervisor con xTaskCreate() (core libre) y pila mayor (4096 B).
  BaseType_t resSup = xTaskCreate(
    TareaSupervisor,
    "Supervisor",
    PILA_SUPERVISOR,
    NULL,
    PRIO_SUPERVISOR,
    &hSupervisor
  );

  Serial.printf("  - SemVehicular : %s\n", (resVeh    == pdPASS) ? "OK (pdPASS)" : "ERROR");
  Serial.printf("  - SemPeatonal  : %s\n", (resPeat   == pdPASS) ? "OK (pdPASS)" : "ERROR");
  Serial.printf("  - PruebaLuces  : %s (tarea temporal)\n",
                (resPrueba == pdPASS) ? "OK (pdPASS)" : "ERROR");
  Serial.printf("  - Supervisor   : %s\n\n", (resSup    == pdPASS) ? "OK (pdPASS)" : "ERROR");

  // Liberamos el arranque ordenado de TareaPruebaLuces
  inicioPruebaLuces = true;
}

void loop() {
  // En ESP32 loop() corre en loopTask (Core 1, prio 1); la liberamos limpiamente.
  vTaskDelete(NULL);
}
