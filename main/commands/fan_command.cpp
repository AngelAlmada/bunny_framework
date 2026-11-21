#include "bunny.h"
#include "../states/fan_state.h"

/**
 * Fan Command — Control del relé del ventilador
 *
 * Vinculación directa y tipada con Designated Initializers y contrato normalizado.
 * Valida "ON"/"OFF" mediante apply_fan_state() retornando false ante valores inválidos.
 */

static bool cmd_set_fan_state(const char* state) {
    return apply_fan_state(state);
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
