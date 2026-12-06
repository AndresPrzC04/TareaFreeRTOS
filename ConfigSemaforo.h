#pragma once

#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// ============================================================================
// CONFIGURACION DEL PROYECTO: SEMAFORO INTELIGENTE CON FREERTOS (ESP32)
// Pines seguros en ESP32 DevKitC v4 (evita GPIO 6-11 reservados para Flash SPI)
// ============================================================================

#define PIN_ROJO       25
#define PIN_AMARILLO   26
#define PIN_VERDE      27
#define PIN_PEATON     14

// Prioridades de tareas
#define PRIO_PEATONAL     1
#define PRIO_SUPERVISOR   1
#define PRIO_VEHICULAR    2
#define PRIO_HORA_PICO    3
#define PRIO_PRUEBA_LUZ   3

// Tamanos de pila (en BYTES en Arduino-ESP32)
#define PILA_PRUEBA_LUZ   2048
#define PILA_CARRIL       2048
#define PILA_SUPERVISOR   4096   // Usa Serial.printf -> requiere mas pila

// Periodos de operacion (ms)
#define TIEMPO_VERDE_MS     2500
#define TIEMPO_AMARILLO_MS  1000
#define TIEMPO_ROJO_MS      2500
#define TIEMPO_PEATON_MS    1000
#define PERIODO_REPORTE_MS  2000

enum LuzVehicular : uint8_t {
  LUZ_APAGADA  = 0,
  LUZ_VERDE    = 1,
  LUZ_AMARILLO = 2,
  LUZ_ROJO     = 3
};

enum EstadoPeaton : uint8_t {
  PEATON_ESPERA        = 0,
  PEATON_CRUCE_SEGURO  = 1,
  PEATON_MANTENIMIENTO = 2
};

// Estructura pasada por pvParameters a las 2 instancias de TareaCarril
struct ConfigCarril {
  const char *etiqueta;
  uint8_t     pinVerdeOAsignado;
  uint8_t     pinAmarillo;
  uint8_t     pinRojo;
  uint32_t    periodoMs;
  bool        esVehicular;
};

// Snapshot atomico del sistema para lectura segura entre nucleos
struct EstadoSemaforo {
  LuzVehicular luzVehicular;
  EstadoPeaton estadoPeaton;
  uint32_t     ciclosVehiculares;
  uint32_t     ciclosPeatonales;
  bool         modoHoraPico;
  int          coreVehicular;
  int          corePeatonal;
};
