# Semáforo Inteligente + Cruce Peatonal con FreeRTOS (ESP32)

Proyecto modular ligero (4 archivos de código) diseñado para demostrar creación y administración de tareas con `xTaskCreate()` / `xTaskCreatePinnedToCore()` tanto de forma visual (4 LEDs en Wokwi) como por Monitor Serie (`115200` baudios).

## Archivos del proyecto
- [SemaforoRTOS.ino](SemaforoRTOS/SemaforoRTOS.ino) — `setup()` (pines + creación de tareas) y `loop()` (`vTaskDelete(NULL)`).
- [ConfigSemaforo.h](SemaforoRTOS/ConfigSemaforo.h) — pines seguros ESP32 (`25, 26, 27, 14`), prioridades, pilas y tipos.
- [TareasSemaforo.h](SemaforoRTOS/TareasSemaforo.h) / [TareasSemaforo.cpp](SemaforoRTOS/TareasSemaforo.cpp) — tareas `TareaPruebaLuces`, `TareaCarril` (2 instancias vía `pvParameters`) y `TareaSupervisor`, más spinlock `portMUX_TYPE`.
- [diagram.json](SemaforoRTOS/diagram.json) / [wokwi.toml](SemaforoRTOS/wokwi.toml) — simulación lista en Wokwi con ESP32 DevKitC v4 + 4 LEDs + Monitor Serie.
- [Reporte_Semaforo_FreeRTOS.docx](Reporte_Semaforo_FreeRTOS.docx) — reporte completo con portada IPN/ESCOM, diagramas, 5 casos de prueba y Anexo de código.

## Secuencia automática y comandos
- **0–2.5 s:** `PruebaLuces` (prio `3`, handle `NULL`) enciende los 4 LEDs y se autoelimina con `vTaskDelete(NULL)`.
- **2.5–8 s:** Operación normal (`SemVehicular` cicla Verde → Amarillo → Rojo; `SemPeatonal` enciende el LED azul cuando Vehicular está en Rojo).
- **8–14 s:** **Modo Mantenimiento** → `vTaskSuspend(hPeatonal)` (LED azul apagado, estado `Suspended`).
- **14–20 s:** **Fin Mantenimiento** → `vTaskResume(hPeatonal)`.
- **20–26 s:** **Hora Pico** → `vTaskPrioritySet(hVehicular, 3)` + verde extendido (+1 s), luego restaura a `2`.
- **Comandos por Monitor Serie:** `a` (auto ON/OFF), `m` (mantenimiento), `p` (hora pico), `e` (prueba de error por pila de `900,000 B`), `h` (ayuda).
