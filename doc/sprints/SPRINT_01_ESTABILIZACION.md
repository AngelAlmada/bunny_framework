# Sprint 01 — Estabilización y seguridad de Bunny Framework

> **Origen:** auditoría de código del 2026-11-17 (rama `master`, commit `363f145` + cambios locales sin commitear).
> **Ejecutor:** agente de IA (Gemini).
> **Revisor:** humano (Angel) o un agente revisor distinto al ejecutor.
> **Regla de oro:** **un ticket a la vez**. No se empieza el siguiente hasta que el anterior esté `APROBADO`.

---

## 0. Instrucciones para el agente (LEER COMPLETO ANTES DE TOCAR CÓDIGO)

### 0.1 Tu rol

Eres el desarrollador asignado a este sprint. Tu trabajo es resolver **un solo ticket por sesión de trabajo**, con calidad de producción, dejando evidencia verificable de que el problema quedó resuelto. No eres el revisor: tú propones, el revisor aprueba.

### 0.2 Reglas obligatorias

1. **Un ticket a la vez.** Toma el primer ticket del [tablero](#1-tablero-de-estado) cuyo estado sea `PENDIENTE` y cuyas dependencias estén `APROBADO`. No avances a otro ticket aunque el actual te parezca trivial.
2. **No te salgas del alcance.** Cada ticket lista los archivos que puedes modificar. Si necesitas tocar otro archivo, justifícalo en el reporte. Si ves otro bug, **anótalo** en la sección "Hallazgos fuera de alcance" del reporte; **no lo arregles**.
3. **No hagas refactors "de paso"**, no cambies formato/estilo de código que no estás tocando, no renombres cosas que el ticket no pide.
4. **Respeta el estilo existente:** C para `network/`, `config/` y `wifi/`; C++17/20 para el SDK; logs con `ESP_LOGx` y el `TAG` del archivo; comentarios en el idioma del archivo que editas.
5. **Nada de suposiciones silenciosas.** Si algo del ticket es ambiguo o contradice el código, **detente y pregunta** antes de implementar. Escribe la duda en el reporte con el estado `BLOQUEADO`.
6. **Nunca:** reescribas el historial de git (`rebase` sobre `master`, `filter-repo`, `push --force`), hagas merge a `master`, borres ramas ajenas, ni subas credenciales. Si un ticket requiere una acción irreversible, déjala documentada como **acción humana**.
7. **El build debe pasar.** `idf.py build` sin errores y **sin warnings nuevos** en los archivos que tocaste. A partir del ticket S01-06, los tests de host también deben pasar.
8. **Actualiza la documentación** que el ticket indique (normalmente `doc/BCP_SPECIFICATION.md` o `README.md`) en el mismo cambio, no después.

### 0.3 Flujo de trabajo por ticket

```
1. Leer el ticket completo + los archivos listados en "Contexto".
2. Verificar precondiciones:
     git status            -> debe estar limpio
     git checkout master && git pull
     git checkout -b sprint01/S01-XX-<slug-corto>
3. Escribir un PLAN breve (5-10 líneas) en el reporte ANTES de codificar:
     qué vas a cambiar, en qué archivos, y cómo lo vas a probar.
4. Implementar en commits pequeños y atómicos:
     fix(S01-XX): <qué cambia>
     test(S01-XX): <qué prueba>
     docs(S01-XX): <qué documenta>
5. Verificar TODOS los criterios de aceptación y pegar la evidencia
   (salida de comandos, fragmentos de log) en el reporte.
6. Llenar el reporte en doc/sprints/reportes/S01-XX.md (plantilla en la sección 3).
7. Cambiar el estado del ticket en el tablero a EN_REVISION.
8. DETENERTE. No empezar el siguiente ticket.
```

### 0.4 Precondición del sprint (acción humana, antes del primer ticket)

Hay cambios locales sin commitear (eliminación de la API vieja en C: `components/bunny/api/*`, `bunny.c`, `runtime/runtime.*`, `protocol/protocol.c`, `utils/utils.*`, y nuevos archivos en `main/types/`). **El humano debe commitearlos o descartarlos antes de empezar**, para que el diff de cada ticket sea limpio. Si el agente encuentra `git status` sucio, debe detenerse y avisar.

---

## 1. Tablero de estado

Estados: `PENDIENTE` → `EN_PROGRESO` → `EN_REVISION` → `APROBADO` | `CAMBIOS_SOLICITADOS` | `BLOQUEADO`.
**Solo el revisor puede poner `APROBADO`.** El agente solo puede poner `EN_PROGRESO`, `EN_REVISION` o `BLOQUEADO`.

| ID     | Título                                                            | Prioridad | Depende de     | Estado                 |
| ------ | ----------------------------------------------------------------- | --------- | -------------- | ---------------------- |
| S01-01 | Sacar credenciales WiFi del repositorio                           | Crítica   | —              | APROBADO               |
| S01-02 | Liberar la sesión WebSocket cuando el motor se cae                | Crítica   | S01-01         | APROBADO               |
| S01-03 | Autenticación por token en el handshake                           | Alta      | S01-02         | APROBADO               |
| S01-04 | Implementar `setState` y corregir el ejemplo `fanState`           | Alta      | S01-02         | APROBADO               |
| S01-05 | Inicializar el sensor de movimiento (`motion_detected`)           | Media     | S01-02         | APROBADO (HW → S02-06) |
| S01-06 | Tests de host reales para protocolo y dispatcher                  | Alta      | S01-04         | APROBADO               |
| S01-07 | Errores visibles al llenar el Registry y al truncar el manifiesto | Media     | S01-06         | APROBADO               |
| S01-08 | Deduplicación idempotente (reenviar respuesta original)           | Media     | S01-06         | APROBADO               |
| S01-09 | Reemplazar JSON manual de `network.c` por ArduinoJson             | Media     | S01-03, S01-06 | PENDIENTE              |
| S01-10 | Convertir LovyanGFX en submódulo de git                           | Media     | —              | PENDIENTE              |
| S01-11 | Dejar de versionar artefactos de build                            | Baja      | S01-10         | PENDIENTE              |
| S01-12 | Eliminar la duplicación del driver de display                     | Baja      | S01-11         | PENDIENTE              |
| S01-13 | Unificar las sobrecargas de `Bunny.bind(...)`                     | Baja      | S01-06         | PENDIENTE              |
| S01-14 | El firmware no registra capacidades (manifiesto vacío)            | Crítica   | —              | APROBADO               |

> El orden está pensado para que primero se cierre lo peligroso (seguridad, bloqueos en campo), luego se construya una red de tests (S01-06), y después se hagan los cambios internos con esa red de seguridad.

---

## 2. Tickets

Formato de cada ticket:

- **Contexto:** qué pasa hoy y dónde está en el código.
- **Objetivo:** el resultado esperado.
- **Alcance:** archivos que puedes modificar o crear.
- **Fuera de alcance:** lo que NO debes hacer en este ticket.
- **Criterios de aceptación:** checklist verificable. Todos deben cumplirse.
- **Verificación:** cómo probarlo (agente) y prueba en hardware (humano).

---

### S01-01 — Sacar credenciales WiFi del repositorio

**Contexto.** `config/device.json` está versionado en git e incluye SSID y contraseña reales. El remoto es `github.com/AngelAlmada/bunny_framework`. El archivo aparece en el historial desde el commit `166d208`. `components/bunny/CMakeLists.txt` lee ese archivo en tiempo de build con `file(READ ...)` y `string(JSON ...)`.

**Objetivo.** Que ningún secreto quede en archivos versionados y que el proyecto siga compilando a partir de una plantilla.

**Alcance.**

- `config/device.json` (dejar de versionarlo con `git rm --cached`; el archivo local se conserva).
- Crear `config/device.example.json` con la misma estructura y valores de ejemplo (`"ssid": "TU_RED_WIFI"`, `"password": "TU_CONTRASENA"`).
- `.gitignore` (agregar `config/device.json`).
- `components/bunny/CMakeLists.txt`: si `config/device.json` no existe, fallar con `message(FATAL_ERROR ...)` y un mensaje claro que indique copiar `device.example.json`.
- `bunny` (CLI): solo si `create_project` u otro comando genera o copia `device.json`, ajustarlo para que parta de la plantilla.
- `README.md` y `doc/SETUP_ENVIRONMENT.md`: sección de configuración.

**Fuera de alcance.** Reescribir el historial de git. Cambiar el formato del JSON. Mover la contraseña a NVS o provisioning (es otro ticket futuro).

**Criterios de aceptación.**

- [ ] `git ls-files config/` muestra solo `device.example.json`.
- [ ] `git grep -i "password"` no devuelve ningún valor real (solo placeholders o nombres de campo).
- [ ] Sin `config/device.json`, `idf.py build` falla con un mensaje que dice exactamente qué hacer.
- [ ] Con `config/device.json` copiado de la plantilla, `idf.py build` compila.
- [ ] La documentación explica el paso "copiar `device.example.json` a `device.json`".

**Acciones humanas (el agente solo las documenta en el reporte):**

1. Cambiar la contraseña del router (la actual debe considerarse comprometida).
2. Decidir si se limpia el historial (`git filter-repo`) y si se fuerza el push. Es irreversible y afecta a cualquier clon existente.

---

### S01-02 — Liberar la sesión WebSocket cuando el motor se cae

**Contexto.** En `components/bunny/network/network.c` solo se acepta un motor a la vez (`s_active_client_fd`). La sesión se libera únicamente en `reset_active_session()`, que solo se llama cuando llega un frame CLOSE o falla una lectura dentro de `ws_handler`. Si el motor desaparece sin mandar CLOSE (corte de WiFi, proceso matado, laptop suspendida), `s_active_client_fd` queda ocupado para siempre: todo motor nuevo recibe `409 ENGINE_ALREADY_CONNECTED`, `bunny_network_ws_connected()` sigue en `true` y el discovery UDP (`BunnySDK::loop()` en `bunny_sdk.cpp`) nunca se reanuda. Solo se recupera reiniciando el ESP32.

Además, con `.handle_ws_control_frames = true`, los frames PING llegan al handler y hoy no se contestan con PONG.

**Objetivo.** El dispositivo se recupera solo cuando el motor se cae, sin reiniciar.

**Alcance.**

- `components/bunny/network/network.c` / `network.h`.
- `components/bunny/bunny_sdk.cpp` (solo si hace falta para el loop).
- `components/bunny/config/config.c/.h` y `components/bunny/CMakeLists.txt`, si agregas un parámetro configurable (por ejemplo `session_timeout_ms`), con su valor por defecto en `config/device.example.json`.
- Crear `tools/bcp_client.py`: cliente de prueba en Python (librería `websockets`) que pueda:
  (a) hacer el handshake, (b) mandar heartbeat, (c) mandar un `COMMAND` y un `REQUEST`, (d) **desconectarse de forma abrupta** sin frame CLOSE (cerrar el socket TCP directamente).
  Este script se va a reutilizar en los siguientes tickets; documenta su uso con `--help`.
- `doc/BCP_SPECIFICATION.md` (secciones de timeout y heartbeat que hoy dicen `[PENDIENTE DE DEFINIR]`) y `doc/HEARTBEAT_IMPLEMENTATION_GUIDE.md`.

**Fuera de alcance.** Autenticación (S01-03). Cambiar el parseo de JSON (S01-09). Permitir varios motores simultáneos.

**Pistas técnicas (no obligatorias, pero justifica si eliges otra cosa):**

- Registrar `http_cfg.close_fn` en `bunny_network_connect()`. Cuando `sockfd == s_active_client_fd`, llamar `reset_active_session()`. **Ojo:** si defines `close_fn`, ESP-IDF deja de cerrar el socket por ti; debes llamar `close(sockfd)` dentro del callback.
- Agregar un timeout de inactividad: guardar el timestamp del último mensaje recibido del motor. Si pasa más de N ms (sugerido 3× el intervalo de heartbeat), cerrar con `httpd_sess_trigger_close()`.
- `s_active_client_fd`, `s_ws_connected` y `s_app_handshake_ok` se leen y escriben desde la tarea de httpd, desde `BunnySDK::loop()` y desde la tarea de GPIO (vía `emit`). Protégelos con un mutex o `portMUX`, o usa atómicos.
- Contestar `HTTPD_WS_TYPE_PING` con un frame `HTTPD_WS_TYPE_PONG` que lleve el mismo payload.

**Criterios de aceptación.**

- [ ] Escenario A: el motor se conecta, se desconecta de forma abrupta (`bcp_client.py --abrupt`) y otro motor se conecta con éxito en ≤ timeout configurado + 5 s, **sin reiniciar el ESP32**.
- [ ] Escenario B: tras A, el log muestra `UDP discovery resumed` y vuelven a salir anuncios UDP.
- [ ] Escenario C: un motor con heartbeat activo **no** se desconecta por timeout durante 5 minutos.
- [ ] Escenario D: un segundo motor sigue recibiendo `409` mientras el primero está sano.
- [ ] Un PING de WebSocket recibe PONG.
- [ ] El estado compartido está protegido contra concurrencia (explicar cómo en el reporte).
- [ ] La especificación documenta el timeout elegido y su configuración.

**Verificación.** El agente: `idf.py build`, revisión del código y `python tools/bcp_client.py --help`. El humano: escenarios A–D en hardware con `bunny monitor` abierto. Se pegan los logs relevantes en el reporte.

---

### S01-03 — Autenticación por token en el handshake

**Contexto.** `ws_handle_app_handshake()` en `network.c` acepta a cualquiera que envíe `type`, `engine_id`, `protocol_version == "0.1.0"` y un objeto `capabilities`. Cualquier equipo de la LAN puede controlar relés y motores. La especificación lo reconoce como pendiente (`doc/BCP_SPECIFICATION.md`, sección de seguridad: "sin firma/token").

**Objetivo.** Solo un motor que conozca el token compartido puede abrir sesión.

**Alcance.**

- `config/device.example.json`: nuevo bloque `"security": { "auth_token": "" }`.
- `components/bunny/CMakeLists.txt`, `config/config.c/.h`: leer el token igual que los demás campos.
- `network.c`: exigir el campo `auth_token` en `handshake_init`. Compararlo **en tiempo constante** (sin `strcmp`). Si no coincide, responder `handshake_error` con `error_code: "AUTH_FAILED"` y cerrar la sesión.
- `tools/bcp_client.py`: opción `--token`.
- `doc/BCP_SPECIFICATION.md`, `doc/HANDSHAKE_IMPLEMENTATION_GUIDE.md`, `doc/PROCESS_ENGINE_CONNECTION_GUIDE.md`.

**Comportamiento requerido si el token está vacío:** el dispositivo acepta la conexión (modo desarrollo), pero imprime en cada handshake un `ESP_LOGW` visible: `"AUTH DISABLED: security.auth_token is empty"`.

**Fuera de alcance.** TLS/`wss://` (documentar como limitación: el token viaja en claro por `ws://`). Rotación de tokens. Firmar cada mensaje.

**Criterios de aceptación.**

- [ ] Token correcto → `handshake_ack` + manifiesto.
- [ ] Token incorrecto o ausente (con token configurado) → `handshake_error` / `AUTH_FAILED`, sesión liberada; otro motor puede conectarse después.
- [ ] Token vacío en config → conecta y aparece el warning en el log.
- [ ] La comparación es en tiempo constante (señalar la función en el reporte).
- [ ] El token **no** aparece en ningún log.
- [ ] La especificación documenta el campo, el error y la limitación de `ws://`.

---

### S01-04 — Implementar `setState` y corregir el ejemplo `fanState`

**Contexto.**

- `runtime/dispatcher.cpp` solo maneja `REQUEST` con `getState:<name>`. No existe forma de escribir un estado desde el motor, así que los setters de `BUNNY_STATE(...).build(get, set)` nunca se usan.
- `main/commands/fan_command.cpp` declara `.affects = {"fanState"}` pero no actualiza `s_fan_state` (`main/states/fan_state.cpp`). `getState:fanState` siempre devuelve `"OFF"`.
- El setter del ejemplo guarda `const char* v` tal cual. Si se conecta al dispatcher, `v` apunta a un buffer temporal del `JsonDocument` y queda colgando en cuanto el documento se libera.
- La especificación marca esto como `[PENDIENTE DE DEFINIR]` ("Semántica exacta de operaciones de estado").

**Objetivo.** El motor puede leer y escribir estados de forma tipada y segura, y el ejemplo del ventilador es coherente.

**Diseño propuesto (si propones otro, justifícalo en el plan antes de implementar):**

- Mensaje `COMMAND` con `payload.method = "setState:<name>"` y `payload.params = { "value": <valor> }`.
- Validar `value` contra `state_type()` reutilizando `TypeConverter`. Si no coincide → `INVALID_PARAMS`.
- Estado inexistente → `UNKNOWN_STATE`.
- La respuesta `success` incluye `data.state` y `data.value` (valor final leído con el getter).
- Contrato documentado: **el `const char*` que recibe un setter solo es válido durante la llamada; el setter debe copiarlo.**
- Agregar `BunnySDK::set_state(const char* name, const char* value)` para que los comandos locales actualicen estados.

**Alcance.** `runtime/dispatcher.*`, `capabilities/state_capability.*`, `bunny_sdk.h/.cpp`, `main/states/fan_state.cpp`, `main/commands/fan_command.cpp`, `main/states/display_state.cpp` (solo si tiene el mismo bug del puntero), `doc/BCP_SPECIFICATION.md`, `doc/DEVELOPER_GUIDE.md`, `tools/bcp_client.py`.

**Fuera de alcance.** Emitir eventos automáticos al cambiar un estado. Persistir estados en NVS.

**Criterios de aceptación.**

- [ ] `setState:fanState` con `{"value":"ON"}` → `success`; un `getState:fanState` posterior devuelve `"ON"`.
- [ ] `setFanState` con `ON` → `getState:fanState` devuelve `"ON"` (el comando actualiza el estado).
- [ ] Tipo incorrecto (por ejemplo `{"value": 5}` en un estado `STRING`) → `INVALID_PARAMS`.
- [ ] Estado inexistente → `UNKNOWN_STATE`.
- [ ] Ningún setter de ejemplo guarda punteros externos (copian a un buffer propio con límite de tamaño).
- [ ] La especificación define la semántica de `getState`/`setState` y se quita el `[PENDIENTE DE DEFINIR]` correspondiente.

---

### S01-05 — Inicializar el sensor de movimiento (`motion_detected`)

**Contexto.** `main/events/motion_event.cpp` define `init_motion_sensor()`, que registra la interrupción del pin 4, pero nadie la llama. El evento aparece en el manifiesto y nunca se emite.

**Objetivo.** Que el evento funcione y que el patrón "inicialización de hardware de un módulo" quede resuelto en el framework, no a mano en `app_main`.

**Opciones (elige una y justifícala en el plan):**

1. Mover el `attach_interrupt(...)` dentro del bloque `BUNNY_EVENT(motion_event) { ... }` (se ejecuta en `load_modules()`).
2. Agregar un hook de inicialización de hardware al SDK (por ejemplo `.on_init(...)` en el builder o una macro `BUNNY_INIT`) y documentarlo.

**Alcance.** `main/events/motion_event.cpp`; con la opción 2, también `builder/event_builder.h`, `bunny_sdk.*` y `doc/DEVELOPER_GUIDE.md`.

**Criterios de aceptación.**

- [ ] Con el motor conectado, poner el pin 4 en flanco de bajada produce un `EVENT` `motion_detected` en `bcp_client.py`.
- [ ] El debounce de 50 ms se respeta (varios rebotes rápidos generan 1 evento).
- [ ] No queda código muerto: `grep -rn init_motion_sensor` no devuelve una función sin usar.

---

### S01-06 — Tests de host reales para protocolo y dispatcher

**Contexto.**

- `components/bunny/protocol/test/run_tests.py` solo comprueba diccionarios que el propio script construye; siempre pasa y no prueba el firmware.
- Los tests en C++ (`test_protocol.cpp`, `test_bcp_envelope.cpp`, `test_dedup.cpp`, `test_type_converter.cpp`, `test_runner.cpp`) no tienen sistema de build y dependen de `esp_random`, `esp_timer` y `esp_log`.
- `platform/mock/` existe pero está vacío (12 líneas).

**Objetivo.** Un comando que compile en la PC (Windows, sin ESP32) el núcleo del protocolo y ejecute tests reales.

**Alcance.**

- Crear `components/bunny/test/host/CMakeLists.txt` (proyecto CMake independiente, **no** un componente IDF).
- Stubs mínimos en `components/bunny/test/host/stubs/` para `esp_log.h`, `esp_random.h`, `esp_timer.h`, `esp_system.h` y `config/config.h` (o un `bunny_config_get()` falso).
- Compilar: `protocol/*.cpp`, `runtime/dispatcher.cpp`, `registry/registry.cpp`, `capabilities/*.cpp`. Incluir ArduinoJson desde `managed_components/bblanchon__arduinojson/src` (solo headers).
- Mover o adaptar los tests existentes; agregar tests de `setState` (S01-04).
- Reemplazar `run_tests.py` por un script que compile y ejecute el binario, o eliminarlo si sobra (justificar).
- `doc/DEVELOPER_GUIDE.md`: sección "Cómo correr los tests".

**Fuera de alcance.** Probar `network.c`, `wifi.c` o GPIO en host. Unity/pytest-embedded en el dispositivo.

**Criterios de aceptación.**

- [ ] `cmake -S components/bunny/test/host -B build-host && cmake --build build-host && ctest --test-dir build-host --output-on-failure` pasa en Windows (MSVC o MinGW; documentar cuál).
- [ ] Hay al menos un test por cada código de error del dispatcher (`INVALID_PARAMS`, `UNKNOWN_METHOD`, `UNKNOWN_STATE`, `DUPLICATE_MSG`, `PARSE_ERROR`).
- [ ] **Prueba de mutación (la hace el revisor):** si se rompe a propósito una validación en `dispatcher.cpp`, al menos un test falla.
- [ ] `build-host/` está en `.gitignore`.
- [ ] `idf.py build` sigue funcionando (los archivos de test no entran al firmware).

---

### S01-07 — Errores visibles al llenar el Registry y al truncar el manifiesto

**Contexto.**

- `Registry::register_capability()` (`registry/registry.cpp`) devuelve `false` en silencio cuando hay 32 capacidades (`MAX_CAPABILITIES`). Los builders de `bunny_sdk.cpp` ignoran ese `false` y el objeto creado con `new` se pierde (fuga de memoria).
- `Registry::serialize_capabilities()` serializa cada capacidad en `char cap_buf[512]`. Con descripciones largas o varios parámetros, `json::append` trunca sin avisar y el manifiesto sale como **JSON inválido**. Los `char tmp[64]` de `*_capability.cpp` también truncan nombres largos.
- `network.c` solo detecta el truncamiento del buffer total (8192).

**Objetivo.** Nunca enviar un manifiesto inválido y que cualquier límite excedido se vea en el log con el nombre de la capacidad afectada.

**Alcance.** `registry/*`, `bunny_sdk.cpp` (builders), `capabilities/*.cpp`, `utils/json_builder.h`, tests de host.

**Criterios de aceptación.**

- [ ] Al registrar la capacidad 33: `ESP_LOGE` con su nombre, el objeto se libera (`delete`) y el builder devuelve `nullptr`.
- [ ] Una capacidad cuya serialización no cabe produce `ESP_LOGE` con su nombre. El manifiesto resultante es **JSON válido**: o se omite esa capacidad avisando, o se usa un buffer dinámico. Elige y justifica.
- [ ] Nombres de más de 64 caracteres no truncan el JSON (escape correcto con `append_json_escaped`).
- [ ] Tests de host: registry lleno, capacidad con 8 parámetros y descripciones de 300 caracteres, nombre con comillas. El resultado se parsea con ArduinoJson sin error.
- [ ] Los límites (`MAX_CAPABILITIES`, `MAX_PARAMS`, etc.) quedan documentados en `doc/DEVELOPER_GUIDE.md`.

---

### S01-08 — Deduplicación idempotente (reenviar respuesta original)

**Contexto.** `bunny_protocol_handle_incoming()` (`protocol/protocol.cpp`) responde `DUPLICATE_MSG` cuando un `messageId` ya fue procesado (`DedupCache`, 16 entradas). Si el motor reintenta porque perdió la respuesta, recibe un error y no sabe si el comando se ejecutó. La especificación dice "MUST ser idempotente o rechazada explícitamente [PENDIENTE DE DEFINIR]".

**Objetivo.** Un reintento con el mismo `messageId` recibe **la misma respuesta** que la primera vez, sin volver a ejecutar el comando.

**Alcance.** `protocol/dedup_cache.*`, `protocol/protocol.cpp`, tests de host, `doc/BCP_SPECIFICATION.md`.

**Restricciones.** Memoria acotada: define un tamaño máximo por respuesta cacheada (sugerido 512 B) y documéntalo. Si la respuesta excede el límite, se mantiene `DUPLICATE_MSG` como fallback documentado. Nada de `std::string` que crezca sin límite.

**Criterios de aceptación.**

- [ ] Mismo `COMMAND` enviado dos veces → el hardware se acciona **una sola vez** (contador en test de host) y ambas respuestas son idénticas byte a byte.
- [ ] `awaitResponse:false` + duplicado → no se ejecuta otra vez y no se responde.
- [ ] Respuesta mayor al límite → fallback `DUPLICATE_MSG`, cubierto por un test.
- [ ] Consumo de RAM adicional calculado y anotado en el reporte.
- [ ] La especificación define la política y quita el `[PENDIENTE DE DEFINIR]`.

---

### S01-09 — Reemplazar JSON manual de `network.c` por ArduinoJson

**Contexto.** `network.c` usa un parser casero (`json_extract_string`, `json_has_object_key`) y arma JSON con `snprintf` sin escapar: `handshake_ack`, `handshake_error`, `capabilities_manifest`, `heartbeat_ack/pong`. Ejemplo: `correlation_id` se extrae quitando los escapes y se reinyecta tal cual, así que un valor con `"` genera JSON inválido. El parser casero también puede encontrar `"type"` dentro de otro objeto anidado. Mientras tanto, el resto del protocolo ya usa ArduinoJson.

**Objetivo.** Todo el JSON del canal WebSocket se parsea y se construye con ArduinoJson, en un solo lugar.

**Alcance.**

- Crear un módulo C++ (por ejemplo `protocol/session_messages.cpp/.h`) con funciones `extern "C"` para parsear `handshake_init` y construir `handshake_ack`, `handshake_error`, el manifiesto y el heartbeat.
- `network.c` solo llama esas funciones. Ya no contiene `snprintf` que arme JSON ni el parser casero.
- `components/bunny/CMakeLists.txt` (nuevo `.cpp`), tests de host.

**Fuera de alcance.** Cambiar el formato de los mensajes en el wire: deben ser **compatibles** con el motor actual (mismos campos y tipos).

**Criterios de aceptación.**

- [ ] `grep -n "snprintf" components/bunny/network/network.c` no muestra construcción de JSON.
- [ ] `json_extract_string` y `json_has_object_key` eliminadas.
- [ ] Tests de host: `correlation_id`, `engine_id` y `device_id` con comillas, backslash y UTF-8 producen JSON válido; un `handshake_init` con `"type"` anidado en otro objeto se interpreta correctamente.
- [ ] Prueba de regresión con `bcp_client.py`: handshake, manifiesto, heartbeat y comando funcionan igual que antes.
- [ ] El log `"Capabilities manifest payload: %s"` pasa a nivel `ESP_LOGD` (hoy imprime todo el manifiesto en INFO).

---

### S01-10 — Convertir LovyanGFX en submódulo de git

**Contexto.** `components/LovyanGFX` es un repositorio git completo (227 MB, commit `c14105d`) registrado como _gitlink_ sin `.gitmodules`. Un `git clone` del proyecto trae una carpeta vacía y `components/display` (que hace `REQUIRES LovyanGFX`) no compila.

**Objetivo.** Un clon limpio compila sin pasos manuales ocultos.

**Alcance.** `.gitmodules`, entrada de `components/LovyanGFX` en el índice, `README.md` y `doc/SETUP_ENVIRONMENT.md`, y el CLI `bunny` si su comando de instalación o creación de proyecto clona el repo.

**Pasos sugeridos.** `git rm --cached components/LovyanGFX` → `git submodule add https://github.com/lovyan03/LovyanGFX components/LovyanGFX` → fijar el submódulo en el commit `c14105d` (el mismo que se usa hoy, **no** el último).

**Criterios de aceptación.**

- [ ] `git clone --recursive <repo> /tmp/bunny_test` seguido de `idf.py build` (con `device.json` copiado de la plantilla) compila.
- [ ] El submódulo apunta exactamente a `c14105d`.
- [ ] La documentación indica `--recursive` / `git submodule update --init`.

---

### S01-11 — Dejar de versionar artefactos de build

**Contexto.** Están en git aunque `.gitignore` los excluye: `dist/bunny.exe` (8 MB), `bunny.spec` y `sdkconfig`. `sdkconfig.defaults` solo contiene `CONFIG_HTTPD_WS_SUPPORT=y`.

**Objetivo.** El repo solo contiene fuente; la configuración reproducible vive en `sdkconfig.defaults`.

**Alcance.** `git rm --cached` de esos archivos, `sdkconfig.defaults`, `.gitignore`, `README.md` (dónde obtener el `.exe`: GitHub Releases).

**Paso crítico.** Antes de dejar de versionar `sdkconfig`, compara las opciones no-default que usa el proyecto (por ejemplo con `idf.py save-defconfig`) y pasa a `sdkconfig.defaults` **solo** las necesarias. Lista en el reporte cada opción que agregues y por qué.

**Criterios de aceptación.**

- [ ] `git ls-files | grep -E "sdkconfig$|\.exe$|\.spec$"` no devuelve nada.
- [ ] Borrando `sdkconfig` y `build/` localmente, `idf.py build` regenera la configuración, compila, y el firmware funciona igual (handshake + comando con `bcp_client.py`).
- [ ] El script `bunny` (fuente del CLI) **sigue** versionado.

---

### S01-12 — Eliminar la duplicación del driver de display

**Contexto.** Existen `components/display/` y `libraries/display_st7789/` con los mismos archivos, y `display.cpp` ya difiere entre ambos. `main/CMakeLists.txt` usa `REQUIRES display`.

**Objetivo.** Una sola fuente de verdad para el driver.

**Alcance.** Ambas carpetas, `libraries/INDEX.md`, `libraries/GETTING_STARTED.md`. Primero analiza con `diff -r` cuál versión es la más reciente o correcta y documenta las diferencias en el reporte **antes** de borrar nada. Si la decisión no es obvia, ponte en `BLOQUEADO` y pregunta.

**Criterios de aceptación.**

- [ ] Queda una sola copia del driver; la otra se elimina o se reemplaza por una referencia documentada.
- [ ] Las diferencias encontradas y la decisión tomada quedan en el reporte.
- [ ] `idf.py build` compila y el display funciona en hardware (prueba humana).

---

### S01-13 — Unificar las sobrecargas de `Bunny.bind(...)`

**Contexto.** `bunny_sdk.h` tiene 4 sobrecargas posicionales de `bind(...)`, 4 structs casi idénticos (`BindParamsDef`, `BindVoidDef`, `BindStringDef`, `BindIntDef`) con el mismo cuerpo copiado, y además `internal::ActionInvoker<...>` hace lo mismo para los macros. Agregar un tipo nuevo (`bool`, `double`) obliga a copiar todo otra vez.

**Objetivo.** Una sola implementación genérica (plantilla) que cubra `void()`, `void(const char*)`, `void(int)`, `void(double)`, `void(bool)` y `void(const Params&)`, compartida entre `bind` y los macros.

**Restricción fuerte.** **Compatibilidad de API**: los archivos de `main/` deben compilar **sin cambios**, incluyendo la sintaxis `Bunny.bind({ .name = ..., .action = ..., ... })`.

**Criterios de aceptación.**

- [ ] `main/` compila sin modificaciones.
- [ ] El código duplicado de los 4 structs desaparece (reporta las líneas antes y después de `bunny_sdk.h`).
- [ ] Nuevos tests de host para `bool` y `double`.
- [ ] El manifiesto generado es idéntico antes y después: guarda el JSON antes del cambio, compáralo después y adjunta el resultado.

### S01-14 — El firmware no registra capacidades (manifiesto vacío)

**Prioridad:** Crítica. **Depende de:** —. **Bloquea:** S01-04, S01-05.

**Contexto.** En las pruebas de hardware de S01-03 el manifiesto de capacidades salió vacío (`"capabilities":{}`, `capacidades=0`, `"Capabilities manifest sent (2 bytes)"`). Sin embargo, `main/` define `setFanState`, los comandos del display y de los motores, el sensor de temperatura, el estado `fanState` y el evento `motion_detected`.
Las capacidades se registran con constructores estáticos (`BUNNY_COMMAND`, `BUNNY_SENSOR`, `BUNNY_EVENT`, `BUNNY_STATE` y `BUNNY_BIND` → `internal::AutoRegistrar`) en archivos de `main/` que ningún otro código referencia directamente. ESP-IDF compila y enlaza el componente `main` como biblioteca estática (`libmain.a`), y por comportamiento estándar del linker (`ld`), se descartan los archivos objeto (`.o`) que no contengan símbolos llamados explícitamente desde `app_main`, omitiendo sus constructores estáticos. `main/CMakeLists.txt` no incluye `WHOLE_ARCHIVE`.

**Objetivo.** Asegurar que todos los módulos de capacidades (`BUNNY_*`) registrados en `main/` y en cualquier otro componente se conserven durante el enlazado y se auto-registren correctamente en el arranque, exponiendo el manifiesto completo en BCP.

**Alcance.**

- `main/CMakeLists.txt` (agregar `WHOLE_ARCHIVE` a `idf_component_register`).
- Componentes adicionales si definen módulos `BUNNY_*` que se descarten.
- CLI de creación de proyectos (`bunny` / templates si aplica).
- `doc/DEVELOPER_GUIDE.md`: documentar la necesidad de `WHOLE_ARCHIVE` para auto-registro.
- `doc/sprints/reportes/S01-14.md`.

**Fuera de alcance.**

- Corregir bugs de lógica interna en `setState` o `fanState` (S01-04).
- Inicializar el sensor de movimiento `motion_detected` (S01-05).
- Cambiar la arquitectura de auto-registro en C++ a registro manual.

**Criterios de aceptación.**

- [ ] Con el firmware actual, confirmar y documentar con evidencia cruda que el linker descartó los símbolos de auto-registro (`Capabilities registered: 0` y ausencia de símbolos en el binario/mapa).
- [ ] `idf.py build` compila sin errores ni warnings nuevos.
- [ ] En hardware, el arranque muestra `Capabilities registered: N` con N igual al número de capacidades definidas en `main/` (listadas y contadas).
- [ ] `python tools/bcp_client.py --host <IP> --token <token>` recibe un manifiesto que incluye `setFanState`, `fanState`, `motion_detected` y el sensor de temperatura.
- [ ] `python tools/bcp_client.py --host <IP> --token <token> --command setFanState --params "{\"state\":\"ON\"}"` recibe respuesta exitosa y activa el relé en GPIO 15.
- [ ] Se documenta el tamaño del binario antes y después para medir el impacto de `WHOLE_ARCHIVE`.
- [ ] `doc/DEVELOPER_GUIDE.md` explica la necesidad y funcionamiento de `WHOLE_ARCHIVE`.

---

## 3. Plantilla del reporte de ticket

El agente crea `doc/sprints/reportes/S01-XX.md` con esta estructura **exacta**:

```markdown
# Reporte S01-XX — <título>

**Estado:** EN_REVISION | BLOQUEADO
**Rama:** sprint01/S01-XX-<slug>
**Commits:** <hash corto> <mensaje> (uno por línea)

## 1. Plan (escrito ANTES de implementar)

- ...

## 2. Cambios realizados

| Archivo | Tipo (nuevo/modificado/eliminado) | Resumen |
| ------- | --------------------------------- | ------- |

## 3. Decisiones de diseño

- Decisión, alternativas consideradas y por qué se eligió esta.

## 4. Criterios de aceptación

| #   | Criterio (copiado del ticket) | ¿Cumple? | Evidencia                                  |
| --- | ----------------------------- | -------- | ------------------------------------------ |
| 1   | ...                           | Sí/No    | comando + salida, log, o referencia a test |

## 5. Pruebas ejecutadas

- Comando exacto y salida relevante (recortada, sin secretos).

## 6. Pruebas pendientes para el humano (hardware)

- Pasos numerados, qué observar y qué log se espera.

## 7. Riesgos y efectos secundarios

- ...

## 8. Hallazgos fuera de alcance (NO resueltos)

- ...

## 9. Dudas para el revisor

- ...
```

---

## 4. Cómo se revisará cada ticket

El revisor sigue este checklist. **Un solo "No" significa `CAMBIOS_SOLICITADOS`.**

### 4.1 Proceso

- [ ] Existe el reporte, completo y con la estructura de la plantilla.
- [ ] El plan se escribió antes que el código (el primer commit es posterior o coherente con el plan).
- [ ] Un solo ticket en la rama; los commits siguen la convención `tipo(S01-XX): ...`.
- [ ] El diff (`git diff master...sprint01/S01-XX-*`) solo toca archivos del alcance, o los extras están justificados.

### 4.2 Funcionalidad

- [ ] El revisor **reproduce** cada criterio de aceptación; no basta con leer la evidencia.
- [ ] Las pruebas en hardware de la sección 6 del reporte pasan.
- [ ] Hay una prueba negativa por cada camino de error que introduce el ticket.

### 4.3 Calidad del código

- [ ] `idf.py build` compila sin warnings nuevos.
- [ ] Tests de host en verde (desde S01-06), con tests nuevos para el comportamiento nuevo.
- [ ] No hay fugas de memoria: cada `malloc`/`new` tiene su `free`/`delete` en todos los caminos, incluidos los de error.
- [ ] No hay buffers sin límite ni `strcpy`/`sprintf` sin tamaño.
- [ ] El estado compartido entre tareas está protegido.
- [ ] No quedan secretos en logs ni en archivos versionados.
- [ ] Los nombres, el estilo y los logs son coherentes con el resto del módulo.

### 4.4 Documentación

- [ ] La documentación indicada en el ticket está actualizada en el mismo PR.
- [ ] Los `[PENDIENTE DE DEFINIR]` que el ticket resuelve se eliminaron de `BCP_SPECIFICATION.md`.

### 4.5 Veredicto

El revisor agrega al final del reporte:

```markdown
## Revisión

**Revisor:** <nombre> — **Fecha:** <YYYY-MM-DD>
**Veredicto:** APROBADO | CAMBIOS_SOLICITADOS | RECHAZADO
**Observaciones:**

1. ...
```

Y actualiza el tablero (sección 1). Con `CAMBIOS_SOLICITADOS`, el agente corrige **en la misma rama**, agrega al reporte una sección `## Ronda N de correcciones` y vuelve a `EN_REVISION`. Con `APROBADO`, el humano hace el merge a `master` y el agente puede tomar el siguiente ticket.

---

## 5. Definición de "terminado" del sprint

- Los 13 tickets en `APROBADO` y mergeados a `master`.
- Un clon limpio (`--recursive`) compila siguiendo solo el README.
- `tools/bcp_client.py` ejecuta la secuencia completa: handshake con token → manifiesto → `setState`/`getState` → comando → evento → desconexión abrupta → reconexión, sin reiniciar el ESP32.
- Tests de host en verde.
- Acciones humanas de S01-01 resueltas (contraseña cambiada y decisión sobre el historial tomada).
