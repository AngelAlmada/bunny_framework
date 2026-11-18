#pragma once

/**
 * Display Interfaces & DTOs (Data Transfer Objects)
 * 
 * Defines structured payload types for display actions.
 */

namespace bunny {
namespace display {

/**
 * DTO para dibujar texto en coordenadas de pantalla.
 */
struct DrawTextPayload {
    const char* text{""};
    int x{0};
    int y{0};
};

/**
 * DTO para impresión con auto-wrap y opciones.
 */
struct PrintTextPayload {
    const char* text{""};
    int size{2};          ///< Tamaño de fuente (1 a 5, por defecto 2)
    bool clear{true};     ///< Limpiar pantalla antes de imprimir
};

} // namespace display
} // namespace bunny
