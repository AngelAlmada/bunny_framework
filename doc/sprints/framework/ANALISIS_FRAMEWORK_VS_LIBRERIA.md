# Análisis — ¿Bunny es un framework o una librería?

**Fecha:** 2026-11-20  
**Alcance:** `components/bunny/`, `main/`, `components/display/`, CLI `bunny`, `doc/FRAMEWORK_VS_LIBRARY.md`  
**Veredicto:** **Framework** (de runtime y comunicación), con fugas de inversión de control en la capa de hardware.

---

## 1. Resumen ejecutivo

El criterio decisivo para distinguir un framework de una librería es la **Inversión de Control (IoC)**: en una librería el código del usuario llama a la librería; en un framework, el framework llama al código del usuario dentro de un flujo que él define.

Bunny cumple ese criterio en la red, el protocolo, el registro y el despacho de capacidades. No lo cumple en la inicialización del hardware, donde el control regresa al usuario, y además tiene una capa de abstracción de plataforma que todavía no está implementada.

En una frase: Bunny es un framework para dispositivos distribuidos, pero del lado del hardware todavía se usa como librería.

---

## 2. Evidencias a favor de "framework"

| # | Evidencia | Ubicación | Por qué indica framework |
|---|---|---|---|
| E1 | Ciclo de vida controlado: `begin()` → `load_modules()` → `loop()` | `components/bunny/bunny_sdk.cpp` | El framework inicializa configuración, WiFi, descubrimiento UDP y servidor WebSocket. `loop()` nunca regresa y se queda con el hilo principal. |
| E2 | Auto-registro de módulos por constructores estáticos | `bunny_sdk.h` (macros `BUNNY_COMMAND/SENSOR/EVENT/STATE`, `AutoRegistrar`) + `main/CMakeLists.txt` (`GLOB_RECURSE` + `WHOLE_ARCHIVE`) | El usuario no invoca su módulo: basta con que el archivo exista. El framework lo descubre y lo ejecuta. |
| E3 | Despacho de llamadas hacia el código del usuario | `components/bunny/runtime/dispatcher.cpp` | Ante un mensaje BCP, el dispatcher valida los parámetros contra la metadata declarada y luego invoca la acción del usuario. Es el principio de Hollywood: "no nos llames, nosotros te llamamos". |
| E4 | Modelo de dominio impuesto | `capabilities/`, `builder/`, `metadata/` | Todo se expresa como una de 4 capacidades (sensor, command, event, state) con metadata (descripción, params, `affects`, tags). |
| E5 | Protocolo propio y manifiesto automático | `protocol/` (BCP, envelope, dedup), `registry.cpp::serialize_capabilities` | El contrato hacia el motor de procesos lo genera el framework, no el usuario. |
| E6 | Convenciones de proyecto y configuración | `config/device.json` leído en CMake; carpetas `main/commands`, `sensors`, `events`, `states` | La estructura y la configuración están definidas por el framework. |
| E7 | Herramientas propias | `bunny` (CLI): `create_project`, `generate_component`, `destroy_component`, `install`, `monitor` | El scaffolding y el flujo de build y flash son propios de un framework. |

**Contraste:** una librería equivalente expondría funciones como `bunny_ws_send()` o `bunny_parse_bcp()` y dejaría al usuario decidir cuándo llamarlas. En Bunny no es posible usarlo sin aceptar su esqueleto.

---

## 3. Hallazgos: dónde se debilita el carácter de framework

### H1 — No existe hook de inicialización de hardware (severidad: **Alta**, bug funcional)

- `main/events/motion_event.cpp:17` define `init_motion_sensor()`, que conecta la interrupción del PIR (GPIO 4).
- **Esa función no se llama en ninguna parte del proyecto.**
- Consecuencia: el evento `motion_detected` aparece en el manifiesto de capacidades, pero nunca se emite. El motor de procesos ve una capacidad que en la práctica no funciona.
- Causa raíz: los builders (`SensorBuilder`, `EventBuilder`, etc.) no ofrecen un punto de extensión para la inicialización del hardware, así que el usuario tiene que cablearla a mano.

### H2 — El usuario inicializa hardware manualmente en `app_main` (severidad: **Media**)

- `main/bunny_framework.cpp` llama a `bunny::display::init_hardware()` entre `bunny_begin()` y `bunny_load_modules()`.
- Es el mismo problema que H1: el control vuelve al usuario, y cada periférico nuevo obliga a editar `app_main`.

### H3 — `app_main` pertenece al usuario (severidad: **Media**)

- El usuario escribe la secuencia `bunny_begin()` → `bunny_load_modules()` → `bunny_loop()`.
- Nada impide alterar el orden, omitir un paso o meter lógica bloqueante en medio.
- Referentes como Arduino (`setup()/loop()`) o ESPHome definen el punto de entrada ellos mismos y dejan al usuario solo los módulos.

### H4 — La capa de plataforma son solo stubs (severidad: **Media**)

- `platform/esp32/platform_esp32.c`, `platform/mock/platform_mock.c` y `core/core.c` contienen únicamente `TODO` y **no están incluidos en `components/bunny/CMakeLists.txt`**.
- `platform/esp32/bunny_gpio.cpp` usa ESP-IDF directamente.
- Consecuencia: no hay portabilidad ni forma de probar el runtime sin hardware (el mock no se usa).

### H5 — La documentación no refleja el código actual (severidad: **Baja**)

- `doc/FRAMEWORK_VS_LIBRARY.md` usa como evidencia principal un `app_main` con llamadas `register_temperature_sensor()`, `register_fan_command()`, etc.
- Ese registro manual es justamente el estilo de librería que las macros `BUNNY_*` ya reemplazaron. El argumento real (E2) es más fuerte que el documentado.

### H6 — Credenciales embebidas en el binario (severidad: **Media**, seguridad)

- `components/bunny/CMakeLists.txt` pasa `BUNNY_WIFI_SSID`, `BUNNY_WIFI_PASSWORD` y `BUNNY_SECURITY_AUTH_TOKEN` como `target_compile_definitions`.
- Quedan en texto plano dentro del firmware y se pueden extraer con `strings` sobre el `.bin`.
- No afecta la clasificación framework/librería, pero es un hallazgo relevante del análisis.

---

## 4. Matriz de evaluación

| Criterio | Estado | Hallazgo |
|---|---|---|
| Inversión de control en red, protocolo y despacho | Fuerte | E1, E3 |
| Registro automático de extensiones | Fuerte | E2 |
| Modelo de dominio y contrato propios | Fuerte | E4, E5 |
| Herramientas (CLI, scaffolding, configuración) | Bueno | E6, E7 |
| Hooks de ciclo de vida para hardware | Ausente | H1, H2 |
| Punto de entrada controlado por el framework | Parcial | H3 |
| Abstracción de plataforma | Solo stubs | H4 |
| Documentación coherente con el código | Desactualizada | H5 |

---

## 5. Recomendaciones

| Prioridad | Acción | Resuelve |
|---|---|---|
| P1 | Añadir un hook de inicialización a los builders (p. ej. `.on_init([]{ ... })`) o una macro `BUNNY_INIT(name)` que el framework ejecute dentro de `load_modules()`, después del registro. | H1, H2 |
| P1 | Corregir `motion_event.cpp` para que la interrupción se configure mediante ese hook. | H1 |
| P2 | Proveer `app_main` desde el componente `bunny` (débil u opcional, con `CONFIG_BUNNY_PROVIDE_APP_MAIN`) para que el usuario solo escriba módulos. | H3 |
| P2 | Implementar la interfaz de plataforma (GPIO, ADC, tiempo) y conectar `bunny_gpio.cpp` a ella. Habilitar el mock para pruebas en host. | H4 |
| P3 | Actualizar `doc/FRAMEWORK_VS_LIBRARY.md` con las macros `BUNNY_*` y el dispatcher como evidencias principales. | H5 |
| P2 | Mover las credenciales a NVS (provisionamiento en tiempo de ejecución) en lugar de definiciones de compilación. | H6 |

---

## 6. Conclusión

Bunny **sí es un framework**: define el ciclo de vida, descubre las extensiones del usuario, las invoca a través de su dispatcher e impone un contrato de capacidades con protocolo y herramientas propias.

Su madurez como framework está limitada por la falta de hooks para el hardware: hoy, el código que toca periféricos (display, interrupciones) vive fuera del control del framework, y en el caso del sensor de movimiento eso produce una capacidad anunciada que no funciona. Cerrar H1 y H2 es el cambio con mayor impacto para respaldar la tesis de que Bunny es un framework completo.
