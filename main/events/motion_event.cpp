#include "bunny.h"

/**
 * Motion Event — Sensor PIR de detección de movimiento
 *
 * Declaración tipada y estructurada de la capacidad de evento con metadatos.
 */

BUNNY_EVENT(motion_event) {
    Bunny.event("motion_detected")
         .description("Disparado cuando el sensor PIR detecta movimiento")
         .tag("security")
         .tag("sensor")
         .build();
}

void init_motion_sensor() {
    // Pin 4 con interrupción en flanco de bajada y 50ms de filtro anti-rebote
    attach_interrupt(4, FALLING, []() {
        Bunny.emit("motion_detected");
    }, 50);
}

