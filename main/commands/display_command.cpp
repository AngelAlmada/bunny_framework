#include "bunny.h"
#include "display.h"

BUNNY_COMMAND(display_commands) {
    Bunny.bind({
        .name        = "fillScreen",
        .action      = bunny::display::cmd_fill_screen,
        .description = "Llena toda la pantalla con un color solido (black, white, red, blue, green...)",
        .params      = { { STRING, "color", "Color de relleno (black, white, red, blue, green...)" } },
        .affects     = { "lastText" },
        .tags        = { "display" },
        .returns     = VOID
    });

    Bunny.bind({
        .name        = "drawText",
        .action      = bunny::display::cmd_draw_text,
        .description = "Dibuja texto en coordenadas exactas de pixeles (text, x, y)",
        .params      = { 
            { STRING, "text", "Texto a dibujar" }, 
            { NUMBER, "x",    "Coordenada X (0-239)" }, 
            { NUMBER, "y",    "Coordenada Y (0-319)" } 
        },
        .affects     = { "lastText" },
        .tags        = { "display" },
        .returns     = VOID
    });

    Bunny.bind({
        .name        = "showCaptureFeedback",
        .action      = bunny::display::cmd_show_capture_feedback,
        .description = "Muestra una tarjeta de 'foto capturada' enviada por el servidor de captura de PosturAI",
        .params      = {
            { STRING, "label",   "Clase de postura de la foto (ej. optima, tension_cervical)" },
            { STRING, "subject", "Sujeto fotografiado" },
            { NUMBER, "count",   "Numero de fotos de esa clase" },
            { NUMBER, "total",   "Total de fotos en el dataset" },
            { STRING, "cloud",   "Estado de Edge Impulse para el pie (opcional)", false }
        },
        .affects     = { "lastText" },
        .tags        = { "display", "posturai" },
        .returns     = VOID
    });
}
