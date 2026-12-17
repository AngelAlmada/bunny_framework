#pragma once

#include "bunny_sdk.h"

/**
 * ST7789 2.8" TFT Display Module
 * 
 * Provides hardware initialization, drawing routines and capability handlers.
 */

namespace bunny {
namespace display {

/**
 * @brief Inicializa el hardware de la pantalla ST7789 (SPI, GPIOs, backlight).
 */
void init_hardware();

// ═════════════════════════════════════════════════════════════════════════════
// 📊 State Handlers (Lectura y monitoreo de estado)
// ═════════════════════════════════════════════════════════════════════════════

const char* get_display_status();
void set_display_status(const char* value);

const char* get_brightness();
void set_brightness(const char* value);

const char* get_last_text();
void set_last_text(const char* value);

// ═════════════════════════════════════════════════════════════════════════════
// 🚀 Command Handlers (Compatibles con BUNNY_BIND y modo directo)
// ═════════════════════════════════════════════════════════════════════════════

/**
 * @brief Llena la pantalla entera con un color sólido.
 * @note ✨ Compatible directo: BUNNY_BIND(fillScreen, bunny::display::cmd_fill_screen);
 * @param params Recibe el parámetro "color" (red, green, blue, black, white...)
 */
void cmd_fill_screen(const Params& params);

/**
 * @brief Dibuja texto en una posición específica de píxeles (X, Y).
 * @note ✨ Compatible directo: BUNNY_BIND(drawText, bunny::display::cmd_draw_text);
 * @param params Recibe "text", "x" (0-239), "y" (0-319)
 */
void cmd_draw_text(const Params& params);

/**
 * @brief Imprime texto formateado con auto word-wrapping.
 * @note ✨ Compatible directo: BUNNY_BIND(printText, bunny::display::cmd_print_text);
 * @param params Recibe "text", "size" (1-5), "clear" (0 o 1)
 */
void cmd_print_text(const Params& params);

/**
 * @brief Muestra una tarjeta de feedback cuando el servidor de captura guarda una foto.
 * @param params "label" (clase), "subject", "count" (numero de foto en la clase), "total" (fotos en dataset)
 */
void cmd_show_capture_feedback(const Params& params);

/**
 * @brief Ajusta el brillo del backlight mediante PWM.
 * @note ✨ Compatible directo: BUNNY_BIND(setBrightness, bunny::display::cmd_set_brightness);
 * @param params Recibe "level" (0 a 255)
 */
void cmd_set_brightness(const Params& params);

/**
 * @brief Dibuja un píxel en coordenadas (X, Y) con color.
 * @param params Recibe "x", "y", "color"
 */
void cmd_draw_pixel(const Params& params);

/**
 * @brief Limpia la pantalla a negro.
 * @note ✨ Compatible directo: BUNNY_BIND(clearScreen, bunny::display::cmd_clear_screen);
 */
void cmd_clear_screen(const Params& params);

} // namespace display
} // namespace bunny

