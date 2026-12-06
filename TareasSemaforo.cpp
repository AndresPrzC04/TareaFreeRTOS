#include "TareasSemaforo.h"
#include <ctype.h>

// ----------------------------------------------------------------------------
// 1. Handles globales y banderas de arranque
// ----------------------------------------------------------------------------
TaskHandle_t hVehicular  = NULL;
TaskHandle_t hPeatonal   = NULL;
TaskHandle_t hSupervisor = NULL;

volatile bool inicioPruebaLuces = false;
volatile bool pruebaLucesLista  = false;

// ----------------------------------------------------------------------------
// 2. Configuraciones estaticas pasadas via pvParameters
// ----------------------------------------------------------------------------
extern const ConfigCarril cfgVehicular = {
  "Carril Vehicular", PIN_VERDE, PIN_AMARILLO, PIN_ROJO, TIEMPO_VERDE_MS, true
};

extern const ConfigCarril cfgPeatonal = {
  "Cruce Peatonal",   PIN_PEATON, 0, 0, TIEMPO_PEATON_MS, false
};

// ----------------------------------------------------------------------------
// 3. Estado compartido encapsulado y spinlock SMP (ESP32)
// ----------------------------------------------------------------------------
static EstadoSemaforo estadoGlobal = {
  LUZ_APAGADA, PEATON_ESPERA, 0, 0, false, -1, -1
};
static portMUX_TYPE muxSemaforo = portMUX_INITIALIZER_UNLOCKED;

static void actualizarLuzVehicular(LuzVehicular luz, int coreId, bool incrementarCiclo) {
  taskENTER_CRITICAL(&muxSemaforo);
  estadoGlobal.luzVehicular = luz;
  estadoGlobal.coreVehicular = coreId;
  if (incrementarCiclo) {
    estadoGlobal.ciclosVehiculares++;
  }
  taskEXIT_CRITICAL(&muxSemaforo);
}

static LuzVehicular leerLuzVehicular() {
  taskENTER_CRITICAL(&muxSemaforo);
  LuzVehicular l = estadoGlobal.luzVehicular;
  taskEXIT_CRITICAL(&muxSemaforo);
  return l;
}

static void actualizarEstadoPeaton(EstadoPeaton st, int coreId, bool incrementarCiclo) {
  taskENTER_CRITICAL(&muxSemaforo);
  estadoGlobal.estadoPeaton = st;
  if (coreId >= 0) {
    estadoGlobal.corePeatonal = coreId;
  }
  if (incrementarCiclo) {
    estadoGlobal.ciclosPeatonales++;
  }
  taskEXIT_CRITICAL(&muxSemaforo);
}

static void establecerHoraPico(bool activo) {
  taskENTER_CRITICAL(&muxSemaforo);
  estadoGlobal.modoHoraPico = activo;
  taskEXIT_CRITICAL(&muxSemaforo);
}

static bool esHoraPico() {
  taskENTER_CRITICAL(&muxSemaforo);
  bool hp = estadoGlobal.modoHoraPico;
  taskEXIT_CRITICAL(&muxSemaforo);
  return hp;
}

static EstadoSemaforo obtenerSnapshot() {
  EstadoSemaforo snap;
  taskENTER_CRITICAL(&muxSemaforo);
  snap = estadoGlobal;
  taskEXIT_CRITICAL(&muxSemaforo);
  return snap;
}

// ----------------------------------------------------------------------------
// 4. Utilidades de formato para Monitor Serie
// ----------------------------------------------------------------------------
static const char *textoLuz(LuzVehicular l) {
  switch (l) {
    case LUZ_VERDE:    return "VERDE";
    case LUZ_AMARILLO: return "AMARILLO";
    case LUZ_ROJO:     return "ROJO";
    default:           return "APAGADA";
  }
}

static const char *textoPeaton(EstadoPeaton p) {
  switch (p) {
    case PEATON_CRUCE_SEGURO:  return "CRUCE SEGURO (LED ON)";
    case PEATON_MANTENIMIENTO: return "MANTENIMIENTO (SUSPENDIDO)";
    default:                   return "ESPERA (LED OFF)";
  }
}

static const char *textoEstadoTarea(eTaskState st) {
  switch (st) {
    case eRunning:   return "Running";
    case eReady:     return "Ready";
    case eBlocked:   return "Blocked";
    case eSuspended: return "Suspended";
    case eDeleted:   return "Deleted";
    default:         return "Otro";
  }
}

static void escribirLucesVehicular(uint8_t pVerde, uint8_t pAmarillo, uint8_t pRojo,
                                   bool v, bool a, bool r) {
  digitalWrite(pVerde,    v ? HIGH : LOW);
  digitalWrite(pAmarillo, a ? HIGH : LOW);
  digitalWrite(pRojo,     r ? HIGH : LOW);
}

// ============================================================================
// TAREA 1 (TEMPORAL): PRUEBA DE LUCES AL ARRANQUE -> vTaskDelete(NULL)
// ============================================================================
void TareaPruebaLuces(void *pvParameters) {
  (void)pvParameters;

  while (!inicioPruebaLuces) {
    vTaskDelay(pdMS_TO_TICKS(20));
  }

  Serial.printf("[PruebaLuces | Core %d | Prio %u] Verificando LEDs del semaforo...\n",
                xPortGetCoreID(), (unsigned int)uxTaskPriorityGet(NULL));

  const uint8_t pines[4]     = { PIN_ROJO, PIN_AMARILLO, PIN_VERDE, PIN_PEATON };
  const char   *etiquetas[4] = { "ROJO (GPIO 25)", "AMARILLO (GPIO 26)",
                                 "VERDE (GPIO 27)", "PEATON (GPIO 14)" };

  for (int i = 0; i < 4; i++) {
    digitalWrite(pines[i], HIGH);
    Serial.printf("  -> Encendiendo %s OK\n", etiquetas[i]);
    vTaskDelay(pdMS_TO_TICKS(350));
    digitalWrite(pines[i], LOW);
  }

  Serial.println("[PruebaLuces] Diagnostico completo. Autoeliminando con vTaskDelete(NULL).\n");
  pruebaLucesLista = true;

  vTaskDelete(NULL);
}

// ============================================================================
// TAREA 2 (REUTILIZABLE EN 2 INSTANCIAS VIA pvParameters): CARRIL VEHICULAR / PEATONAL
// ============================================================================
void TareaCarril(void *pvParameters) {
  const ConfigCarril *cfg = (const ConfigCarril *)pvParameters;

  // Espera a que concluya el diagnostico inicial de LEDs
  while (!pruebaLucesLista) {
    vTaskDelay(pdMS_TO_TICKS(50));
  }

  if (cfg->esVehicular) {
    // --- Instancia 1: Semaforo Vehicular (VERDE -> AMARILLO -> ROJO) ---
    for (;;) {
      int core = xPortGetCoreID();
      uint32_t tVerde = esHoraPico() ? (cfg->periodoMs + 1000) : cfg->periodoMs;

      escribirLucesVehicular(cfg->pinVerdeOAsignado, cfg->pinAmarillo, cfg->pinRojo, true, false, false);
      actualizarLuzVehicular(LUZ_VERDE, core, true);
      vTaskDelay(pdMS_TO_TICKS(tVerde));

      escribirLucesVehicular(cfg->pinVerdeOAsignado, cfg->pinAmarillo, cfg->pinRojo, false, true, false);
      actualizarLuzVehicular(LUZ_AMARILLO, core, false);
      vTaskDelay(pdMS_TO_TICKS(TIEMPO_AMARILLO_MS));

      escribirLucesVehicular(cfg->pinVerdeOAsignado, cfg->pinAmarillo, cfg->pinRojo, false, false, true);
      actualizarLuzVehicular(LUZ_ROJO, core, false);
      vTaskDelay(pdMS_TO_TICKS(TIEMPO_ROJO_MS));
    }
  } else {
    // --- Instancia 2: Cruce Peatonal (habilita LED azul cuando vehicular esta en ROJO) ---
    for (;;) {
      int core = xPortGetCoreID();
      LuzVehicular luzActual = leerLuzVehicular();

      if (luzActual == LUZ_ROJO) {
        digitalWrite(cfg->pinVerdeOAsignado, HIGH);
        actualizarEstadoPeaton(PEATON_CRUCE_SEGURO, core, true);
      } else {
        digitalWrite(cfg->pinVerdeOAsignado, LOW);
        actualizarEstadoPeaton(PEATON_ESPERA, core, true);
      }

      vTaskDelay(pdMS_TO_TICKS(cfg->periodoMs));
    }
  }
}

// ============================================================================
// FUNCIONES DE APOYO DEL SUPERVISOR (exclusivas de TareaSupervisor)
// ============================================================================
static void imprimirMenu() {
  Serial.println("Comandos disponibles por Monitor Serie (115200 bps):");
  Serial.println("  [a] Activar / pausar demostracion automatica por fases");
  Serial.println("  [m] Alternar Mantenimiento: suspender/reanudar SemPeatonal (vTaskSuspend/Resume)");
  Serial.println("  [p] Alternar Hora Pico: cambiar prioridad de SemVehicular 2 <-> 3 (vTaskPrioritySet)");
  Serial.println("  [e] Probar error controlado de xTaskCreate() por pila excesiva");
  Serial.println("  [h] Mostrar este menu\n");
}

static void imprimirFilaTarea(TaskHandle_t handle, uint32_t pilaAsignada, int coreRegistrado) {
  if (handle == NULL) {
    return;
  }
  const char *nombre     = pcTaskGetName(handle);
  UBaseType_t prio       = uxTaskPriorityGet(handle);
  eTaskState  st         = eTaskGetState(handle);
  UBaseType_t libreBytes = uxTaskGetStackHighWaterMark(handle);

  Serial.printf("  %-13s | Prio: %u | Estado: %-9s | Core: %2d | Pila libre: %4u / %4lu B\n",
                nombre,
                (unsigned int)prio,
                textoEstadoTarea(st),
                coreRegistrado,
                (unsigned int)libreBytes,
                (unsigned long)pilaAsignada);
}

static void suspenderPeatonal(bool &suspendida) {
  if (!suspendida && hPeatonal != NULL) {
    vTaskSuspend(hPeatonal);
    digitalWrite(PIN_PEATON, LOW);
    actualizarEstadoPeaton(PEATON_MANTENIMIENTO, -1, false);
    suspendida = true;
  }
}

static void reanudarPeatonal(bool &suspendida) {
  if (suspendida && hPeatonal != NULL) {
    actualizarEstadoPeaton(PEATON_ESPERA, -1, false);
    vTaskResume(hPeatonal);
    suspendida = false;
  }
}

static void probarErrorCreacion() {
  Serial.println("\n>> [PRUEBA ERROR] Intentando crear tarea con pila de 900,000 bytes...");
  TaskHandle_t hTemp = NULL;
  BaseType_t res = xTaskCreate(
    TareaCarril,
    "TareaExcesiva",
    900000,
    (void *)&cfgPeatonal,
    1,
    &hTemp
  );

  if (res == pdPASS) {
    vTaskDelete(hTemp);
  } else {
    Serial.printf(">> Fallo controlado: xTaskCreate() devolvio %ld (errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY)\n",
                  (long)res);
    Serial.printf(">> Handle resultante: %s\n\n", (hTemp == NULL) ? "NULL" : "NO-NULL");
  }
}

// ============================================================================
// TAREA 3: SUPERVISOR (SERIAL EXCLUSIVO, FASES AUTOMATICAS Y COMANDOS)
// ============================================================================
void TareaSupervisor(void *pvParameters) {
  (void)pvParameters;

  while (!pruebaLucesLista) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }

  imprimirMenu();

  bool     modoAuto         = true;
  bool     peatonSuspendido = false;
  uint8_t  faseAuto         = 0;
  uint32_t tInicioCiclo     = millis();
  uint32_t tUltimoReporte   = 0;

  for (;;) {
    uint32_t ahora = millis();

    // 1. Comandos opcionales desde el Monitor Serie
    while (Serial.available() > 0) {
      char cmd = (char)tolower(Serial.read());
      if (cmd == '\n' || cmd == '\r' || cmd == ' ') {
        continue;
      }

      switch (cmd) {
        case 'a':
          modoAuto = !modoAuto;
          Serial.printf("\n>> [CMD] Modo automatico por fases: %s\n\n",
                        modoAuto ? "ACTIVADO" : "PAUSADO");
          break;

        case 'm':
          if (!peatonSuspendido) {
            suspenderPeatonal(peatonSuspendido);
            Serial.println("\n>> [CMD] SemPeatonal SUSPENDIDA (Modo Mantenimiento)\n");
          } else {
            reanudarPeatonal(peatonSuspendido);
            Serial.println("\n>> [CMD] SemPeatonal REANUDADA (Operacion Normal)\n");
          }
          break;

        case 'p':
          if (hVehicular != NULL) {
            UBaseType_t actual = uxTaskPriorityGet(hVehicular);
            UBaseType_t nueva  = (actual == PRIO_VEHICULAR) ? PRIO_HORA_PICO : PRIO_VEHICULAR;
            vTaskPrioritySet(hVehicular, nueva);
            establecerHoraPico(nueva == PRIO_HORA_PICO);
            Serial.printf("\n>> [CMD] Prioridad SemVehicular: %u -> %u (%s)\n\n",
                          (unsigned int)actual, (unsigned int)nueva,
                          (nueva == PRIO_HORA_PICO) ? "HORA PICO" : "NORMAL");
          }
          break;

        case 'e':
          probarErrorCreacion();
          break;

        case 'h':
          imprimirMenu();
          break;

        default:
          Serial.printf("\n>> Comando desconocido '%c'. Envia 'h' para ayuda.\n\n", cmd);
          break;
      }
    }

    // 2. Demostracion automatica por fases (ciclo de 26 segundos)
    if (modoAuto) {
      uint32_t seg = (ahora - tInicioCiclo) / 1000;

      if (faseAuto == 0 && seg >= 8) {
        faseAuto = 1;
        suspenderPeatonal(peatonSuspendido);
        Serial.println(">> [FASE AUTO 1] Modo Mantenimiento: vTaskSuspend(hPeatonal)...");
      } else if (faseAuto == 1 && seg >= 14) {
        faseAuto = 2;
        reanudarPeatonal(peatonSuspendido);
        Serial.println(">> [FASE AUTO 2] Fin Mantenimiento: vTaskResume(hPeatonal)...");
      } else if (faseAuto == 2 && seg >= 20) {
        faseAuto = 3;
        if (hVehicular != NULL) {
          vTaskPrioritySet(hVehicular, PRIO_HORA_PICO);
          establecerHoraPico(true);
          Serial.println(">> [FASE AUTO 3] Hora Pico: vTaskPrioritySet(hVehicular, 3)...");
        }
      } else if (faseAuto == 3 && seg >= 26) {
        faseAuto = 0;
        tInicioCiclo = ahora;
        if (hVehicular != NULL) {
          vTaskPrioritySet(hVehicular, PRIO_VEHICULAR);
          establecerHoraPico(false);
          Serial.println(">> [FASE AUTO 4] Fin Hora Pico: prioridad restaurada (3 -> 2). Reiniciando ciclo...");
        }
      }
    }

    // 3. Reporte periodico cada 2 segundos
    if (ahora - tUltimoReporte >= PERIODO_REPORTE_MS) {
      tUltimoReporte = ahora;
      EstadoSemaforo snap = obtenerSnapshot();

      Serial.println("===========================================================================");
      Serial.printf(" SEMAFORO FREERTOS | t = %lu s | Hora Pico: %s | Heap libre: %lu B\n",
                    (unsigned long)(ahora / 1000),
                    snap.modoHoraPico ? "SI" : "NO",
                    (unsigned long)ESP.getFreeHeap());
      Serial.println("---------------------------------------------------------------------------");
      Serial.printf(" Vehicular -> Luz: %-8s (ciclos: %lu)\n",
                    textoLuz(snap.luzVehicular), (unsigned long)snap.ciclosVehiculares);
      Serial.printf(" Peatonal  -> Estado: %-26s (revisiones: %lu)\n",
                    textoPeaton(snap.estadoPeaton), (unsigned long)snap.ciclosPeatonales);
      Serial.println("---------------------------------------------------------------------------");
      Serial.println(" Administracion de tareas (pcTaskGetName / uxTaskPriorityGet / HighWater):");
      imprimirFilaTarea(hVehicular,  PILA_CARRIL,     snap.coreVehicular);
      imprimirFilaTarea(hPeatonal,   PILA_CARRIL,     snap.corePeatonal);
      imprimirFilaTarea(hSupervisor, PILA_SUPERVISOR, xPortGetCoreID());
      Serial.println("===========================================================================\n");
    }

    vTaskDelay(pdMS_TO_TICKS(100));
  }
}
