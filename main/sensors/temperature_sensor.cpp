#include "bunny.h"

/**
 * Temperature Sensor — Lectura de sensor analógico de temperatura
 *
 * Declaración tipada y estructurada de la capacidad de sensor con metadatos.
 */

BUNNY_SENSOR(temperature_sensor) {
    Bunny.sensor("temperature")
         .description("Lectura de temperatura ambiente en grados Celsius")
         .returns(NUMBER)
         .tag("environment")
         .tag("sensor")
         .build([]() -> double {
             return analog_read_mapped(34, -10.0, 60.0);
         });
}

