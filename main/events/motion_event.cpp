#include "bunny.h"

/**
 * Motion Event — Sensor PIR de detección de movimiento
 *
 * Declaración tipada y estructurada de la capacidad de evento con metadatos.
 * La inicialización del hardware se realiza dentro de BUNNY_EVENT al arrancar el framework:
 * - Configura GPIO 4 como entrada con pull-up interno.
 * - Registra la interrupción en flanco de bajada (FALLING) con 50 ms de debounce.
 */

static constexpr int MOTION_PIN = 4;
static constexpr int DEBOUNCE_MS = 50;

BUNNY_EVENT(motion_event) {
    Bunny.event("motion_detected")
         .description("Disparado cuando el sensor PIR detecta movimiento")
         .tag("security")
         .tag("sensor")
         .build();

    // Configurar GPIO 4 como entrada con resistencia de pull-up interna
    pin_mode(MOTION_PIN, INPUT_PULLUP, "motion_sensor");

    // Registrar interrupción por flanco de bajada (HIGH -> LOW) con filtro anti-rebote de 50ms
    attach_interrupt(MOTION_PIN, FALLING, []() {
        Bunny.emit("motion_detected");
    }, DEBOUNCE_MS);
}

