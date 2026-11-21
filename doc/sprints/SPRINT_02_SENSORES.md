# Sprint 02 — Sensores y validación de hardware de entrada

> **Origen:** revisión de S01-05 (2026-11-20). El sensor de movimiento quedó implementado en código, pero **no hay ningún sensor conectado** a la placa, así que su validación física se trasladó aquí. Este sprint agrupa todo el trabajo de sensores: lo que se puede hacer ya sin hardware y lo que espera a que se conecte cada sensor.
> **Ejecutor:** agente de IA (Gemini / Antigravity).
> **Revisor:** humano (Angel) o un agente revisor distinto al ejecutor.
> **Regla de oro:** **un ticket a la vez**. No se empieza el siguiente hasta que el anterior esté `APROBADO`.

---

## 0. Instrucciones para el agente

### 0.1 Reglas heredadas
Aplican **sin cambios** las secciones 0 (instrucciones), 3 (plantilla del reporte) y 4 (cómo se revisa) de [`SPRINT_01_ESTABILIZACION.md`](SPRINT_01_ESTABILIZACION.md). Los reportes de este sprint van en `doc/sprints/reportes/S02-XX.md` y las ramas se llaman `sprint02/S02-XX-<slug>`.

### 0.2 Reglas aprendidas en el Sprint 01 (obligatorias)
1. **Nunca edites ni borres las secciones del revisor** en un reporte. Solo agregas contenido **al final** (`## Ronda N de correcciones`).
2. **Flashea antes de probar en hardware** y pega como primera evidencia las líneas de arranque del monitor serie: `App version`, `Compile time` y `Capabilities registered: N`. Una prueba hecha con un firmware anterior no cuenta.
3. **Salida cruda, no resúmenes.** Pega la salida tal como la imprime el comando o el monitor serie.
4. **"Sí" solo con evidencia.** Un criterio que depende de hardware no conectado se marca `Pendiente HW`, nunca "Sí" por lectura de código. Un emulador o mock en Python no valida el firmware.
5. **No commitees archivos que solo cambiaron en los fines de línea** (CRLF/LF). Compruébalo con `git diff --ignore-cr-at-eol --stat`.
6. **No escribas tokens reales** en los reportes.
7. Si un cambio necesario toca archivos fuera del alcance, decláralo en "Decisiones de diseño" con la alternativa descartada.

### 0.3 Precondiciones del sprint
- El Sprint 01 debe tener **S01-06 (tests de host)** en `APROBADO` antes de empezar cualquier ticket que modifique `runtime/` o `protocol/` (S02-03 y S02-05), para que existan pruebas automáticas que los cubran.
- Cada ticket indica en **"Hardware requerido"** qué debe estar conectado. Si no lo está, el ticket no se puede tomar: el agente lo deja en `BLOQUEADO` con el motivo `Hardware no conectado`.

### 0.4 Inventario de pines actual (`main/`)
| GPIO | Uso en el firmware | Dirección | Hardware conectado hoy |
|---|---|---|---|
| 4 | `motion_detected` (`motion_event.cpp`), `INPUT_PULLUP`, `FALLING`, debounce 50 ms | Entrada | **No** |
| 34 | `temperature` (`temperature_sensor.cpp`), ADC1, `analog_read_mapped(34, -10, 60)` | Entrada analógica | **No** |
| 15 | Relé del ventilador (`fan_state.cpp`) | Salida | Por confirmar |
| 18 | Motor PWM (`motores_command.cpp`) | Salida | Por confirmar |
| 21 / 22 | OLED SSD1306 I2C (SDA / SCL) | Bus | Sí |

---

## 1. Tablero de estado

Estados: `PENDIENTE` → `EN_PROGRESO` → `EN_REVISION` → `APROBADO` | `CAMBIOS_SOLICITADOS` | `BLOQUEADO`.

| ID | Título | Prioridad | Depende de | Hardware requerido | Estado |
|---|---|---|---|---|---|
| S02-01 | Simular eventos y lecturas de sensores sin hardware | Alta | — | Ninguno | PENDIENTE |
| S02-02 | Robustecer `attach_interrupt()` (dirección, pull, reserva y concurrencia) | Alta | — | Ninguno (un cable a GND opcional) | PENDIENTE |
| S02-03 | Lecturas de sensor con error explícito (`SENSOR_UNAVAILABLE`) | Alta | S01-06 | Ninguno | PENDIENTE |
| S02-04 | Documentar el patrón de módulos con hardware y el cableado | Media | S02-02 | Ninguno | PENDIENTE |
| S02-05 | Eventos con datos | Media | S01-06, S02-01 | Ninguno | PENDIENTE |
| S02-06 | Validar `motion_detected` en hardware y decidir el flanco | Alta | S02-02 | Sensor PIR o contacto en GPIO 4 | PENDIENTE |
| S02-07 | Definir, cablear y calibrar el sensor de temperatura | Alta | S02-03 | Sensor de temperatura en GPIO 34 | PENDIENTE |

> Orden sugerido: primero lo que se puede hacer **sin hardware** (S02-01 a S02-05), para que cuando se conecte cada sensor solo falte validarlo (S02-06, S02-07).

---

## 2. Tickets

### S02-01 — Simular eventos y lecturas de sensores sin hardware

**Contexto.** Hoy no hay sensores conectados. El camino completo de un evento (interrupción → `bunny_gpio_task` → `Bunny.emit()` → `bunny_protocol_emit_event()` → WebSocket) y el de una lectura de sensor solo se pueden ejercitar con hardware. Eso impide validar el protocolo, el motor de procesos y las herramientas (`bcp_client.py`, `bunny_server.py`, `bunny_gui.py`).

**Objetivo.** Poder disparar cualquier evento registrado y fijar el valor de cualquier sensor **desde el motor**, solo en compilaciones de desarrollo, sin tocar el código de los módulos de `main/`.

**Diseño propuesto (si propones otro, justifícalo en el plan):**
- Opción de configuración `debug.simulation_enabled` en `device.json` (por defecto `false`), leída igual que los demás campos.
- Con la opción activa, el dispatcher acepta dos `COMMAND` reservados:
  - `debug:emitEvent` con `params: { "event": "<nombre>" }` → llama a `Bunny.emit(<nombre>)`. Evento inexistente → `UNKNOWN_METHOD`.
  - `debug:setSensor` con `params: { "sensor": "<nombre>", "value": <número> | null }` → a partir de ahí `<sensor>` devuelve ese valor en lugar de leer el hardware; `null` quita la simulación.
- Con la opción inactiva, ambos métodos responden `UNKNOWN_METHOD` y **no aparecen en el manifiesto**.
- Al arrancar con la simulación activa, `ESP_LOGW("SIMULATION ENABLED: debug commands active")`.

**Alcance.** `runtime/dispatcher.*`, `capabilities/sensor_capability.*`, `config/config.c/.h`, `components/bunny/CMakeLists.txt`, `config/device.example.json`, `tools/bcp_client.py` (opciones `--emit-event` y `--set-sensor`), `doc/BCP_SPECIFICATION.md`, `doc/DEVELOPER_GUIDE.md`.

**Fuera de alcance.** Simular interrupciones a nivel de GPIO. Cambiar el formato de los eventos (S02-05).

**Criterios de aceptación.**
- [ ] Con la simulación activa, `debug:emitEvent` con `motion_detected` hace llegar un `EVENT motion_detected` a `bcp_client.py`.
- [ ] `debug:setSensor temperature 23.5` → un `REQUEST temperature` posterior devuelve `23.5`; con `null` vuelve a leer el ADC.
- [ ] Con la simulación inactiva, ambos métodos responden `UNKNOWN_METHOD` y no aparecen en el manifiesto.
- [ ] Evento o sensor inexistente → `UNKNOWN_METHOD`; `value` no numérico → `INVALID_PARAMS`.
- [ ] El warning de simulación aparece en el arranque cuando está activa.
- [ ] La especificación documenta los métodos `debug:*` y advierte que no deben habilitarse en producción.

---

### S02-02 — Robustecer `attach_interrupt()`

**Contexto (hallazgo de S01-05).** En `components/bunny/platform/esp32/bunny_gpio.cpp`, `attach_interrupt()`:
- solo llama a `gpio_set_intr_type()` y `gpio_isr_handler_add()`: **no configura el pin como entrada ni su pull**, y depende de que el módulo llame antes a `pin_mode()`;
- no reserva el pin en `PinRegistry`, así que dos módulos pueden usar el mismo GPIO sin aviso;
- guarda callbacks, tiempos de debounce y últimos disparos en tres `std::map` que se leen en `bunny_gpio_task` y se escriben desde otras tareas sin lock;
- si la cola de eventos se llena, `xQueueSendFromISR` descarta el evento sin registro.

**Objetivo.** Que registrar una interrupción deje el pin en un estado conocido y seguro, y que los conflictos de pines se detecten.

**Alcance.** `platform/esp32/bunny_gpio.cpp`, `include/bunny_gpio.h`, `main/events/motion_event.cpp` (solo para adaptarlo a la nueva firma si cambia), `doc/GPIO_GUIDE.md`.

**Requisitos.**
- `attach_interrupt()` acepta un parámetro de pull (`Pull::UP`, `Pull::DOWN`, `Pull::NONE`) con un valor por defecto compatible con el comportamiento actual, configura el pin como entrada y lo reserva en `PinRegistry`. Las llamadas existentes deben compilar sin cambios.
- Usar un pin ya reservado por otro módulo → `ESP_LOGE` con el pin y ambos dueños, y `attach_interrupt()` devuelve `false`.
- Proteger los mapas compartidos con un mutex o pasarlos a arreglos fijos indexados por GPIO.
- Contar los eventos descartados por cola llena y mostrarlos en el log de `bunny_gpio_task`.

**Criterios de aceptación.**
- [ ] `idf.py build` sin warnings nuevos; `main/` compila sin cambios (o con el cambio mínimo justificado).
- [ ] En el arranque, el log muestra el pin 4 configurado como entrada con el pull indicado.
- [ ] Un segundo `attach_interrupt()` o `pin_mode()` sobre el GPIO 4 desde otro módulo produce el `ESP_LOGE` de conflicto (prueba temporal, retirada después).
- [ ] `GPIO_GUIDE.md` documenta la nueva firma y el comportamiento ante conflictos.

**Prueba física opcional (si hay un cable):** tocar GPIO 4 con GND una vez con el motor conectado → 1 `EVENT`.

---

### S02-03 — Lecturas de sensor con error explícito

**Contexto.** `SensorReadFn` es `std::function<double()>`: un sensor no puede indicar que falló. Hoy el GPIO 34 no tiene nada conectado y `temperature` devuelve un número basado en ruido del ADC, sin ninguna señal de que la lectura no es válida. El motor de procesos no puede distinguir una lectura real de una de un sensor ausente.

**Objetivo.** Que un sensor pueda informar "lectura no disponible" y que el motor reciba un error claro en lugar de un número falso.

**Diseño propuesto.** Igual que en S01-04 con `execute`: aceptar en `SensorBuilder::build` lambdas que devuelvan `double` (siempre válidas, compatibilidad total) o `std::optional<double>` (vacío = no disponible). Una lectura no disponible responde `ERROR` con código `SENSOR_UNAVAILABLE`, categoría `hardware` y `retryable: true`.

**Alcance.** `capabilities/sensor_capability.*`, `builder/sensor_builder.h`, `runtime/dispatcher.cpp`, `bunny_sdk.*` (`Bunny.read()`), tests de host, `doc/BCP_SPECIFICATION.md`, `doc/DEVELOPER_GUIDE.md`.

**Criterios de aceptación.**
- [ ] Los sensores existentes (lambdas `-> double`) compilan y se comportan igual.
- [ ] Un sensor que devuelve `std::nullopt` produce `SENSOR_UNAVAILABLE` (test de host y, con S02-01, prueba en placa).
- [ ] La especificación documenta el código de error y cuándo es reintentable.
- [ ] Prueba de compilación con una lambda de cada tipo (temporal, retirada después).

---

### S02-04 — Documentar el patrón de módulos con hardware y el cableado

**Contexto.** Desde S01-05, el cuerpo de un `BUNNY_EVENT` (o `BUNNY_SENSOR`, etc.) declara la capacidad **e** inicializa el hardware del módulo. Ese patrón no está documentado, y tampoco hay un documento con el cableado esperado de cada pin de `main/`.

**Alcance.** `doc/DEVELOPER_GUIDE.md`, nuevo `doc/HARDWARE_WIRING.md`.

**Criterios de aceptación.**
- [ ] `DEVELOPER_GUIDE.md` explica que el cuerpo de las macros `BUNNY_*` se ejecuta en `load_modules()` (antes del WiFi y del motor), que ahí se inicializa el hardware del módulo y qué **no** se debe hacer ahí (bloquear, esperar red, emitir eventos).
- [ ] `HARDWARE_WIRING.md` tiene la tabla de pines de la sección 0.4 con: sensor o actuador esperado, nivel lógico (3.3 V), pull, flanco y advertencias (p. ej. no conectar salidas de 5 V a GPIO sin divisor; GPIO 34–39 son solo entrada y sin pull interno).

---

### S02-05 — Eventos con datos

**Contexto.** `EventCapability::emit()` siempre llama a `bunny_protocol_emit_event(_name, "{}")`: un evento no puede llevar datos (p. ej. qué zona detectó movimiento, o el valor que cruzó un umbral).

**Objetivo.** `Bunny.emit("nombre", datos)` con datos tipados, y que el manifiesto declare qué datos trae cada evento.

**Alcance.** `capabilities/event_capability.*`, `builder/event_builder.h`, `bunny_sdk.*`, `protocol/protocol.cpp`, tests de host, `doc/BCP_SPECIFICATION.md`, `doc/DEVELOPER_GUIDE.md`.

**Requisitos.** Construir el JSON con ArduinoJson (nunca con `snprintf`). `Bunny.emit("nombre")` sin datos debe seguir funcionando igual. Mantener la emisión segura desde `bunny_gpio_task`.

**Criterios de aceptación.**
- [ ] `Bunny.emit("motion_detected")` produce el mismo mensaje que hoy (comparación byte a byte del JSON, sin contar `messageId` ni `timestamp`).
- [ ] Un evento con datos llega a `bcp_client.py` con `payload.data` correcto (vía `debug:emitEvent` de S02-01 o un test de host).
- [ ] El manifiesto declara los campos de datos de cada evento.

---

### S02-06 — Validar `motion_detected` en hardware y decidir el flanco

> **Viene de S01-05.** El código quedó aprobado en el Sprint 01; sus criterios físicos (1 y 2) se trasladaron aquí. Ver la sección "Revisión — Ronda 1" de `doc/sprints/reportes/S01-05.md`.

**Hardware requerido.** Un sensor en GPIO 4. Antes de empezar, el humano indica cuál es (modelo y tipo de salida).

**Decisión de flanco (la toma el humano antes del ticket):**
- **PIR con salida activa en alto** (HC-SR501, RCWL-0516, AM312…): `RISING` con `INPUT_PULLDOWN` (o `INPUT` si el módulo maneja la línea en push-pull). Con el `FALLING` actual, el evento llega cuando el movimiento **termina**.
- **Contacto a GND, open-collector o barrera NC:** se queda `FALLING` con `INPUT_PULLUP`.

**Alcance.** `main/events/motion_event.cpp`, `doc/HARDWARE_WIRING.md`, ficha y criterios de S01-05 si cambia el flanco.

**Criterios de aceptación.**
- [ ] Con el motor conectado, **una detección real** (o un toque firme a GND) produce **1** `EVENT motion_detected` en `bcp_client.py`. Salida cruda del cliente y del monitor serie.
- [ ] **Cinco detecciones separadas → 5 eventos.** (El debounce descarta los flancos de los 50 ms siguientes a cada evento aceptado: rozar el cable de forma continua sí genera varios eventos y no es un fallo.)
- [ ] Sin motor conectado, una detección produce solo `EVENT not sent: websocket session is not active` y ningún otro error.
- [ ] Con un PIR: el evento llega al **inicio** del movimiento, no al final (anotar el retardo observado).
- [ ] `HARDWARE_WIRING.md` documenta el sensor, el cableado, el pull y el flanco elegidos.

---

### S02-07 — Definir, cablear y calibrar el sensor de temperatura

**Contexto.** `main/sensors/temperature_sensor.cpp` devuelve `analog_read_mapped(34, -10.0, 60.0)`: una recta de 0–100 % del ADC a −10…60 °C. No corresponde a ningún sensor real. Además `analog_read_percent()` usa el valor crudo del ADC (`ADC_ATTEN_DB_12`) **sin calibración** (`esp_adc_cali`), y el ADC del ESP32 no es lineal, sobre todo en los extremos.

**Hardware requerido.** Un sensor de temperatura conectado. El humano elige el modelo antes del ticket (p. ej. LM35 o TMP36 analógicos en GPIO 34, termistor NTC con divisor, o DS18B20 digital, que usaría otro pin y otro driver).

**Alcance.** `main/sensors/temperature_sensor.cpp`, `platform/esp32/bunny_gpio.cpp` (calibración del ADC), `include/bunny_gpio.h` (p. ej. `analog_read_mv()`), `doc/HARDWARE_WIRING.md`, `doc/GPIO_GUIDE.md`.

**Criterios de aceptación.**
- [ ] El firmware usa la fórmula de conversión del sensor elegido (citada de su hoja de datos), sobre milivoltios calibrados con `esp_adc_cali`.
- [ ] Varias muestras promediadas; documentar cuántas y por qué.
- [ ] Comparación con un termómetro de referencia en al menos 2 temperaturas distintas (ambiente y una más fría o más caliente): tabla con lectura del sensor, referencia y error. Error documentado y aceptado por el humano.
- [ ] Con el sensor desconectado, la lectura produce `SENSOR_UNAVAILABLE` (requiere S02-03), no un número falso. Documentar el criterio usado para detectarlo (p. ej. tensión fuera del rango posible del sensor).
- [ ] `HARDWARE_WIRING.md` documenta el cableado y la alimentación del sensor.

---

## 3. Definición de "terminado" del sprint

- Los tickets sin hardware (S02-01 a S02-05) en `APROBADO`.
- S02-06 y S02-07 en `APROBADO` con evidencia física, o en `BLOQUEADO` con el motivo `Hardware no conectado` y la fecha prevista de conexión.
- `bcp_client.py` puede disparar cualquier evento y fijar cualquier sensor en modo simulación, para probar el motor de procesos sin hardware.
- `HARDWARE_WIRING.md` describe todos los pines usados por `main/`.
