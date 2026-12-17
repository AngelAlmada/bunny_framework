#include "display_ssd1306.h"

#include <string.h>
#include <stdio.h>
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_ssd1306.h"

static const char *TAG = "SSD1306_LIB";

static esp_lcd_panel_handle_t s_panel_handle = NULL;
static i2c_master_bus_handle_t s_i2c_bus_handle = NULL;
static esp_lcd_panel_io_handle_t s_io_handle = NULL;
static uint8_t s_active_addr = DISPLAY_SSD1306_DEFAULT_ADDR;
static bool s_is_ready = false;

// Búfer de pantalla en RAM (128x64 bits = 1024 bytes)
static uint8_t s_oled_buf[DISPLAY_SSD1306_WIDTH * DISPLAY_SSD1306_HEIGHT / 8];

// ─────────────────────────────────────────────────────────────────────────────
// FUENTE ASCII 5x7 (Columnas verticales)
// ─────────────────────────────────────────────────────────────────────────────
static const uint8_t s_font5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // 32 ' '
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // 33 '!'
    {0x00, 0x07, 0x00, 0x07, 0x00}, // 34 '"'
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // 35 '#'
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // 36 '$'
    {0x23, 0x13, 0x08, 0x64, 0x62}, // 37 '%'
    {0x36, 0x49, 0x55, 0x22, 0x50}, // 38 '&'
    {0x00, 0x05, 0x03, 0x00, 0x00}, // 39 '\''
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // 40 '('
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // 41 ')'
    {0x08, 0x2A, 0x1C, 0x2A, 0x08}, // 42 '*'
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // 43 '+'
    {0x00, 0x50, 0x30, 0x00, 0x00}, // 44 ','
    {0x08, 0x08, 0x08, 0x08, 0x08}, // 45 '-'
    {0x00, 0x60, 0x60, 0x00, 0x00}, // 46 '.'
    {0x20, 0x10, 0x08, 0x04, 0x02}, // 47 '/'
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 48 '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 49 '1'
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 50 '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 51 '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 52 '4'
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 53 '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 54 '6'
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 55 '7'
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 56 '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 57 '9'
    {0x00, 0x36, 0x36, 0x00, 0x00}, // 58 ':'
    {0x00, 0x56, 0x36, 0x00, 0x00}, // 59 ';'
    {0x08, 0x14, 0x22, 0x41, 0x00}, // 60 '<'
    {0x14, 0x14, 0x14, 0x14, 0x14}, // 61 '='
    {0x00, 0x41, 0x22, 0x14, 0x08}, // 62 '>'
    {0x02, 0x01, 0x51, 0x09, 0x06}, // 63 '?'
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // 64 '@'
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // 65 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // 66 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // 67 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // 68 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // 69 'E'
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // 70 'F'
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // 71 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // 72 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // 73 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // 74 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // 75 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // 76 'L'
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // 77 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // 78 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // 79 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // 80 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // 81 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // 82 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31}, // 83 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // 84 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // 85 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // 86 'V'
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // 87 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63}, // 88 'X'
    {0x07, 0x08, 0x70, 0x08, 0x07}, // 89 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43}, // 90 'Z'
    {0x00, 0x7F, 0x41, 0x41, 0x00}, // 91 '['
    {0x02, 0x04, 0x08, 0x10, 0x20}, // 92 '\\'
    {0x00, 0x41, 0x41, 0x7F, 0x00}, // 93 ']'
    {0x04, 0x02, 0x01, 0x02, 0x04}, // 94 '^'
    {0x40, 0x40, 0x40, 0x40, 0x40}, // 95 '_'
    {0x00, 0x01, 0x02, 0x04, 0x00}, // 96 '`'
    {0x20, 0x54, 0x54, 0x54, 0x78}, // 97 'a'
    {0x7F, 0x48, 0x44, 0x44, 0x38}, // 98 'b'
    {0x38, 0x44, 0x44, 0x44, 0x20}, // 99 'c'
    {0x38, 0x44, 0x44, 0x48, 0x7F}, // 100 'd'
    {0x38, 0x54, 0x54, 0x54, 0x18}, // 101 'e'
    {0x08, 0x7E, 0x09, 0x01, 0x02}, // 102 'f'
    {0x0C, 0x52, 0x52, 0x52, 0x3E}, // 103 'g'
    {0x7F, 0x08, 0x04, 0x04, 0x78}, // 104 'h'
    {0x00, 0x44, 0x7D, 0x40, 0x00}, // 105 'i'
    {0x20, 0x40, 0x44, 0x3D, 0x00}, // 106 'j'
    {0x7F, 0x10, 0x28, 0x44, 0x00}, // 107 'k'
    {0x00, 0x41, 0x7F, 0x40, 0x00}, // 108 'l'
    {0x7C, 0x04, 0x18, 0x04, 0x78}, // 109 'm'
    {0x7C, 0x08, 0x04, 0x04, 0x78}, // 110 'n'
    {0x38, 0x44, 0x44, 0x44, 0x38}, // 111 'o'
    {0x7C, 0x14, 0x14, 0x14, 0x08}, // 112 'p'
    {0x08, 0x14, 0x14, 0x18, 0x7C}, // 113 'q'
    {0x7C, 0x08, 0x04, 0x04, 0x08}, // 114 'r'
    {0x48, 0x54, 0x54, 0x54, 0x20}, // 115 's'
    {0x04, 0x3F, 0x44, 0x40, 0x20}, // 116 't'
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, // 117 'u'
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, // 118 'v'
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, // 119 'w'
    {0x44, 0x28, 0x10, 0x28, 0x44}, // 120 'x'
    {0x0C, 0x50, 0x50, 0x50, 0x3C}, // 121 'y'
    {0x44, 0x64, 0x54, 0x4C, 0x44}, // 122 'z'
    {0x00, 0x08, 0x36, 0x41, 0x00}, // 123 '{'
    {0x00, 0x00, 0x7F, 0x00, 0x00}, // 124 '|'
    {0x00, 0x41, 0x36, 0x08, 0x00}, // 125 '}'
    {0x08, 0x08, 0x2A, 0x1C, 0x08}, // 126 '~'
};

// ─────────────────────────────────────────────────────────────────────────────
// DIAGNÓSTICO I2C: SONDEO Y ESCÁNER DE BUS
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t probe_and_scan_bus(int sda_pin, int scl_pin, uint8_t *target_addr)
{
    ESP_LOGI(TAG, "== DIAGNÓSTICO I2C == Sondeando dirección 0x%02X en SDA:GPIO%d, SCL:GPIO%d...",
             *target_addr, sda_pin, scl_pin);

    esp_err_t ret = i2c_master_probe(s_i2c_bus_handle, *target_addr, 50);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "✓ [OK] Dispositivo I2C respondiendo en dirección 0x%02X con ACK", *target_addr);
        return ESP_OK;
    }

    ESP_LOGW(TAG, "✗ No respondió dirección 0x%02X (error: %s). Iniciando escaneo completo del bus I2C...",
             *target_addr, esp_err_to_name(ret));

    uint8_t found_addr = 0;
    int total_found = 0;

    for (uint8_t a = 1; a < 127; a++) {
        if (i2c_master_probe(s_i2c_bus_handle, a, 20) == ESP_OK) {
            ESP_LOGW(TAG, "  -> ¡Dispositivo I2C encontrado en dirección: 0x%02X (%d)!", a, a);
            if (found_addr == 0) {
                found_addr = a;
            }
            total_found++;
        }
    }

    if (total_found > 0) {
        ESP_LOGI(TAG, "✓ Reconfigurando pantalla OLED para usar dirección detectada: 0x%02X", found_addr);
        *target_addr = found_addr;
        return ESP_OK;
    }

    ESP_LOGE(TAG, "===============================================================================");
    ESP_LOGE(TAG, "✗ [ERROR CRÍTICO] NO SE ENCONTRÓ NINGÚN DISPOSITIVO I2C EN EL BUS");
    ESP_LOGE(TAG, "Posibles causas en hardware físico:");
    ESP_LOGE(TAG, "  1. Alimentación (VCC/VDD): Muchos OLEDs requieren 5V en vez de 3.3V.");
    ESP_LOGE(TAG, "  2. Pines invertidos: Asegúrate de que SDA -> GPIO%d y SCL/SCK -> GPIO%d.", sda_pin, scl_pin);
    ESP_LOGE(TAG, "  3. GND o cables flojos: Verifica que la tierra (GND) esté firme y compartida.");
    ESP_LOGE(TAG, "===============================================================================");
    return ESP_ERR_NOT_FOUND;
}

// ─────────────────────────────────────────────────────────────────────────────
// INICIALIZACIÓN PRINCIPAL
// ─────────────────────────────────────────────────────────────────────────────
esp_err_t display_ssd1306_init(int sda_pin, int scl_pin, uint8_t i2c_addr)
{
    s_is_ready = false;
    s_active_addr = i2c_addr;

    ESP_LOGI(TAG, "Iniciando driver SSD1306 (SDA:%d, SCL:%d, Addr:0x%02X)...",
             sda_pin, scl_pin, i2c_addr);

    // 1. Configurar bus I2C maestro con pull-ups internos
    i2c_master_bus_config_t i2c_bus_conf = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = (gpio_num_t)sda_pin,
        .scl_io_num = (gpio_num_t)scl_pin,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .trans_queue_depth = 0,
        .flags = {
            .enable_internal_pullup = 1,
        },
    };

    esp_err_t ret = i2c_new_master_bus(&i2c_bus_conf, &s_i2c_bus_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Fallo al crear bus I2C maestro: %s", esp_err_to_name(ret));
        return ret;
    }

    // 2. Diagnóstico y escáner automático de bus
    ret = probe_and_scan_bus(sda_pin, scl_pin, &s_active_addr);
    if (ret != ESP_OK) {
        return ret;
    }

    // 3. Crear IO Panel para I2C
    esp_lcd_panel_io_i2c_config_t io_config = {
        .dev_addr = s_active_addr,
        .scl_speed_hz = 400 * 1000, // 400 kHz Fast Mode
        .control_phase_bytes = 1,
        .dc_bit_offset = 6,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .flags = {
            .dc_low_on_data = false,
            .disable_control_phase = false,
        }
    };

    ret = esp_lcd_new_panel_io_i2c(s_i2c_bus_handle, &io_config, &s_io_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error configurando IO I2C para OLED: %s", esp_err_to_name(ret));
        return ret;
    }

    // 4. Crear panel SSD1306 (128x64)
    esp_lcd_panel_ssd1306_config_t ssd1306_vendor_cfg = {
        .height = DISPLAY_SSD1306_HEIGHT,
    };
    esp_lcd_panel_dev_config_t panel_config = {
        .bits_per_pixel = 1,
        .reset_gpio_num = GPIO_NUM_NC,
        .vendor_config = &ssd1306_vendor_cfg,
    };

    ret = esp_lcd_new_panel_ssd1306(s_io_handle, &panel_config, &s_panel_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error creando panel SSD1306: %s", esp_err_to_name(ret));
        return ret;
    }

    // 5. Reset, inicializar y encender display
    ret = esp_lcd_panel_reset(s_panel_handle);
    if (ret != ESP_OK) ESP_LOGW(TAG, "Aviso en panel_reset: %s", esp_err_to_name(ret));

    ret = esp_lcd_panel_init(s_panel_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error en esp_lcd_panel_init: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_lcd_panel_mirror(s_panel_handle, true, true);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Aviso en esp_lcd_panel_mirror: %s", esp_err_to_name(ret));
    }

    ret = esp_lcd_panel_disp_on_off(s_panel_handle, true);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error encendiendo display: %s", esp_err_to_name(ret));
        return ret;
    }

    // Limpiar pantalla al arrancar y dibujar texto de bienvenida
    display_ssd1306_clear();
    display_ssd1306_draw_string(0, 0, "Bunny OLED Ready", true);
    display_ssd1306_draw_string(0, 16, "I2C Addr:", true);
    char addr_str[10];
    snprintf(addr_str, sizeof(addr_str), "0x%02X", s_active_addr);
    display_ssd1306_draw_string(60, 16, addr_str, true);
    display_ssd1306_draw_string(0, 32, "ESP32 Bunny BCP", true);
    
    ret = display_ssd1306_flush();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error enviando buffer inicial a la pantalla: %s", esp_err_to_name(ret));
        return ret;
    }

    s_is_ready = true;
    ESP_LOGI(TAG, "✓ Pantalla OLED SSD1306 inicializada y activa en 0x%02X", s_active_addr);
    return ESP_OK;
}

// ─────────────────────────────────────────────────────────────────────────────
// OPERACIONES GRÁFICAS Y BÚFER EN MEMORIA
// ─────────────────────────────────────────────────────────────────────────────

void display_ssd1306_clear(void)
{
    memset(s_oled_buf, 0x00, sizeof(s_oled_buf));
}

void display_ssd1306_fill(bool white)
{
    memset(s_oled_buf, white ? 0xFF : 0x00, sizeof(s_oled_buf));
}

void display_ssd1306_draw_pixel(int x, int y, bool on)
{
    if (x < 0 || x >= DISPLAY_SSD1306_WIDTH || y < 0 || y >= DISPLAY_SSD1306_HEIGHT) {
        return;
    }
    if (on) {
        s_oled_buf[(y / 8) * DISPLAY_SSD1306_WIDTH + x] |= (1 << (y % 8));
    } else {
        s_oled_buf[(y / 8) * DISPLAY_SSD1306_WIDTH + x] &= ~(1 << (y % 8));
    }
}

void display_ssd1306_draw_char(int x, int y, char c, bool on)
{
    if (c < 32 || c > 126) return;
    const uint8_t *glyph = s_font5x7[c - 32];
    for (int col = 0; col < 5; col++) {
        uint8_t line = glyph[col];
        for (int row = 0; row < 7; row++) {
            if (line & (1 << row)) {
                display_ssd1306_draw_pixel(x + col, y + row, on);
            }
        }
    }
}

void display_ssd1306_draw_string(int x, int y, const char *str, bool on)
{
    if (!str) return;
    int cur_x = x;
    while (*str) {
        if (cur_x + 5 >= DISPLAY_SSD1306_WIDTH) break;
        display_ssd1306_draw_char(cur_x, y, *str, on);
        cur_x += 6; // 5 px de glifo + 1 px de espacio
        str++;
    }
}

void display_ssd1306_draw_string_scaled(int x, int y, const char *str, int scale, bool on)
{
    if (!str) return;
    if (scale < 1) scale = 1;
    int cur_x = x;
    while (*str) {
        char c = *str++;
        if (cur_x + 5 * scale > DISPLAY_SSD1306_WIDTH) break;
        if (c < 32 || c > 126) c = '?';
        const uint8_t *glyph = s_font5x7[c - 32];
        for (int col = 0; col < 5; col++) {
            for (int row = 0; row < 7; row++) {
                if (glyph[col] & (1 << row)) {
                    for (int dx = 0; dx < scale; dx++) {
                        for (int dy = 0; dy < scale; dy++) {
                            display_ssd1306_draw_pixel(cur_x + col * scale + dx, y + row * scale + dy, on);
                        }
                    }
                }
            }
        }
        cur_x += 6 * scale;
    }
}

void display_ssd1306_fill_rect(int x, int y, int w, int h, bool on)
{
    for (int i = x; i < x + w; i++) {
        for (int j = y; j < y + h; j++) {
            display_ssd1306_draw_pixel(i, j, on);
        }
    }
}

esp_err_t display_ssd1306_flush(void)
{
    if (s_panel_handle == NULL) {
        ESP_LOGE(TAG, "display_ssd1306_flush: Panel no inicializado");
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t ret = esp_lcd_panel_draw_bitmap(s_panel_handle, 0, 0, DISPLAY_SSD1306_WIDTH, DISPLAY_SSD1306_HEIGHT, s_oled_buf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error transmitiendo buffer vía I2C: %s", esp_err_to_name(ret));
    }
    return ret;
}

esp_err_t display_ssd1306_set_sleep(bool sleep)
{
    if (s_panel_handle == NULL) return ESP_ERR_INVALID_STATE;
    return esp_lcd_panel_disp_on_off(s_panel_handle, !sleep);
}

uint8_t display_ssd1306_get_active_addr(void)
{
    return s_active_addr;
}

bool display_ssd1306_is_ready(void)
{
    return s_is_ready;
}
