#include "bunny.h"
#include "fan_state.h"
#include <cstring>

/**
 * Fan State — example capability module.
 *
 * Declares an internal state variable tracking fan relay state.
 * Both the BCP state setter and local command use apply_fan_state()
 * ensuring hardware (GPIO 15) and state buffer remain 100% consistent.
 */

static constexpr int FAN_PIN = 15;
static char s_fan_state[8] = "OFF";

bool apply_fan_state(const char* state) {
    if (!state) return false;
    if (strcmp(state, "ON") != 0 && strcmp(state, "OFF") != 0) {
        return false;
    }
    pin_mode(FAN_PIN, OUTPUT, "fan_relay");
    digital_write(FAN_PIN, strcmp(state, "ON") == 0 ? HIGH : LOW);
    strncpy(s_fan_state, state, sizeof(s_fan_state) - 1);
    s_fan_state[sizeof(s_fan_state) - 1] = '\0';
    return true;
}

const char* get_fan_state() {
    return s_fan_state;
}

BUNNY_STATE(fanState) {
    Bunny.state("fanState", STRING)
         .description("Current fan relay state (ON or OFF)")
         .tag("actuator")
         .build(
             []() -> const char* { return get_fan_state(); },
             [](const char* v) {
                 apply_fan_state(v);
             }
         );
}
