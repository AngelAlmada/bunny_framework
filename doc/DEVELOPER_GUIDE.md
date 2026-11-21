# Bunny SDK — Guía de Desarrollo (COMPLETA)

Documento técnico para desarrolladores que extienden o mantienen el framework Bunny.

Última actualización: 21 de abril de 2026.

**← [Volver al README](README.md)**

Términos clave: [GLOSARIO.md](GLOSARIO.md)

## Índice

1. [Paradigma de Desarrollo: Modo Directo vs Fluent](#paradigma-de-desarrollo-modo-directo-vs-fluent)
2. [Interfaces y DTOs en `main/types/`](#interfaces-y-dtos-en-maintypes)
3. [Vinculación Directa de Drivers con `BUNNY_BIND`](#vinculación-directa-de-drivers-con-bunny_bind)
4. [Sistema de Tipos](#sistema-de-tipos)
5. [Metadata Semántica](#metadata-semántica)
6. [Contratos Base de Capacidades](#contratos-base-de-capacidades)
7. [Fluent Builder API](#fluent-builder-api)
8. [Registro Central (Registry)](#registro-central-registry)
9. [Crear un Módulo de Capacidades](#crear-un-módulo-de-capacidades)
10. [Serialización JSON](#serialización-json)
11. [Protocolo de Comunicación](#protocolo-de-comunicación)
12. [Ejemplos Completos](#ejemplos-completos)
13. [Patrones y Anti-patrones](#patrones-y-anti-patrones)
14. [Cómo correr los tests de host](#cómo-correr-los-tests-de-host)
15. [Glosario de términos](#glosario-de-términos)

---

## Paradigma de Desarrollo: Modo Directo vs Fluent

Bunny Framework ofrece **dos niveles de abstracción**:

### 🚀 1. Modo Directo (Recomendado para la Mayoría de Módulos)
Elimina por completo las lambdas `[]` y la extracción manual de parámetros.

```cpp
#include "bunny.h"

// Sensor de 1 línea:
BUNNY_READ(temperature) {
    return analog_read_mapped(34, -10.0, 60.0);
}

// Acción directa con parámetro tipado:
BUNNY_ACTION(setFanState, const char* state) {
    pin_mode(15, OUTPUT);
    digital_write(15, strcmp(state, "ON") == 0 ? HIGH : LOW);
}

// Evento rápido:
BUNNY_TRIGGER(motionDetected);
```

---

## Interfaces y DTOs en `main/types/`

Inspirado en el desarrollo web moderno (TypeScript / OpenAPI), las estructuras de datos complejas se definen como DTOs en `main/types/`:

```cpp
// main/types/display_types.h
#pragma once

struct DrawTextPayload {
    const char* text;
    int x;
    int y;
};
```

Y se consumen directamente en los comandos:

```cpp
// main/commands/display_command.cpp
#include "bunny.h"
#include "types/display_types.h"

BUNNY_ACTION(drawText, DrawTextPayload p) {
    bunny::display::draw_text(p.text, p.x, p.y);
}
```

---

## Vinculación Directa de Drivers con `BUNNY_BIND`

Si la funcionalidad ya existe en un driver de hardware ([components/display](file:///c:/proyects/bunny_framework/components/display)), no es necesario crear funciones intermedias:

```cpp
// main/commands/display_command.cpp
#include "bunny.h"
#include "display.h"

BUNNY_BIND(fillScreen,    bunny::display::cmd_fill_screen);
BUNNY_BIND(drawText,      bunny::display::cmd_draw_text);
BUNNY_BIND(printText,     bunny::display::cmd_print_text);
BUNNY_BIND(setBrightness, bunny::display::cmd_set_brightness);
BUNNY_BIND(clearScreen,   bunny::display::cmd_clear_screen);
```

### 💡 Anotaciones Doxygen para Autocompletado del IDE
Al documentar tus drivers con Doxygen en sus headers `.h`, el IDE sugiere automáticamente el modo directo al programar:

```cpp
/**
 * @brief Dibuja texto en una posición específica.
 * @note ✨ Compatible directo: BUNNY_BIND(drawText, bunny::display::cmd_draw_text);
 */
void cmd_draw_text(const Params& params);
```

---


---

## Sistema de Tipos ([Type system](GLOSARIO.md#term-type-system))

**Archivo**: [`components/bunny/types/bunny_types.h`](../components/bunny/types/bunny_types.h)

### ¿Por qué un sistema de tipos?

Bunny necesita saber qué tipo de datos espera y devuelve cada capacidad para:

1. **Validación en el [motor de procesos](GLOSARIO.md#term-motor-procesos)**: Antes de enviar un comando, el motor de procesos valida que los parámetros coinciden con los tipos esperados.
2. **Documentación automática**: El [LLM](GLOSARIO.md#term-llm) o herramientas de generación saben exactamente qué esperar.
3. **[Serialización](GLOSARIO.md#term-serializacion) segura**: [JSON](GLOSARIO.md#term-json) permite cualquier tipo, pero nosotros queremos asegurarnos de conversiones correctas.
4. **Prevención de errores**: Si un sensor devuelve un NUMBER y el motor de procesos espera STRING, lo sabremos inmediatamente.

### Tipos definidos

Bunny define **5 tipos primitivos** que cubren el 99% de casos de uso en IoT:

```cpp
enum class Type : uint8_t {
    NUMBER  = 0,    // Números flotantes y enteros (double en C++)
    STRING  = 1,    // Cadenas de texto (const char* en C++)
    BOOLEAN = 2,    // Valores verdadero/falso
    OBJECT  = 3,    // Objetos JSON anidados (tratados como strings actualmente)
    ARRAY   = 4,    // Arreglos JSON (tratados como strings actualmente)
    VOID    = 5,    // Sin retorno (ej: comandos que no devuelven valor)
};
```

**Nota**: OBJECT y ARRAY se serializan como strings [JSON](GLOSARIO.md#term-json) en la [metadata](GLOSARIO.md#term-metadata-semantica), pero el [motor de procesos](GLOSARIO.md#term-motor-procesos) puede parsearlos según necesite.

### Alias globales para la Fluent API

Para que el código sea más legible, Bunny define alias globales (sin namespace) en el mismo archivo:

```cpp
static constexpr bunny::Type NUMBER  = bunny::Type::NUMBER;
static constexpr bunny::Type STRING  = bunny::Type::STRING;
static constexpr bunny::Type BOOLEAN = bunny::Type::BOOLEAN;
static constexpr bunny::Type OBJECT  = bunny::Type::OBJECT;
static constexpr bunny::Type ARRAY   = bunny::Type::ARRAY;
```

Esto permite escribir:

```cpp
// En lugar de:
Bunny.sensor("temp").returns(bunny::Type::NUMBER);

// Simplemente:
Bunny.sensor("temp").returns(NUMBER);
```

### Helper: type_name()

La función `type_name(Type t)` convierte el enum a string:

```cpp
inline const char* type_name(Type t) {
    switch (t) {
        case Type::NUMBER:  return "number";
        case Type::STRING:  return "string";
        case Type::BOOLEAN: return "boolean";
        case Type::OBJECT:  return "object";
        case Type::ARRAY:   return "array";
        case Type::VOID:    return "void";
        default:            return "unknown";
    }
}
```

Se usa internamente para serializar a [JSON](GLOSARIO.md#term-json) (ej: `"returns":"number"`).

### Ejemplo de uso

```cpp
// Sensor que devuelve un número (temperatura)
Bunny.sensor("temperature")
     .description("Room temperature in Celsius")
     .returns(NUMBER)  // <-- Tipo de retorno
     .build([]() -> double {
         return 23.5;
     });

// Comando que recibe un parámetro string
Bunny.command("setMode")
     .param("mode", STRING, "auto, manual, or standby")
     .execute([](const Params& p) {
         const char* mode = p.get_string("mode");
     });

// Comando sin retorno
Bunny.command("reset")
     .description("Soft reset device")
     .execute([](const Params& p) { /* no retorna nada */ });
```

---

## [Metadata Semántica](GLOSARIO.md#term-metadata-semantica)

**Archivo**: [`components/bunny/metadata/metadata.h`](../components/bunny/metadata/metadata.h)

### ¿Qué es la metadata y por qué es crítica?

La **metadata es el [contrato](GLOSARIO.md#term-contrato) semántico** que describe qué hace cada capacidad, qué parámetros acepta, qué retorna, y cómo se relaciona con otras capacidades.

Es crítica porque:

1. **El [motor de procesos](GLOSARIO.md#term-motor-procesos) no tiene el código**: El motor de procesos solo conoce lo que tú declaras en metadata.
2. **[LLM](GLOSARIO.md#term-llm) puede razonar sobre capacidades**: Si documentas bien, un modelo de lenguaje puede usar las capacidades automáticamente.
3. **[Validación estructurada](GLOSARIO.md#term-validacion-estructurada)**: Las herramientas pueden validar invocaciones contra la metadata.
4. **Generación de UI**: El motor de procesos puede generar interfaces automáticamente.
5. **Debugging**: Cuando algo falla, la metadata ayuda a entender qué salió mal.

### Estructura detallada

```cpp
struct ParamDef {
    const char* name;          // Nombre del parámetro: "state"
    Type        type;          // Tipo: STRING, NUMBER, etc.
    const char* description;   // Documentación: "ON or OFF"
    bool        required;      // ¿Es obligatorio? true = sí, false = opcional
};

struct Metadata {
    // Descripción de qué hace esta capacidad
    const char* description;
    // "Control the fan speed from 0 to 100%"

    // Tipo de datos que retorna (para sensores y comandos)
    Type        returns_type;
    // Type::NUMBER para sensores, Type::VOID para comandos sin retorno

    // Parámetros de entrada (si aplica)
    ParamDef    params[MAX_PARAMS];
    // Array de definiciones de parámetros
    size_t      param_count;
    // Cuántos parámetros realmente hay (0-8)

    // Etiquetas semánticas
    const char* tags[MAX_TAGS];
    // ["actuator", "climate", "fan"] - ayudan a categorizar
    size_t      tag_count;

    // Qué otras capacidades se ven afectadas
    const char* affects[MAX_AFFECTS];
    // ["fanSpeed", "fanState"] - cambiar esto afecta estas otras cosas
    size_t      affects_count;

    // Ejemplo práctico
    const char* example;
    // "{\"speed\": 75, \"rampTime\": 500}" - ayuda a entender uso
};
```

### Límites (todos configurables en el .h)

```cpp
static constexpr size_t MAX_CAPABILITIES = 32;     // Máximo 32 capacidades registradas en el Registry
static constexpr size_t MAX_PARAMS       = 8;      // Máximo 8 parámetros por capacidad
static constexpr size_t MAX_TAGS         = 8;      // Máximo 8 tags
static constexpr size_t MAX_AFFECTS      = 8;      // Máximo 8 afectaciones
```

Estos límites existen para:
- **ESP32 es memoria limitada**: No queremos arrays dinámicos en el arranque crítico.
- **Simplicidad**: Si necesitas más, probablemente necesitas refactorizar.
- **Previsibilidad**: Tamaños conocidos en compile-time.

#### Gestión estricta de límites y errores visibles

1. **Registry Lleno (`MAX_CAPABILITIES = 32`):**
   Si se intenta registrar más de 32 capacidades, `Registry::register_capability` emite un error con `ESP_LOGE("bunny_registry", "Registry full...")` y retorna `false`. Los builders (`SensorBuilder`, `CommandBuilder`, `EventBuilder`, `StateBuilder`) detectan este rechazo, liberan inmediatamente la memoria asignada con `delete cap` y retornan `nullptr`. El firmware o test no sufre memory leaks y el fallo queda claramente registrado en los logs del sistema.

2. **Límites de Parámetros, Tags y Afectaciones (`MAX_PARAMS`, `MAX_TAGS`, `MAX_AFFECTS`):**
   Si se encadenan más de 8 elementos en los builders (p. ej. un noveno `.param()`, `.tag()` o `.affects()`), los builders **no los ignoran en silencio**: emiten un log de error `ESP_LOGE("bunny_builder", ...)` con el nombre de la capacidad y el elemento descartado, truncando de manera segura el array al límite máximo permitido (8).

### Cómo rellenar metadata

#### Opción 1: Con [Builders](GLOSARIO.md#term-builder) (RECOMENDADO)

Bunny maneja todo automáticamente:

```cpp
Bunny.sensor("humidity")
     .description("Relative humidity percentage")
     .returns(NUMBER)
     .tag("climate")
     .tag("environment")
     .affects("climate_control")
     .example("Read: 65.3%")
     .build([]() -> double { return 65.3; });
```

#### Opción 2: Manual (si lo necesitas)

```cpp
// Crear metadata manualmente
Metadata meta{};
meta.description = "My custom sensor";
meta.returns_type = Type::NUMBER;

// Agregar parámetros
meta.params[0] = {"threshold", Type::NUMBER, "Alert threshold", true};
meta.param_count = 1;

// Agregar tags
meta.tags[0] = "custom";
meta.tags[1] = "monitoring";
meta.tag_count = 2;

// Agregar afectaciones
meta.affects[0] = "alertState";
meta.affects_count = 1;

// Ejemplo
meta.example = "threshold: 25";

// Luego crear la capacidad
auto sensor = SensorCapability("my_sensor", meta, []() { return 10.0; });
Registry::instance().register_capability(&sensor);
```

---

## Contratos Base de [Capacidades](GLOSARIO.md#term-capability)

**Archivo**: [`components/bunny/core/capability.h`](../components/bunny/core/capability.h)

### ¿Qué es un contrato base?

Un [contrato](GLOSARIO.md#term-contrato) base (interfaz) define la forma en que **todas** las capacidades se comportan, sin importar su tipo específico.

Piénsalo como un "acuerdo":
- Toda capacidad tiene un nombre.
- Toda capacidad tiene metadata.
- Toda capacidad sabe qué tipo es (sensor, command, etc.).
- Toda capacidad puede serializarse a JSON.

### ICapability - La interfaz madre

```cpp
class ICapability {
public:
    virtual ~ICapability() = default;

    // ¿Qué tipo de capacidad soy? (SENSOR, COMMAND, EVENT, STATE)
    virtual CapabilityKind  kind()     const = 0;

    // ¿Cómo me llamo?
    virtual const char*     name()     const = 0;

    // ¿Cuál es mi metadata?
    virtual const Metadata& metadata() const = 0;

    // ¿Cómo te digo quién soy en JSON?
    virtual size_t          serialize(char* buf, size_t len) const = 0;
};
```

Cada método virtual es puro (`= 0`), significando que **cada subclase DEBE implementarla**.

### CapabilityKind - Tipos de capacidades

```cpp
enum class CapabilityKind : uint8_t {
    SENSOR  = 0,    // Produce datos (lectura)
    COMMAND = 1,    // Ejecuta acciones (escritura)
    EVENT   = 2,    // Notifica sucesos (push)
    STATE   = 3,    // Almacena estado (read/write)
};
```

---

## [Fluent API](GLOSARIO.md#term-fluent-api) y [Builder](GLOSARIO.md#term-builder)

**Archivos**: [`components/bunny/builder/`](../components/bunny/builder/)

### ¿Qué es una Fluent API?

Es un **patrón de diseño** que permite encadenar llamadas de métodos para construir objetos de forma legible.

```cpp
// Con fluent API (muy legible):
Bunny.sensor("temperature")
     .description("Room temp")
     .returns(NUMBER)
     .tag("environment")
     .build([]() { return 25.0; });
```

### SensorBuilder — Declara sensores

Los sensores **producen datos**. Leen hardware y retornan un número.

```cpp
Bunny.sensor("battery_voltage")
     .description("Current battery voltage in volts")
     .returns(NUMBER)
     .tag("power")
     .example("Read: 3.7V")
     .build([]() -> double {
         int raw = adc_read(ADC_PIN_BATTERY);
         return (raw / 4095.0) * 4.2;
     });
```

### CommandBuilder — Declara comandos

Los comandos **ejecutan acciones**. Reciben parámetros del motor de procesos.

```cpp
Bunny.command("setFanSpeed")
     .description("Set fan speed 0-100%")
     .param("speed", NUMBER, "Target speed percentage (0-100)")
     .param("rampTime", NUMBER, "Ramp time in ms (optional)", false)
     .affects("fanSpeed")
     .tag("actuator")
     .example("{\"speed\": 75, \"rampTime\": 2000}")
     .execute([](const bunny::Params& p) {
         int speed = (int)p.get_number("speed");
         pwm_set(FAN_PIN, speed);
     });
```

#### Retorno de éxito / error en `.execute(...)`

El hook `.execute(...)` soporta callables que retornan `void` (éxito incondicional) o `bool` (validación en tiempo de ejecución):

- **Retorno `void`:** la acción se ejecuta y el framework responde con `status: "success"`.
- **Retorno `bool`:** si la acción retorna `false` (por ejemplo, valor semánticamente fuera de rango o rechazado por hardware), el framework detiene el flujo y responde inmediatamente al motor de procesos con un error estructurado `INVALID_PARAMS`.

```cpp
// Validación semántica en el hook execute:
Bunny.command("setFanState")
     .description("Enciende o apaga el relé")
     .param("state", STRING, "ON o OFF")
     .execute([](const bunny::Params& p) -> bool {
         const char* st = p.get_string("state");
         if (strcmp(st, "ON") != 0 && strcmp(st, "OFF") != 0) {
             return false; // Responderá INVALID_PARAMS al motor de procesos
         }
         apply_fan_state(st);
         return true; // Responderá RESPONSE con éxito
     });
```

### EventBuilder — Declara eventos

Los eventos **notifican al motor de procesos**. Se disparan cuando algo sucede.

```cpp
Bunny.event("motion_detected")
     .description("PIR sensor detected movement")
     .tag("sensor")
     .tag("security")
     .build([]() {
         gpio_set_level(LED_PIN, 1);  // Feedback local
         vTaskDelay(100 / portTICK_PERIOD_MS);
         gpio_set_level(LED_PIN, 0);
     });
```

### StateBuilder — Declara estado

El estado **almacena valores internos**. El motor de procesos puede leerlo mediante `getState:<name>` (REQUEST) y escribirlo mediante `setState:<name>` (COMMAND). Los comandos locales de hardware también pueden actualizarlo con `Bunny.set_state(name, value)`.

> [!IMPORTANT]
> **Contrato de Memoria en Setters:** El puntero `const char*` recibido en la función `set` solo es válido durante la ejecución de la llamada (proviene de buffers efímeros del deserializador JSON). El setter **debe copiar el valor** a un buffer propio con límite de tamaño (por ejemplo con `strncpy`), y nunca almacenar el puntero externo directamente.

```cpp
static char s_fan_state[8] = "OFF";

BUNNY_STATE(fanState) {
    Bunny.state("fanState", STRING)
         .description("Current fan state: ON or OFF")
         .tag("actuator")
         .build(
             []() -> const char* { return s_fan_state; },
             [](const char* v) {
                 if (v) {
                     strncpy(s_fan_state, v, sizeof(s_fan_state) - 1);
                     s_fan_state[sizeof(s_fan_state) - 1] = '\0';
                 }
             }
         );
}
```

#### Actualización de Estados desde Código de Aplicación

Para mantener sincronizado el estado cuando un comando local actúa sobre el hardware (o desde una ISR/tarea), utiliza `Bunny.set_state(...)` y `Bunny.get_state(...)`:

```cpp
static void cmd_set_fan_state(const char* state) {
    pin_mode(FAN_PIN, OUTPUT, "fan_relay");
    digital_write(FAN_PIN, strcmp(state, "ON") == 0 ? HIGH : LOW);
    
    // Sincronizar el estado del framework
    Bunny.set_state("fanState", state);
}
```

---

## Registro Central ([Registry](GLOSARIO.md#term-registry))

**Archivo**: [`components/bunny/registry/registry.h`](../components/bunny/registry/registry.h)

### ¿Por qué un Registry?

El [Registry](GLOSARIO.md#term-registry) es un **índice centralizado** que permite:
- Almacenar todas las capacidades (sensores, comandos, eventos, states).
- Buscar una capacidad por nombre y tipo.
- Serializar todo a JSON para enviar al motor de procesos.
- Despachar comandos a sus [hooks](GLOSARIO.md#term-hook) de ejecución.

Cuando el motor de procesos envía `setFanSpeed`, el Registry busca esa capacidad y la ejecuta.

### [Singleton](GLOSARIO.md#term-singleton) Pattern

```cpp
static Registry& instance() {
    static Registry s_instance;
    return s_instance;
}
```

Solo hay **una** instancia en toda la aplicación:

```cpp
Registry::instance().register_capability(cap);
Registry::instance().find("temperature", CapabilityKind::SENSOR);
```

---

## Crear un Módulo de Capacidades

Estructura recomendada:

```text
main/
├── sensors/
│   ├── temperature_sensor.h
│   └── temperature_sensor.cpp
├── commands/
├── events/
└── states/
```

### Header (.h)

```cpp
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void register_temperature_sensor();

#ifdef __cplusplus
}
#endif
```

### Implementación (.cpp)

```cpp
#include "temperature_sensor.h"
#include "bunny_sdk.h"

static double read_temperature_hw() {
    // TODO: hardware read aquí
    return 23.5;
}

void register_temperature_sensor() {
    Bunny.sensor("temperature")
         .description("Ambient temperature in Celsius")
         .returns(NUMBER)
         .tag("environment")
         .example("Read: 23.5")
         .build([]() -> double {
             return read_temperature_hw();
         });
}
```

### Integración en main

```c
#include "bunny.h"
#include "sensors/temperature_sensor.h"

void app_main(void) {
    bunny_begin();
    register_temperature_sensor();  // <-- Registra aquí
    bunny_load_modules();
    bunny_loop();
}
```

### Configuración de CMake (Requisito Obligatorio: `WHOLE_ARCHIVE`)

Cuando se utilizan las macros de auto-registro (`BUNNY_COMMAND`, `BUNNY_SENSOR`, `BUNNY_EVENT`, `BUNNY_STATE` y `BUNNY_BIND`), las capacidades se instancian e indexan automáticamente en el arranque mediante constructores estáticos (`internal::AutoRegistrar`).

En el sistema de construcción de ESP-IDF, cada componente (incluido `main`) se compila como una biblioteca estática (`libmain.a`). Por el comportamiento estándar del linker (`ld`), si los archivos objeto (`.o`) dentro de una biblioteca estática no contienen símbolos referenciados explícitamente desde `app_main`, el linker **descarta** esos archivos `.o` para optimizar tamaño, ignorando sus constructores estáticos y provocando que el manifiesto BCP se reporte vacío (`Capabilities registered: 0`).

Para forzar al linker a incluir todos los objetos y ejecutar sus constructores estáticos, **cualquier componente** que contenga módulos con macros `BUNNY_*` debe incluir la opción `WHOLE_ARCHIVE` en su `CMakeLists.txt`:

```cmake
file(GLOB_RECURSE APP_SOURCES
    "*.cpp"
    "*.c"
)

idf_component_register(
    SRCS
        ${APP_SOURCES}
    INCLUDE_DIRS
        "."
    REQUIRES
        bunny
        display
    WHOLE_ARCHIVE   # <-- OBLIGATORIO para auto-registro estático
)
```

Esto instruye a CMake/ESP-IDF a enlazar el componente con `-Wl,--whole-archive`, asegurando que todas las capacidades se inicialicen automáticamente sin necesidad de invocar funciones de registro manual desde `app_main`.

---

## [Serialización](GLOSARIO.md#term-serializacion) [JSON](GLOSARIO.md#term-json)

Bunny **no usa bibliotecas externas** para [JSON](GLOSARIO.md#term-json). Helper simple en [`components/bunny/utils/json_builder.h`](../components/bunny/utils/json_builder.h).

Cada capacidad implementa `serialize()` que genera su JSON:

```json
{
  "name": "temperature",
  "kind": "sensor",
  "description": "Ambient temperature in Celsius",
  "returns": "number",
  "tags": ["environment"],
  "example": "Read: 23.5"
}
```

El Registry combina todos en un [manifest de capacidades](GLOSARIO.md#term-manifest-capacidades):

```json
{
  "sensors": [...],
  "commands": [...],
  "events": [...],
  "states": [...]
}
```

### Robustez y Protección de Buffer en la Serialización

1. **Ruta rápida en Stack y Fallback en Heap (512 B / 4096 B):**
   Para capacidades habituales, la serialización individual utiliza un buffer en stack de 512 bytes sin costo de asignación dinámica. Si una capacidad contiene descripciones largas o múltiples parámetros y supera los 512 bytes, el serializador conmuta automáticamente a una reserva dinámica en heap de hasta 4096 bytes. Si excede los 4096 bytes, la capacidad es descartada emitiendo `ESP_LOGE`.

2. **Omisión limpia ante saturación del manifiesto:**
   El buffer global del manifiesto (`network.c`) tiene un tamaño asignado de 8192 bytes. Durante la construcción del JSON completo, si una capacidad no cabe en el espacio restante del buffer manteniendo un margen de seguridad para los cierres sintácticos (`]`, `}`), la capacidad se omite limpiamente registrando `ESP_LOGE`. La serialización resultante **nunca produce JSON malformado ni truncado**, garantizando siempre una estructura JSON válida (`{...}`).

3. **Escapado de caracteres especiales y nombres largos:**
   Todos los nombres de capacidad y campos textuales se procesan con `append_json_escaped`, soportando nombres de longitud arbitraria (>64 caracteres) y escapando comillas dobles (`\"`), barras invertidas (`\\`) y caracteres de control sin depender de buffers fijos intermedios (`tmp[64]`).

---

## Protocolo de Comunicación ([JSON](GLOSARIO.md#term-json) / [DSL](GLOSARIO.md#term-dsl))

Mensajes JSON esperados entre [motor de procesos](GLOSARIO.md#term-motor-procesos) y ESP32:

### Comando

**Motor de procesos → ESP32**:
```json
{"id": "req-001", "type": "command", "command": "setFanSpeed", "params": {"speed": 75}}
```

**ESP32 → Motor de procesos**:
```json
{"id": "req-001", "status": "ok", "result": null, "timestamp": 1234567890}
```

### Sensor

**Motor de procesos → ESP32**:
```json
{"id": "req-002", "type": "sensor", "sensor": "temperature"}
```

**ESP32 → Motor de procesos**:
```json
{"id": "req-002", "status": "ok", "value": 23.5, "timestamp": 1234567890}
```

### Evento (push)

**ESP32 → Motor de procesos**:
```json
{"event": "motion_detected", "timestamp": 1234567890, "data": {}}
```

---

## Ejemplos Completos

Ver archivos de ejemplo en [`main/`](../main/):
- [Sensor](../main/sensors/temperature_sensor.cpp)
- [Comando](../main/commands/fan_command.cpp)
- [Evento](../main/events/motion_event.cpp)
- [Estado](../main/states/fan_state.cpp)

---

## Patrones y Anti-patrones

### ✅ CORRECTO

```cpp
// Buena documentación
Bunny.command("setFanSpeed")
     .description("Set fan speed 0-100%, supports ramping")
     .param("speed", NUMBER, "Target speed (0-100)")
     .param("rampTime", NUMBER, "Ramp time ms (optional)", false)
     .affects("fanSpeed")
     .execute([](const Params& p) {
         // Solo hardware
         int speed = (int)p.get_number("speed");
         pwm_set(FAN_PIN, speed);
     });
```

### ❌ INCORRECTO

```cpp
// NUNCA: lógica de negocio
Bunny.command("checkTemperature")
     .execute([](const Params& p) {
         if (read_temp() > 30) {  // ← REGLA DE NEGOCIO!
             activate_fan();
         }
     });

// Correcto: separar
Bunny.sensor("temperature").build([](){ return read_temp(); });
Bunny.command("activateFan").execute([](const Params& p){ activate_fan(); });
```

---

## Build y Debug

```bash
# Compilar
idf.py build

# Monitorear
idf.py -p /dev/ttyUSB0 monitor

# Limpiar
idf.py fullclean
```

---

## Cómo correr los tests de host

Bunny Framework incluye una suite de tests unitarios y de integración de protocolo para host (Windows / Linux / macOS), que compila el código C++ real de `protocol/`, `runtime/`, `registry/` y `capabilities/` sin requerir hardware ESP32 ni la toolchain de ESP-IDF.

### Requisitos en Windows
- Compilador C++17: MSVC (`cl.exe` desde Visual Studio 2022 o Developer Command Prompt) o MinGW (`g++`).
- CMake 3.16+.
- Generador Ninja o Visual Studio Generators.

### Ejecución directa con CMake y CTest

Desde la raíz del repositorio, en una consola con el entorno del compilador cargado (por ejemplo, tras ejecutar `vcvarsall.bat x64` en Windows):

```bash
# 1. Configurar
cmake -S components/bunny/test/host -B build-host -G Ninja

# 2. Compilar
cmake --build build-host

# 3. Ejecutar suite de pruebas con CTest
ctest --test-dir build-host --output-on-failure
```

También es posible ejecutar el binario directamente para ver la salida detallada de cada test case:
```bash
./build-host/bunny_host_tests.exe
```

O utilizando el helper en Python:
```bash
python tools/run_host_tests.py
```

---

## Referencias

- [Bunny README](README.md)
- [ESP-IDF Docs](https://docs.espressif.com/projects/esp-idf/)

---

## Glosario de términos

Para definiciones rápidas de términos como [Fluent API](GLOSARIO.md#term-fluent-api), [DSL](GLOSARIO.md#term-dsl), [hooks](GLOSARIO.md#term-hook), [Registry](GLOSARIO.md#term-registry), [runtime](GLOSARIO.md#term-runtime) y otros conceptos usados en esta guía, consulta [GLOSARIO.md](GLOSARIO.md).
