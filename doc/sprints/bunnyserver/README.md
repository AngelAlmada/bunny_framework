# Bunny Server — Servidor Ligero de Pruebas y Emulador del Motor BCP

**Bunny Server** es un emulador ligero y modular del Motor de Procesos para **Bunny Framework**, desarrollado en **Python** con enfoque en simplicidad, facilidad de ejecución y cero dependencias pesadas.

Su propósito fundamental es desacoplar el desarrollo, estabilización y pruebas del firmware en ESP32 de la infraestructura compleja del motor de procesos real (bases de datos, orquestadores BPMN, brokers de mensajería o servicios cloud).

---

## 1. Justificación y Objetivos

### El problema actual
- El motor de procesos completo requiere un entorno de ejecución pesado y configuraciones de red o dependencias externas.
- Durante los sprints de estabilización (como el Sprint 01), se requiere probar rápidamente escenarios específicos:
  - Reconexión tras caída abrupta (Ticket S01-02).
  - Autenticación por token (Ticket S01-03).
  - Sincronización de estados y comandos dinámicos (Ticket S01-04).
  - Recepción de eventos en tiempo real (Ticket S01-05).

### La solución con Bunny Server
- **Zero Config:** Se ejecuta con un solo comando (`python tools/bunny_server.py`).
- **Autodescubrimiento UDP:** Detecta automáticamente las placas Bunny en la red Wi-Fi local sin necesidad de conocer o escribir su dirección IP.
- **Negociación BCP completa:** Realiza el handshake de aplicación, extrae el catálogo de capacidades y mantiene la sesión viva con heartbeats periódicos.
- **Consola interactiva y dinámica:** Genera menús y comandos de prueba en base a lo que el ESP32 reporta en su manifiesto.
- **Inyector de fallos para QA:** Permite simular desconexiones TCP abruptas (RST), cortes de red (watchdog), rechazos de concurrencia (409) y tokens incorrectos.

---

## 2. Arquitectura del Sistema

Bunny Server opera de acuerdo a la especificación oficial de **BCP (Bunny Communication Protocol)**:

```
┌────────────────────────────────────────────────────────────────────────┐
│                        BUNNY SERVER (Python)                           │
│                                                                        │
│   ┌─────────────────────┐   UDP Broadcast (Puerto 5555)                │
│   │ 1. UDP Discovery    │ ◄────────────────────────────────────────┐   │
│   │    Listener         │                                          │   │
│   └──────────┬──────────┘                                          │   │
│              │ (Detecta IP y puerto de webhook)                    │   │
│              ▼                                                     │   │
│   ┌─────────────────────┐   ws://<IP>:8080/bunny                   │   │
│   │ 2. WebSocket Client │ ──────────────────────────────────────┐  │   │
│   │    & Handshake BCP  │ ◄───────────────────────────────────┐ │  │   │
│   └──────────┬──────────┘                                     │ │  │   │
│              │                                                │ │  │   │
│              ├──────────────────┐                             │ │  │   │
│              ▼                  ▼                             │ │  │   │
│   ┌─────────────────────┐ ┌─────────────────────┐             │ │  │   │
│   │ 3. Heartbeat Loop   │ │ 4. CLI / REPL &     │             │ │  │   │
│   │    (Cada 5 s)       │ │    Inyector Fallos  │             │ │  │   │
│   └─────────────────────┘ └─────────────────────┘             │ │  │   │
└───────────────────────────────────────────────────────────────┼─┼──┼───┘
                                                                │ │  │
                                                                ▼ ▼  │
                                                    ┌────────────────┴───┐
                                                    │   ESP32 (Bunny)    │
                                                    │  Servidor WS :8080 │
                                                    │  Discovery :5555   │
                                                    └────────────────────┘
```

### Componentes Internos

1. **UDP Discovery Listener (Hilo/Tarea Async):**
   - Escucha en `0.0.0.0:5555`.
   - Filtra paquetes válidos con `"bunny": true`.
   - Extrae `id`, `ip`, `webhook_port` y `webhook_path`.

2. **Gestor de Sesión WebSocket:**
   - Inicia la conexión `ws://<ip>:<port><path>`.
   - Envía el frame de aplicación `handshake_init` con `engine_id` y `auth_token` opcional.
   - Valida la recepción de `handshake_ack` y almacena el `capabilities_manifest`.

3. **Monitor de Heartbeat (Watchdog Prevention):**
   - Envía `heartbeat_ping` cada 5 segundos de forma autónoma.
   - Registra el `heartbeat_pong` del firmware y mide la latencia de ida y vuelta.

4. **Despachador Interactivo (Consola de Control):**
   - Presenta un menú intuitivo con los comandos, sensores y estados expuestos por el dispositivo.
   - Permite enviar comandos tipados con parámetros JSON.
   - Muestra de forma asíncrona los eventos emitidos por el firmware (ej: sensor de movimiento).

5. **Inyector de Fallos y Pruebas:**
   - Botón/comando para abortar TCP (`transport.abort()`) sin enviar frame `CLOSE` (valida recuperación de sesión).
   - Pausar el heartbeat para forzar la expiración del watchdog de 15 s del ESP32.
   - Intentar abrir una segunda conexión en paralelo para validar la respuesta `409 Conflict`.

---

## 3. Modos de Ejecución Sencillos

Para maximizar la productividad, Bunny Server se diseña con tres modos de uso:

### Modo 1: Autodescubrimiento (El más fácil)
Simplemente corre el script sin argumentos. Escuchará la red, encontrará la placa y se conectará solo:

```bash
python tools/bunny_server.py
```

**Salida esperada:**
```text
[BunnyServer] Escuchando anuncios UDP en el puerto 5555...
[BunnyServer] Dispositivo detectado: 'esp32-001' en 192.168.1.120:8080/bunny
[BunnyServer] Conectando por WebSocket...
[BunnyServer] Handshake completado exitosamente con 'esp32-001' (v0.1.0).
[BunnyServer] Manifiesto cargado:
  - Comandos: motores.adelante, motores.atras, display.texto, fan.encender
  - Sensores: temperature, motion_detected
  - Estados:  fanState
[BunnyServer] Heartbeat activo (intervalo: 5s).
bunny> _
```

### Modo 2: Conexión Directa por IP
Útil si la PC y el ESP32 están en subredes distintas o no se permite tráfico broadcast:

```bash
python tools/bunny_server.py --host 192.168.1.120
```

### Modo 3: Suite de Pruebas Automatizada (Modo CI/Test)
Ejecuta automáticamente la batería de pruebas de estabilidad (Escenarios A, B, C, D) y reporta un resumen con código de salida:

```bash
python tools/bunny_server.py --host 192.168.1.120 --test-suite
```

---

## 4. Comandos de la Consola Interactiva (REPL)

Una vez establecida la sesión, el usuario dispone del prompt `bunny>` con los siguientes comandos:

| Comando | Sintaxis | Descripción |
|---|---|---|
| `help` | `help` | Muestra la ayuda de comandos. |
| `manifest` | `manifest` | Muestra detalladamente las capacidades del dispositivo conectado. |
| `cmd` | `cmd <nombre> [param=valor ...]` | Ejecuta un comando registrado. Ej: `cmd motores.adelante velocidad=100` |
| `get` | `get <estado/sensor>` | Consulta el valor actual de un sensor o estado. Ej: `get fanState` |
| `set` | `set <estado> <valor>` | Actualiza un estado en el ESP32. Ej: `set fanState true` |
| `ping` | `ping` | Envía un frame RFC 6455 WebSocket PING y mide latencia de respuesta PONG. |
| `fail-abrupt` | `fail-abrupt` | **Inyección de fallo:** Cierra la conexión bruscamente (RST) para validar liberación de sesión en el firmware. |
| `fail-timeout`| `fail-timeout`| **Inyección de fallo:** Pausa el heartbeat durante 20 s para validar el disparo del watchdog de firmware. |
| `fail-second` | `fail-second` | **Inyección de fallo:** Intenta abrir una segunda sesión concurrente y verifica que retorne `409 Conflict`. |
| `reconnect` | `reconnect` | Cierra y vuelve a conectar la sesión limpiamente. |
| `exit` / `quit` | `exit` | Cierra la sesión y termina el servidor. |

---

## 5. Requisitos e Instalación

Bunny Server requiere únicamente **Python 3.9+** y una sola librería externa (`websockets`).

### Instalación de dependencias:
```bash
pip install websockets
```

*(Opcional: se puede incluir un `requirements.txt` ligero en `tools/requirements.txt`).*

---

## 6. Hoja de Ruta de Implementación

1. **Fase 1 (Base BCP y Discovery):**
   - Listener UDP en segundo plano (`asyncio.DatagramProtocol`).
   - Cliente WebSocket con handshake BCP y carga de manifiesto.
   - Loop de heartbeat autónomo cada 5 segundos.
2. **Fase 2 (Consola REPL y Despacho de Comandos):**
   - Prompt interactivo asíncrono con autocompletado básico.
   - Enrutador de comandos (`cmd`), lecturas (`get`) y actualizaciones (`set`).
   - Manejador de eventos entrantes (`motion_event`, etc.) impresos sin interrumpir el prompt.
3. **Fase 3 (Herramientas de QA y Soporte Sprint 01):**
   - Comandos de inyección de fallos (`fail-abrupt`, `fail-timeout`, `fail-second`).
   - Parámetro `--token` para validar el ticket S01-03 de autenticación.
   - Flag `--test-suite` para verificación automática de criterios de aceptación de sprints.
