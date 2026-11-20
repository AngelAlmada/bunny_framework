
#include "bunny.h"
#include <cstring>

/**
 * Fan Command — Control del relé del ventilador
 *
 * Vinculación directa y tipada con Designated Initializers y contrato normalizado.
 */

static constexpr int FAN_PIN = 15;

static void cmd_set_fan_state(const char* state) {
    pin_mode(FAN_PIN, OUTPUT, "fan_relay");
    digital_write(FAN_PIN, strcmp(state, "ON") == 0 ? HIGH : LOW);
    Bunny.set_state("fanState", state);
}

BUNNY_COMMAND(fan_commands) {
    Bunny.bind({
        .name        = "setFanState",
        .action      = cmd_set_fan_state,
        .description = "Enciende o apaga el rele del ventilador (ON / OFF)",
        .params      = { { STRING, "state", "Estado deseado del ventilador (ON / OFF)" } },
        .affects     = { "fanState" },
        .tags        = { "actuator", "relay" },
        .returns     = VOID
    });
}



