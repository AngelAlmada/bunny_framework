#pragma once

/**
 * Validates state ("ON" or "OFF"), drives GPIO 15, and updates internal fanState buffer.
 * Returns true if valid state was applied, false if rejected.
 */
bool apply_fan_state(const char* state);

/**
 * Returns current fanState buffer ("ON" or "OFF").
 */
const char* get_fan_state();
