#include "display.h"
#include "display_ssd1306.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "esp_log.h"

namespace bunny {
namespace display {

static const char* TAG = "display";

static const char* g_display_status = "ON";
static int g_brightness = 255;
static char g_last_text[128] = "Bunny OLED Ready";

static constexpr int PIN_SDA = 6;
static constexpr int PIN_SCL = 7;
static constexpr uint8_t I2C_ADDR = DISPLAY_SSD1306_DEFAULT_ADDR; // 0x3C

void init_hardware() {
    ESP_LOGI(TAG, "Inicializando pantalla OLED SSD1306 en SDA=GPIO%d, SCL=GPIO%d (Addr=0x%02X)...",
             PIN_SDA, PIN_SCL, I2C_ADDR);
    esp_err_t err = display_ssd1306_init(PIN_SDA, PIN_SCL, I2C_ADDR);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Fallo al inicializar display OLED: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Display OLED inicializado con exito.");
    }
}

const char* get_display_status() {
    return g_display_status;
}

void set_display_status(const char* value) {
    if (value == nullptr) return;
    if (strcmp(value, "ON") == 0 || strcmp(value, "OFF") == 0) {
        g_display_status = (strcmp(value, "ON") == 0) ? "ON" : "OFF";
        ESP_LOGI(TAG, "Display status: %s", g_display_status);
        display_ssd1306_set_sleep(strcmp(value, "OFF") == 0);
    }
}

const char* get_brightness() {
    static char buf[10];
    snprintf(buf, sizeof(buf), "%d", g_brightness);
    return buf;
}

void set_brightness(const char* value) {
    if (value == nullptr) return;
    int level = atoi(value);
    if (level >= 0 && level <= 255) {
        g_brightness = level;
        ESP_LOGI(TAG, "Brightness: %d", g_brightness);
    }
}

const char* get_last_text() {
    return g_last_text;
}

void set_last_text(const char* value) {
    if (value == nullptr) return;
    strncpy(g_last_text, value, sizeof(g_last_text) - 1);
    g_last_text[sizeof(g_last_text) - 1] = '\0';
    ESP_LOGI(TAG, "Last text: %s", g_last_text);
}

void cmd_fill_screen(const Params& params) {
    const char* color_name = params.get_string("color");
    if (color_name == nullptr) {
        ESP_LOGW(TAG, "fillScreen: falta parametro 'color'");
        return;
    }

    bool white = (strcmp(color_name, "white") == 0);
    ESP_LOGI(TAG, "Llenar pantalla con color: %s (white=%d)", color_name, white);
    display_ssd1306_fill(white);
    display_ssd1306_flush();
}

void cmd_draw_text(const Params& params) {
    const char* text = params.get_string("text");
    if (text == nullptr) {
        ESP_LOGW(TAG, "drawText: falta parametro 'text'");
        return;
    }

    int x = (int)params.get_number("x");
    int y = (int)params.get_number("y");

    set_last_text(text);
    ESP_LOGI(TAG, "Dibujar texto en (%d, %d): '%s'", x, y, text);
    display_ssd1306_draw_string(x, y, text, true);
    display_ssd1306_flush();
}

void cmd_print_text(const Params& params) {
    const char* text = params.get_string("text");
    if (text == nullptr) {
        ESP_LOGW(TAG, "printText: falta parametro 'text'");
        return;
    }

    bool clear = params.has("clear") ? (params.get_number("clear") != 0) : true;
    if (clear) {
        display_ssd1306_clear();
    }

    set_last_text(text);
    ESP_LOGI(TAG, "Imprimir texto: '%s' (clear=%d)", text, clear);
    display_ssd1306_draw_string(0, 10, text, true);
    display_ssd1306_flush();
}

void cmd_show_capture_feedback(const Params& params) {
    const char* label   = params.has("label")   ? params.get_string("label")   : nullptr;
    const char* subject = params.has("subject") ? params.get_string("subject") : nullptr;
    int count = params.has("count") ? (int)params.get_number("count") : 0;
    int total = params.has("total") ? (int)params.get_number("total") : 0;
    const char* cloud   = params.has("cloud")   ? params.get_string("cloud")   : nullptr;

    char line[32];

    display_ssd1306_clear();

    /* Encabezado invertido */
    display_ssd1306_fill_rect(0, 0, DISPLAY_SSD1306_WIDTH, 11, true);
    display_ssd1306_draw_string(4, 2, "FOTO CAPTURADA", false);

    /* Numero de foto en grande */
    snprintf(line, sizeof(line), "#%d", count);
    display_ssd1306_draw_string_scaled(4, 15, line, 2, true);

    /* Clase y sujeto */
    display_ssd1306_draw_string(4, 33, label ? label : "-", true);
    snprintf(line, sizeof(line), "Sujeto: %s", subject ? subject : "-");
    display_ssd1306_draw_string(4, 44, line, true);

    /* Pie: estado de Edge Impulse si viene, si no el total del dataset */
    display_ssd1306_fill_rect(0, 54, DISPLAY_SSD1306_WIDTH, 1, true);
    if (cloud != nullptr && cloud[0] != '\0') {
        /* La fuente es ASCII: cada secuencia UTF-8 (p. ej. el punto medio) se cambia por '-' */
        size_t o = 0;
        for (const unsigned char* c = (const unsigned char*)cloud; *c && o < sizeof(line) - 1; c++) {
            if (*c < 0x80) {
                line[o++] = (char)*c;
            } else if ((*c & 0xC0) != 0x80) {
                line[o++] = '-';
            }
        }
        line[o] = '\0';
    } else {
        snprintf(line, sizeof(line), "Dataset: %d fotos", total);
    }
    display_ssd1306_draw_string(4, 57, line, true);

    display_ssd1306_flush();

    snprintf(line, sizeof(line), "Foto #%d", count);
    set_last_text(line);
    ESP_LOGI(TAG, "Feedback de captura: #%d clase=%s sujeto=%s total=%d",
             count, label ? label : "-", subject ? subject : "-", total);
}

void cmd_set_brightness(const Params& params) {
    int level = (int)params.get_number("level");
    if (level < 0 || level > 255) {
        ESP_LOGW(TAG, "setBrightness: nivel invalido %d", level);
        return;
    }
    char buf[10];
    snprintf(buf, sizeof(buf), "%d", level);
    set_brightness(buf);
}

void cmd_draw_pixel(const Params& params) {
    int x = (int)params.get_number("x");
    int y = (int)params.get_number("y");
    const char* color_name = params.has("color") ? params.get_string("color") : "white";
    bool on = (strcmp(color_name, "black") != 0);

    display_ssd1306_draw_pixel(x, y, on);
    display_ssd1306_flush();
    ESP_LOGI(TAG, "Dibujar pixel en (%d, %d, on=%d)", x, y, on);
}

void cmd_clear_screen(const Params& params) {
    (void)params;
    display_ssd1306_clear();
    display_ssd1306_flush();
    set_last_text("");
    ESP_LOGI(TAG, "Pantalla borrada");
}

} // namespace display
} // namespace bunny
