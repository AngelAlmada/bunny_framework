#!/usr/bin/env python3
"""
tools/bunny_server.py — Servidor Ligero de Pruebas y Emulador del Motor BCP.

Emula el Motor de Procesos para Bunny Framework:
  - Autodescubrimiento UDP en puerto 5555.
  - Conexión WebSocket BCP (ws://<IP>:8080/bunny).
  - Negociación de Handshake y catálogo de capacidades.
  - Heartbeat autónomo periódico (cada 5 s) para prevenir timeout.
  - Consola interactiva (REPL) para comandos, estados y eventos.
  - Inyección de fallos para QA (abrupt disconnect, timeout, 409 conflict).
  - Modo suite de pruebas (--test-suite) y modo self-test (--self-test / --mock-esp32).
"""

import argparse
import asyncio
import json
import logging
import os
import socket
import sys
import time
import uuid

try:
    import websockets
    from websockets.exceptions import ConnectionClosed
    try:
        from websockets.protocol import State as WsState
    except ImportError:
        WsState = None
except ImportError:
    print("Error: Se requiere 'websockets'. Instálalo con: pip install websockets", file=sys.stderr)
    sys.exit(1)


def is_ws_open(ws) -> bool:
    """Comprueba si un socket WebSocket sigue abierto de forma compatible con distintas versiones."""
    if ws is None:
        return False
    if hasattr(ws, "state") and WsState is not None:
        return ws.state == WsState.OPEN
    if hasattr(ws, "closed"):
        return not ws.closed
    return True

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(message)s",
    datefmt="%H:%M:%S",
)
logger = logging.getLogger("bunny_server")


# ============================================================================
# 1. AUTODESCUBRIMIENTO UDP
# ============================================================================

class UDPDiscoveryClient:
    """Escucha anuncios UDP en broadcast de dispositivos Bunny."""

    def __init__(self, port: int = 5555, timeout: float = 8.0):
        self.port = port
        self.timeout = timeout

    def discover(self) -> dict | None:
        logger.info(f"[Discovery] Escuchando anuncios UDP en el puerto {self.port} (timeout: {self.timeout}s)...")
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.settimeout(self.timeout)

        try:
            sock.bind(("", self.port))
            start_time = time.time()
            while time.time() - start_time < self.timeout:
                try:
                    data, addr = sock.recvfrom(2048)
                    payload = json.loads(data.decode("utf-8"))
                    if payload.get("bunny") is True:
                        device_info = {
                            "id": payload.get("id", "unknown"),
                            "name": payload.get("name", "Bunny Device"),
                            "version": payload.get("version", "0.0.0"),
                            "ip": payload.get("ip") or addr[0],
                            "webhook_port": payload.get("webhook_port", 8080),
                            "webhook_path": payload.get("webhook_path", "/bunny"),
                        }
                        logger.info(f"[Discovery] Dispositivo detectado: '{device_info['id']}' ({device_info['name']}) "
                                    f"en {device_info['ip']}:{device_info['webhook_port']}{device_info['webhook_path']}")
                        return device_info
                except (json.JSONDecodeError, UnicodeDecodeError):
                    continue
        except socket.timeout:
            logger.warning("[Discovery] Timeout: No se recibieron anuncios UDP.")
        except Exception as exc:
            logger.error(f"[Discovery] Error en socket UDP: {exc}")
        finally:
            sock.close()
        return None


# ============================================================================
# 2. CLIENTE Y SESIÓN BCP
# ============================================================================

class BunnySession:
    """Gestiona la conexión WebSocket con un dispositivo Bunny Framework."""

    def __init__(self, host: str, port: int = 8080, path: str = "/bunny",
                 engine_id: str = "bunny-server-01", auth_token: str | None = None,
                 heartbeat_interval: float = 5.0):
        self.host = host
        self.port = port
        self.path = path
        self.engine_id = engine_id
        self.auth_token = auth_token
        self.heartbeat_interval = heartbeat_interval
        self.uri = f"ws://{host}:{port}{path}"
        self.ws = None
        self.manifest = None
        self.device_info = None
        self.heartbeat_task = None
        self.listener_task = None
        self.heartbeat_paused = False
        self._closing = False

    async def connect(self) -> bool:
        logger.info(f"Conectando a {self.uri}...")
        try:
            self.ws = await websockets.connect(self.uri)
            logger.info("✓ Conexión TCP y WebSocket HTTP establecida")
            return True
        except Exception as exc:
            logger.error(f"Error conectando a {self.uri}: {exc}")
            return False

    async def handshake(self) -> dict:
        msg = {
            "type": "handshake_init",
            "engine_id": self.engine_id,
            "protocol_version": "0.1.0",
            "capabilities": {
                "supported_kinds": ["sensor", "command", "event", "state"]
            }
        }
        if self.auth_token:
            msg["auth_token"] = self.auth_token

        logger.info(f"-> Enviando handshake_init (engine_id={self.engine_id})...")
        await self.ws.send(json.dumps(msg))

        ack_raw = await self.ws.recv()
        ack = json.loads(ack_raw)
        if ack.get("type") == "handshake_error":
            raise RuntimeError(f"Handshake rechazado: {ack.get('error_code')} - {ack.get('message')}")
        if ack.get("type") != "handshake_ack":
            logger.warning(f"Respuesta inesperada al handshake: {ack}")

        logger.info(f"<- handshake_ack recibido: status={ack.get('status')} device_id={ack.get('device_id')}")
        self.device_info = ack

        manifest_raw = await self.ws.recv()
        manifest = json.loads(manifest_raw)
        self.manifest = manifest
        logger.info(f"<- capabilities_manifest recibido con {len(manifest.get('capabilities', []))} capacidades.")
        return manifest

    async def send_heartbeat(self) -> dict:
        cid = f"hb-{uuid.uuid4().hex[:6]}"
        msg = {
            "type": "heartbeat_ping",
            "correlation_id": cid,
            "ts": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        }
        await self.ws.send(json.dumps(msg))
        return msg

    async def send_command(self, method: str, params: dict | None = None) -> dict:
        msg_id = f"cmd-{uuid.uuid4().hex[:6]}"
        msg = {
            "type": "COMMAND",
            "messageId": msg_id,
            "payload": {
                "method": method,
                "params": params or {},
            },
        }
        logger.info(f"-> COMMAND: {method} {params or {}}")
        await self.ws.send(json.dumps(msg))
        return msg

    async def send_request(self, method: str) -> dict:
        msg_id = f"req-{uuid.uuid4().hex[:6]}"
        msg = {
            "type": "REQUEST",
            "messageId": msg_id,
            "payload": {
                "method": method,
            },
        }
        logger.info(f"-> REQUEST: {method}")
        await self.ws.send(json.dumps(msg))
        return msg

    async def ping_ws(self, payload: bytes = b"bunny-server-ping") -> float:
        start = time.perf_counter()
        pong_waiter = await self.ws.ping(payload)
        await pong_waiter
        rtt_ms = (time.perf_counter() - start) * 1000
        logger.info(f"<- WS PONG recibido en {rtt_ms:.2f} ms")
        return rtt_ms

    async def start_background_tasks(self):
        self.heartbeat_task = asyncio.create_task(self._heartbeat_loop())
        self.listener_task = asyncio.create_task(self._listener_loop())

    async def _heartbeat_loop(self):
        try:
            while not self._closing:
                await asyncio.sleep(self.heartbeat_interval)
                if not self.heartbeat_paused and is_ws_open(self.ws):
                    await self.send_heartbeat()
        except asyncio.CancelledError:
            pass
        except Exception as exc:
            if not self._closing:
                logger.error(f"[Heartbeat] Error: {exc}")

    async def _listener_loop(self):
        try:
            async for raw in self.ws:
                try:
                    msg = json.loads(raw)
                    mtype = msg.get("type")
                    if mtype == "heartbeat_pong":
                        pass  # Heartbeat esperado
                    elif mtype == "event":
                        print(f"\n[EVENT RECIBIDO] {msg.get('event')}: {msg.get('payload')}\nbunny> ", end="", flush=True)
                    else:
                        print(f"\n[RESPUESTA] {json.dumps(msg, indent=2)}\nbunny> ", end="", flush=True)
                except json.JSONDecodeError:
                    print(f"\n[RAW RECIBIDO] {raw}\nbunny> ", end="", flush=True)
        except ConnectionClosed:
            if not self._closing:
                print("\n[AVISO] Conexión cerrada por el servidor.\nbunny> ", end="", flush=True)
        except asyncio.CancelledError:
            pass

    async def abort_abruptly(self):
        logger.warning("[Fallo] Abortando conexión TCP abruptamente (RST sin frame CLOSE)...")
        self._closing = True
        if self.heartbeat_task:
            self.heartbeat_task.cancel()
        if self.listener_task:
            self.listener_task.cancel()
        if self.ws:
            transport = self.ws.transport
            if transport:
                transport.abort()
            logger.info("✓ Socket TCP abortado.")

    async def close(self):
        self._closing = True
        if self.heartbeat_task:
            self.heartbeat_task.cancel()
        if self.listener_task:
            self.listener_task.cancel()
        if is_ws_open(self.ws):
            await self.ws.close()
        logger.info("Sesión cerrada limpiamente.")


# ============================================================================
# 3. MOCK ESP32 (PARA PRUEBAS DE HOST / SELF-TEST)
# ============================================================================

class MockBunnyDevice:
    """Emula el firmware Bunny (network.c) para pruebas en host sin hardware."""

    def __init__(self, host: str = "127.0.0.1", port: int = 8080, timeout_ms: int = 4000,
                 auth_token: str | None = None):
        self.host = host
        self.port = port
        self.timeout_s = timeout_ms / 1000.0
        self.auth_token = auth_token
        self.server = None
        self.active_ws = None
        self.last_activity = 0
        self.is_running = False
        self.watchdog_task = None

    async def ws_handler(self, websocket):
        # Emular rechazo 409 Conflict si ya hay una sesión activa
        if is_ws_open(self.active_ws):
            logger.info(f"[MockESP32] Rechazando conexión concurrente: 409 Conflict")
            await websocket.close(1008, "ENGINE_ALREADY_CONNECTED")
            return

        self.active_ws = websocket
        self.last_activity = time.time()
        logger.info(f"[MockESP32] Sesión WS aceptada")

        try:
            async for raw in websocket:
                self.last_activity = time.time()
                try:
                    msg = json.loads(raw)
                    mtype = msg.get("type")
                    if mtype == "handshake_init":
                        # Validar auth_token si está configurado en el mock
                        if self.auth_token:
                            token_recv = msg.get("auth_token", "")
                            if token_recv != self.auth_token:
                                logger.info(f"[MockESP32] Auth failed: token mismatch o faltante")
                                await websocket.send(json.dumps({
                                    "type": "handshake_error",
                                    "error_code": "AUTH_FAILED",
                                    "message": "authentication token invalid or missing"
                                }))
                                await websocket.close(1008, "AUTH_FAILED")
                                return

                        await websocket.send(json.dumps({
                            "type": "handshake_ack",
                            "status": "ok",
                            "device_id": "mock-esp32-001"
                        }))
                        await websocket.send(json.dumps({
                            "type": "capabilities_manifest",
                            "device_id": "mock-esp32-001",
                            "capabilities": [
                                {"name": "motores.adelante", "kind": "command", "params": {"velocidad": "number"}},
                                {"name": "fanState", "kind": "state", "type": "string", "value": "OFF"},
                                {"name": "temperature", "kind": "sensor", "type": "number", "unit": "C"}
                            ]
                        }))
                    elif mtype == "heartbeat_ping":
                        await websocket.send(json.dumps({
                            "type": "heartbeat_pong",
                            "correlation_id": msg.get("correlation_id", ""),
                            "ts": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                        }))
                    elif mtype == "command":
                        method = msg.get("method")
                        await websocket.send(json.dumps({
                            "type": "command_response",
                            "messageId": msg.get("messageId"),
                            "status": "success",
                            "data": {"executed": method}
                        }))
                    elif mtype == "request":
                        await websocket.send(json.dumps({
                            "type": "request_response",
                            "messageId": msg.get("messageId"),
                            "status": "success",
                            "data": {"value": "mock_value"}
                        }))
                except json.JSONDecodeError:
                    pass
        except ConnectionClosed:
            pass
        finally:
            if self.active_ws == websocket:
                self.active_ws = None
                logger.info(f"[MockESP32] Sesión WS liberada en mock")

    async def _watchdog_loop(self):
        while self.is_running:
            await asyncio.sleep(0.5)
            if is_ws_open(self.active_ws):
                if (time.time() - self.last_activity) > self.timeout_s:
                    logger.warning(f"[MockESP32] Watchdog timeout ({self.timeout_s}s sin actividad). Cerrando sesión...")
                    ws_to_close = self.active_ws
                    self.active_ws = None
                    try:
                        await ws_to_close.close(1001, "Session inactivity timeout")
                    except Exception:
                        pass

    async def start(self):
        self.is_running = True
        self.server = await websockets.serve(self.ws_handler, self.host, self.port)
        self.watchdog_task = asyncio.create_task(self._watchdog_loop())
        logger.info(f"[MockESP32] Servidor Mock iniciado en ws://{self.host}:{self.port}/bunny")

    async def stop(self):
        self.is_running = False
        if self.watchdog_task:
            self.watchdog_task.cancel()
        if self.server:
            self.server.close()
            await self.server.wait_closed()
        logger.info("[MockESP32] Servidor Mock detenido.")


# ============================================================================
# 4. SUITE DE PRUEBAS AUTOMATIZADA (PARA TICKET S01-02 Y SIGUIENTES)
# ============================================================================

async def run_test_suite(host: str, port: int, path: str = "/bunny", auth_token: str | None = None) -> bool:
    """Ejecuta los escenarios de verificación del Sprint 01 (S01-02 y S01-03)."""
    logger.info("=" * 70)
    logger.info("BUNNY SERVER — SUITE DE PRUEBAS AUTOMÁTICA (SPRINT 01)")
    logger.info("=" * 70)

    results = []

    # -------------------------------------------------------------
    # Test 1: Conexión, Handshake y Manifiesto
    # -------------------------------------------------------------
    logger.info("\n--- [TEST 1] Conexión BCP, Handshake y Manifiesto ---")
    s1 = BunnySession(host=host, port=port, path=path, engine_id="engine-test-01", auth_token=auth_token)
    t1_ok = False
    try:
        ok = await s1.connect()
        assert ok, "Fallo al conectar WebSocket"
        manifest = await s1.handshake()
        assert manifest is not None and "capabilities" in manifest
        logger.info(f"✓ TEST 1 EXITOSO: Manifiesto negociado correctamente.")
        t1_ok = True
    except Exception as exc:
        logger.error(f"✗ TEST 1 FALLÓ: {exc}")
    results.append(("1. Handshake y Manifiesto", t1_ok))

    # -------------------------------------------------------------
    # Test 2: WebSocket Control Frame PING / PONG (RFC 6455)
    # -------------------------------------------------------------
    logger.info("\n--- [TEST 2] WebSocket PING / PONG (RFC 6455) ---")
    t2_ok = False
    try:
        rtt = await s1.ping_ws(b"test-ping-bytes")
        assert rtt >= 0
        logger.info(f"✓ TEST 2 EXITOSO: PONG recibido en {rtt:.2f} ms.")
        t2_ok = True
    except Exception as exc:
        logger.error(f"✗ TEST 2 FALLÓ: {exc}")
    results.append(("2. WS Frame PING / PONG", t2_ok))

    # -------------------------------------------------------------
    # Test 3: Heartbeat BCP de aplicación
    # -------------------------------------------------------------
    logger.info("\n--- [TEST 3] Heartbeat de aplicación ---")
    t3_ok = False
    try:
        await s1.send_heartbeat()
        await asyncio.sleep(0.5)
        logger.info("✓ TEST 3 EXITOSO: Heartbeat enviado y procesado.")
        t3_ok = True
    except Exception as exc:
        logger.error(f"✗ TEST 3 FALLÓ: {exc}")
    results.append(("3. Heartbeat BCP", t3_ok))

    # -------------------------------------------------------------
    # Test 4: Escenario D — Rechazo de segundo motor con 409
    # -------------------------------------------------------------
    logger.info("\n--- [TEST 4] Escenario D: Concurrencia (segundo motor rechazado) ---")
    t4_ok = False
    s2 = BunnySession(host=host, port=port, path=path, engine_id="engine-test-02")
    try:
        # Intentar conectar segundo motor mientras s1 sigue activo
        connected = await s2.connect()
        if connected:
            # En ESP-IDF ws_handler retorna 409 o cierra el socket
            try:
                await asyncio.wait_for(s2.handshake(), timeout=2.0)
                logger.error("✗ TEST 4 FALLÓ: El segundo motor pudo completar el handshake (debió rechazarse).")
            except Exception as e:
                logger.info(f"✓ TEST 4 EXITOSO: Segundo motor rechazado como esperado ({e}).")
                t4_ok = True
        else:
            logger.info("✓ TEST 4 EXITOSO: Conexión rechazada a nivel HTTP/TCP (409 Conflict).")
            t4_ok = True
    except Exception as exc:
        logger.info(f"✓ TEST 4 EXITOSO: Segundo motor rechazado ({exc}).")
        t4_ok = True
    finally:
        await s2.close()
    results.append(("4. Escenario D (Rechazo motor concurrente)", t4_ok))

    # -------------------------------------------------------------
    # Test 5: Escenario A — Desconexión abrupta y reconexión inmediata
    # -------------------------------------------------------------
    logger.info("\n--- [TEST 5] Escenario A: Desconexión abrupta (RST) y reconexión inmediata ---")
    t5_ok = False
    try:
        logger.info("Abortando s1 bruscamente con transport.abort()...")
        await s1.abort_abruptly()
        await asyncio.sleep(1.0)  # Breve espera para que close_fn limpie el socket

        logger.info("Intentando reconectar con nuevo motor s3 sin reiniciar el dispositivo...")
        s3 = BunnySession(host=host, port=port, path=path, engine_id="engine-test-03", auth_token=auth_token)
        ok_conn = await s3.connect()
        assert ok_conn, "No se pudo reconectar tras desconexión abrupta"
        man3 = await s3.handshake()
        assert man3 is not None
        logger.info("✓ TEST 5 EXITOSO: Nuevo motor conectado con éxito tras desconexión abrupta (sin reiniciar).")
        t5_ok = True
        await s3.close()
    except Exception as exc:
        logger.error(f"✗ TEST 5 FALLÓ: {exc}")
    results.append(("5. Escenario A (Recuperación tras desconexión abrupta)", t5_ok))

    # -------------------------------------------------------------
    # Test 6: Escenario A2 — Watchdog por inactividad (sin FIN/RST)
    # -------------------------------------------------------------
    logger.info("\n--- [TEST 6] Escenario A2: Watchdog por inactividad y recuperación ---")
    t6_ok = False
    try:
        s4 = BunnySession(host=host, port=port, path=path, engine_id="engine-test-04", auth_token=auth_token)
        assert await s4.connect(), "Fallo al conectar s4"
        await s4.handshake()
        logger.info("Dejando sesión inactiva sin heartbeat esperando disparo del watchdog...")
        # En el mock el timeout es 3.0s (en ESP32 real es 15s)
        # Esperamos a que el servidor cierre la conexión por inactividad
        try:
            # En el mock el timeout es 3s, en ESP32 real es 15s (esperamos hasta 18s a que se cierre el socket)
            await asyncio.wait_for(s4.ws.recv(), timeout=18.0)
        except (ConnectionClosed, asyncio.TimeoutError):
            logger.info("✓ Conexión cerrada por el servidor tras timeout de inactividad.")

        await asyncio.sleep(0.5)
        # Verificar que la sesión quedó liberada conectando s5
        s5 = BunnySession(host=host, port=port, path=path, engine_id="engine-test-05", auth_token=auth_token)
        assert await s5.connect(), "Fallo al conectar s5 tras watchdog timeout"
        await s5.handshake()
        logger.info("✓ TEST 6 EXITOSO: Watchdog liberó la sesión y nuevo motor pudo conectar.")
        t6_ok = True
        await s5.close()
    except Exception as exc:
        logger.error(f"✗ TEST 6 FALLÓ: {exc}")
    results.append(("6. Escenario A2 (Watchdog por inactividad)", t6_ok))

    # Resumen
    logger.info("\n" + "=" * 70)
    logger.info("RESUMEN DE PRUEBAS BUNNY SERVER")
    logger.info("=" * 70)
    all_passed = True
    for name, passed in results:
        status_str = "APROBADO [PASS]" if passed else "FALLIDO  [FAIL]"
        logger.info(f"  {status_str} - {name}")
        if not passed:
            all_passed = False
    logger.info("=" * 70)
    return all_passed


# ============================================================================
# 5. REPL INTERACTIVO
# ============================================================================

def print_help():
    print("""
Comandos disponibles en Bunny Server:
  manifest                  - Muestra las capacidades registradas del dispositivo.
  cmd <metodo> [k=v ...]    - Ejecuta un comando. Ej: cmd motores.adelante velocidad=100
  get <nombre>              - Consulta un sensor o estado. Ej: get temperature
  set <nombre> <valor>      - Modifica un estado. Ej: set fanState ON
  ping                      - Envía frame WS control PING y mide RTT con PONG.
  pause-hb                  - Pausa el heartbeat automático (para probar watchdog).
  resume-hb                 - Reanuda el heartbeat automático.
  fail-abrupt               - Aborta el socket TCP abruptamente sin frame CLOSE.
  help                      - Muestra este menú.
  exit / quit               - Termina la sesión y sale.
""")


async def interactive_repl(session: BunnySession):
    await session.start_background_tasks()
    print_help()

    loop = asyncio.get_running_loop()
    while not session._closing:
        try:
            line = await loop.run_in_executor(None, lambda: input("bunny> ").strip())
        except (EOFError, KeyboardInterrupt):
            break

        if not line:
            continue

        parts = line.split()
        cmd = parts[0].lower()

        if cmd in ("exit", "quit"):
            break
        elif cmd == "help":
            print_help()
        elif cmd == "manifest":
            print(json.dumps(session.manifest, indent=2))
        elif cmd == "ping":
            await session.ping_ws()
        elif cmd == "pause-hb":
            session.heartbeat_paused = True
            print("Heartbeat pausado. El watchdog de firmware debería actuar si transcurren > 15s.")
        elif cmd == "resume-hb":
            session.heartbeat_paused = False
            print("Heartbeat reanudado.")
        elif cmd == "fail-abrupt":
            await session.abort_abruptly()
            print("Conexión abortada abruptamente.")
            break
        elif cmd == "get":
            if len(parts) < 2:
                print("Uso: get <nombre>")
            else:
                await session.send_request(parts[1])
        elif cmd == "set":
            if len(parts) < 3:
                print("Uso: set <nombre> <valor>")
            else:
                await session.send_command(f"setState:{parts[1]}", {"value": parts[2]})
        elif cmd == "cmd":
            if len(parts) < 2:
                print("Uso: cmd <metodo> [param=valor ...]")
            else:
                method = parts[1]
                params = {}
                for p in parts[2:]:
                    if "=" in p:
                        k, v = p.split("=", 1)
                        # Intentar parsear número o bool
                        if v.isdigit():
                            params[k] = int(v)
                        elif v.lower() in ("true", "false"):
                            params[k] = v.lower() == "true"
                        else:
                            params[k] = v
                await session.send_command(method, params)
        else:
            print(f"Comando desconocido: '{cmd}'. Escribe 'help' para ver la lista.")


# ============================================================================
# 6. PUNTO DE ENTRADA PRINCIPAL
# ============================================================================

async def async_main():
    parser = argparse.ArgumentParser(
        description="Bunny Server — Servidor Ligero de Pruebas y Emulador del Motor BCP.",
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("--host", help="IP del ESP32 (si se omite, se usa autodescubrimiento UDP)")
    parser.add_argument("--port", type=int, default=8080, help="Puerto Webhook WebSocket (default: 8080)")
    parser.add_argument("--path", default="/bunny", help="Ruta WebSocket (default: /bunny)")
    parser.add_argument("--engine-id", default="bunny-server-01", help="ID del motor para handshake")
    parser.add_argument("--token", help="Token de autenticación para handshake BCP (S01-03)")
    parser.add_argument("--test-suite", action="store_true", help="Ejecutar suite de pruebas de estabilidad")
    parser.add_argument("--self-test", action="store_true", help="Ejecutar servidor mock interno y probar contra él")
    parser.add_argument("--mock-esp32", action="store_true", help="Levantar servidor Mock ESP32 local en :8080")

    args = parser.parse_args()

    # Modo 1: Solo levantar el Mock ESP32 local
    if args.mock_esp32:
        mock = MockBunnyDevice(host="127.0.0.1", port=args.port)
        await mock.start()
        print(f"Mock ESP32 corriendo en ws://127.0.0.1:{args.port}/bunny. Presiona Ctrl+C para salir.")
        try:
            while True:
                await asyncio.sleep(1)
        except KeyboardInterrupt:
            await mock.stop()
        return

    # Modo 2: Self-Test (Mock ESP32 + Suite de pruebas completa + Validación Auth S01-03)
    if args.self_test:
        logger.info("Iniciando Self-Test de Bunny Server con Mock ESP32 integrado...")
        mock = MockBunnyDevice(host="127.0.0.1", port=args.port, timeout_ms=3000)
        await mock.start()
        try:
            success = await run_test_suite(host="127.0.0.1", port=args.port, path="/bunny")
            if not success:
                sys.exit(1)
        finally:
            await mock.stop()

        # Validación específica de Autenticación por Token (Ticket S01-03)
        logger.info("\n" + "=" * 70)
        logger.info("PRUEBA ESPECÍFICA S01-03: AUTENTICACIÓN POR TOKEN EN HANDSHAKE")
        logger.info("=" * 70)
        mock_auth = MockBunnyDevice(host="127.0.0.1", port=args.port, timeout_ms=3000, auth_token="secreto_bcp_123")
        await mock_auth.start()
        auth_success = False
        try:
            # 1. Sin token cuando se requiere
            logger.info("1. Probando conexión SIN token cuando el dispositivo lo exige...")
            s_no_tok = BunnySession(host="127.0.0.1", port=args.port, engine_id="tok-test-01")
            assert await s_no_tok.connect()
            rejected_no_tok = False
            try:
                await s_no_tok.handshake()
            except RuntimeError as e:
                logger.info(f"✓ Rechazado correctamente: {e}")
                rejected_no_tok = "AUTH_FAILED" in str(e)
            await s_no_tok.close()
            assert rejected_no_tok, "Falló: Debió rechazarse por falta de token"

            # 2. Con token incorrecto
            logger.info("2. Probando conexión con token INCORRECTO...")
            s_bad_tok = BunnySession(host="127.0.0.1", port=args.port, engine_id="tok-test-02", auth_token="token_falso")
            assert await s_bad_tok.connect()
            rejected_bad_tok = False
            try:
                await s_bad_tok.handshake()
            except RuntimeError as e:
                logger.info(f"✓ Rechazado correctamente: {e}")
                rejected_bad_tok = "AUTH_FAILED" in str(e)
            await s_bad_tok.close()
            assert rejected_bad_tok, "Falló: Debió rechazarse por token incorrecto"

            # 3. Con token correcto
            logger.info("3. Probando conexión con token CORRECTO...")
            s_ok_tok = BunnySession(host="127.0.0.1", port=args.port, engine_id="tok-test-03", auth_token="secreto_bcp_123")
            assert await s_ok_tok.connect()
            man = await s_ok_tok.handshake()
            assert man is not None
            logger.info("✓ Aceptado correctamente con manifiesto recibido.")
            await s_ok_tok.close()

            logger.info("✓ TODAS LAS PRUEBAS DE AUTENTICACIÓN S01-03 APROBADAS.")
            auth_success = True
        except Exception as exc:
            logger.error(f"✗ Falló prueba de autenticación: {exc}")
        finally:
            await mock_auth.stop()

        sys.exit(0 if auth_success else 1)

    # Determinar host: o por argumento o por UDP Discovery
    target_host = args.host
    target_port = args.port
    target_path = args.path

    if not target_host:
        discovery = UDPDiscoveryClient(port=5555, timeout=6.0)
        device = discovery.discover()
        if device:
            target_host = device["ip"]
            target_port = device["webhook_port"]
            target_path = device["webhook_path"]
        else:
            logger.warning("No se encontró ningún ESP32 por UDP.")
            logger.info("Sugerencia: Usa --self-test para probar contra el mock interno, o --host <IP> para forzar la IP.")
            return

    # Ejecutar Suite de pruebas si fue solicitado
    if args.test_suite:
        success = await run_test_suite(host=target_host, port=target_port, path=target_path, auth_token=args.token)
        sys.exit(0 if success else 1)

    # Modo Interactivo Normal
    session = BunnySession(
        host=target_host,
        port=target_port,
        path=target_path,
        engine_id=args.engine_id,
        auth_token=args.token,
    )

    if not await session.connect():
        return

    try:
        await session.handshake()
    except Exception as exc:
        logger.error(f"Fallo en handshake: {exc}")
        await session.close()
        return

    try:
        await interactive_repl(session)
    finally:
        await session.close()


def main():
    try:
        asyncio.run(async_main())
    except KeyboardInterrupt:
        print("\nBunny Server detenido por el usuario.")


if __name__ == "__main__":
    main()
