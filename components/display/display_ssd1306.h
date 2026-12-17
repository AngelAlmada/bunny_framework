#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DISPLAY_SSD1306_WIDTH   128
#define DISPLAY_SSD1306_HEIGHT  64
#define DISPLAY_SSD1306_DEFAULT_ADDR 0x3C

/**
 * @brief Inicializa el bus I2C maestro y la pantalla OLED SSD1306 con escaneo de diagnóstico.
 * 
 * Valida paso a paso:
 * 1. Creación del bus I2C maestro con pull-ups internos.
 * 2. Sondeo (probe) de la dirección I2C seleccionada. Si falla, escanea todas las direcciones (0x01-0x7F).
 * 3. Si se encuentra un display en otra dirección (ej: 0x3D), se reconfigura automáticamente.
 * 4. Creación del panel esp_lcd_ssd1306 e inicialización del hardware.
 * 
 * @param sda_pin GPIO para datos SDA (ej: 21).
 * @param scl_pin GPIO para reloj SCL/SCK (ej: 22).
 * @param i2c_addr Dirección esperada (ej: 0x3C).
 * @return ESP_OK si la pantalla respondió e inicializó correctamente; código de error ESP-IDF en caso de fallo.
 */
esp_err_t display_ssd1306_init(int sda_pin, int scl_pin, uint8_t i2c_addr);

/**
 * @brief Borra todo el contenido del búfer en memoria a negro.
 */
void display_ssd1306_clear(void);

/**
 * @brief Rellena toda la pantalla de blanco o negro.
 * @param white true para encender todos los píxeles, false para apagarlos.
 */
void display_ssd1306_fill(bool white);

/**
 * @brief Enciende o apaga un píxel en las coordenadas (x, y).
 */
void display_ssd1306_draw_pixel(int x, int y, bool on);

/**
 * @brief Dibuja un carácter ASCII en las coordenadas (x, y).
 */
void display_ssd1306_draw_char(int x, int y, char c, bool on);

/**
 * @brief Dibuja una cadena de texto en las coordenadas (x, y).
 */
void display_ssd1306_draw_string(int x, int y, const char *str, bool on);

/**
 * @brief Dibuja una cadena escalada (fuente 5x7 multiplicada por `scale`).
 */
void display_ssd1306_draw_string_scaled(int x, int y, const char *str, int scale, bool on);

/**
 * @brief Rellena un rectangulo en el buffer (no hace flush).
 */
void display_ssd1306_fill_rect(int x, int y, int w, int h, bool on);

/**
 * @brief Envía el búfer completo de memoria (1024 bytes) a la pantalla física por I2C.
 * @return ESP_OK si la transmisión tuvo éxito.
 */
esp_err_t display_ssd1306_flush(void);

/**
 * @brief Pone la pantalla en suspensión o la reactiva.
 */
esp_err_t display_ssd1306_set_sleep(bool sleep);

/**
 * @brief Obtiene la dirección I2C activa donde respondió la pantalla.
 */
uint8_t display_ssd1306_get_active_addr(void);

/**
 * @brief Comprueba si el hardware de la pantalla fue inicializado exitosamente.
 */
bool display_ssd1306_is_ready(void);

#ifdef __cplusplus
}
#endif
