#pragma once

#include "ConfigSemaforo.h"

// ============================================================================
// DECLARACION DE HANDLES, CONFIGURACIONES Y TAREAS DEL SEMAFORO FREERTOS
// ============================================================================

// Handles de las tareas persistentes (pxCreatedTask)
extern TaskHandle_t hVehicular;
extern TaskHandle_t hPeatonal;
extern TaskHandle_t hSupervisor;

// Banderas de sincronizacion de arranque
extern volatile bool inicioPruebaLuces;
extern volatile bool pruebaLucesLista;

// Configuraciones estaticas (vida global) para pvParameters de TareaCarril
extern const ConfigCarril cfgVehicular;
extern const ConfigCarril cfgPeatonal;

// Prototipos de las funciones de tarea
void TareaPruebaLuces(void *pvParameters);
void TareaCarril(void *pvParameters);
void TareaSupervisor(void *pvParameters);
