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
}

