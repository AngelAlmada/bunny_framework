#include "bunny.h"
#include <algorithm>

/**
 * Motores Command — Control de motores DC / PWM
 *
 * Vinculación directa y tipada con Designated Initializers y contrato normalizado.
 */

static constexpr int MOTOR_PIN = 18;

static void cmd_set_speed(int percent) {
    int safe_speed = std::clamp(percent, 0, 100);
    pwm_write_percent(MOTOR_PIN, safe_speed);
}

static void cmd_stop() {
    pwm_write_percent(MOTOR_PIN, 0);
}

BUNNY_COMMAND(motores_commands) {
    Bunny.bind({
        .name        = "setMotorSpeed",
        .action      = cmd_set_speed,
        .description = "Ajusta la velocidad del motor de 0 a 100%",
        .params      = { { NUMBER, "percent", "Velocidad del motor en porcentaje (0 a 100)" } },
        .tags        = { "actuator", "motor" },
        .returns     = VOID
    });

    Bunny.bind({
        .name        = "stopMotors",
        .action      = cmd_stop,
        .description = "Detiene los motores inmediatamente",
        .tags        = { "actuator", "safety" },
        .returns     = VOID
    });
}



