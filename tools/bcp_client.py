#!/usr/bin/env python3
"""
tools/bcp_client.py — Cliente de prueba para Bunny Communication Protocol (BCP).

Herramienta de depuración y verificación de sesiones WebSocket sobre ESP32.
Soporta:
  - Handshake BCP de aplicación (handshake_init -> handshake_ack + capabilities_manifest)
  - Heartbeat periódico (heartbeat_ping -> heartbeat_pong)
  - PING / PONG a nivel WebSocket (frames de control RFC 6455)
  - Envío de COMMAND y REQUEST tipados
  - Desconexión abrupta (--abrupt): cierra el socket TCP directamente sin enviar frame CLOSE
"""

import argparse
import asyncio
import json
import logging
import sys
import time
import uuid

try:
    import websockets
except ImportError:
    print("Error: Se requiere la librería 'websockets'. Instálala con: pip install websockets", file=sys.stderr)
    sys.exit(1)

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(message)s",
    datefmt="%H:%M:%S",
)
logger = logging.getLogger("bcp_client")


async def perform_handshake(ws, engine_id: str, protocol_version: str = "0.1.0", auth_token: str | None = None) -> dict:
    """Envía handshake_init y espera handshake_ack y capabilities_manifest."""
    msg = {
        "type": "handshake_init",
        "engine_id": engine_id,
        "protocol_version": protocol_version,
        "capabilities": {
            "supported_kinds": ["sensor", "command", "event", "state"]
        }
    }
    if auth_token:
        msg["auth_token"] = auth_token

    logger.info(f"-> Enviando handshake_init (engine_id={engine_id})...")
    await ws.send(json.dumps(msg))

    ack_raw = await ws.recv()
    ack = json.loads(ack_raw)
    logger.info(f"<- Recibido: {ack}")

    if ack.get("type") == "handshake_error":
        raise RuntimeError(f"Handshake rechazado: {ack.get('error_code')} - {ack.get('message')}")

    if ack.get("type") != "handshake_ack":
        logger.warning(f"Respuesta inesperada al handshake: {ack}")

    # El firmware envía inmediatamente el manifiesto de capacidades
    manifest_raw = await ws.recv()
    manifest = json.loads(manifest_raw)
    caps = manifest.get('capabilities', {})
    total_caps = sum(len(v) for v in caps.values()) if isinstance(caps, dict) else len(caps)
    logger.info(f"<- Manifiesto recibido: device_id={manifest.get('device_id')}, "
                f"capacidades={total_caps}")
    return manifest


async def send_heartbeat(ws, correlation_id: str | None = None) -> dict:
    """Envía un mensaje de heartbeat semántico BCP."""
    cid = correlation_id or f"hb-{uuid.uuid4().hex[:8]}"
    msg = {
        "type": "heartbeat_ping",
        "correlation_id": cid,
        "ts": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    }
    logger.info(f"-> Enviando heartbeat_ping (correlation_id={cid})...")
    await ws.send(json.dumps(msg))
    while True:
        resp_raw = await ws.recv()
        resp = json.loads(resp_raw)
        if resp.get("type") == "EVENT":
            logger.info(f"<- EVENT recibido: {resp}")
            continue
        logger.info(f"<- Recibido heartbeat: {resp}")
        return resp


async def send_command(ws, method: str, params: dict | None = None, message_id: str | None = None) -> tuple[dict, str]:
    """Envía un mensaje COMMAND según especificación BCP."""
    msg_id = message_id or f"cmd-{uuid.uuid4().hex[:8]}"
    msg = {
        "type": "COMMAND",
        "messageId": msg_id,
        "payload": {
            "method": method,
            "params": params or {},
        },
    }
    logger.info(f"-> Enviando COMMAND (messageId={msg_id}): method={method}, params={params}...")
    await ws.send(json.dumps(msg))
    resp_raw = await ws.recv()
    resp = json.loads(resp_raw)
    logger.info(f"<- Respuesta COMMAND: {resp}")
    logger.info(f"<- Respuesta cruda: {resp_raw}")
    return resp, resp_raw


async def send_request(ws, method: str, message_id: str | None = None) -> tuple[dict, str]:
    """Envía un mensaje REQUEST según especificación BCP."""
    msg_id = message_id or f"req-{uuid.uuid4().hex[:8]}"
    msg = {
        "type": "REQUEST",
        "messageId": msg_id,
        "payload": {
            "method": method,
        },
    }
    logger.info(f"-> Enviando REQUEST (messageId={msg_id}): method={method}...")
    await ws.send(json.dumps(msg))
    resp_raw = await ws.recv()
    resp = json.loads(resp_raw)
    logger.info(f"<- Respuesta REQUEST: {resp}")
    logger.info(f"<- Respuesta cruda: {resp_raw}")
    return resp, resp_raw


async def send_ws_ping(ws, payload: bytes = b"bunny-ping") -> float:
    """Envía un frame de control WS PING y mide el tiempo de respuesta hasta PONG."""
    logger.info(f"-> Enviando WS frame PING (payload={payload!r})...")
    start = time.perf_counter()
    pong_waiter = await ws.ping(payload)
    await pong_waiter
    rtt_ms = (time.perf_counter() - start) * 1000
    logger.info(f"<- WS PONG recibido en {rtt_ms:.2f} ms")
    return rtt_ms


async def client_session(args):
    uri = f"ws://{args.host}:{args.port}{args.path}"
    logger.info(f"Conectando a {uri}...")

    async with websockets.connect(uri) as ws:
        logger.info("✓ Conexión TCP y handshake WebSocket HTTP establecidos")

        # 1. Handshake BCP
        if not args.skip_handshake:
            await perform_handshake(ws, engine_id=args.engine_id, auth_token=args.token)

        # 2. Frame PING si se solicitó
        if args.ping:
            await send_ws_ping(ws)

        # 3. Comandos o Requests si se solicitaron
        repeat_count = max(1, args.repeat)
        if args.command:
            params = json.loads(args.params) if args.params else {}
            for r in range(repeat_count):
                if repeat_count > 1:
                    logger.info(f"--- Repetición {r + 1}/{repeat_count} de COMMAND ---")
                await send_command(ws, method=args.command, params=params, message_id=args.message_id)

        if args.set_state:
            val = args.set_value if args.set_value is not None else ""
            try:
                parsed_val = json.loads(val)
            except (json.JSONDecodeError, TypeError):
                parsed_val = val
            for r in range(repeat_count):
                if repeat_count > 1:
                    logger.info(f"--- Repetición {r + 1}/{repeat_count} de setState ---")
                await send_command(ws, method=f"setState:{args.set_state}", params={"value": parsed_val}, message_id=args.message_id)

        if args.request:
            for r in range(repeat_count):
                if repeat_count > 1:
                    logger.info(f"--- Repetición {r + 1}/{repeat_count} de REQUEST ---")
                await send_request(ws, method=args.request, message_id=args.message_id)

        if args.get_state:
            for r in range(repeat_count):
                if repeat_count > 1:
                    logger.info(f"--- Repetición {r + 1}/{repeat_count} de getState ---")
                await send_request(ws, method=f"getState:{args.get_state}", message_id=args.message_id)

        # 4. Heartbeats periódicos por duración indicada
        if args.duration > 0 or args.heartbeat:
            interval = args.heartbeat_interval
            elapsed = 0.0
            total_duration = max(args.duration, interval if args.heartbeat else 0)
            logger.info(f"Iniciando ciclo de heartbeats por {total_duration:.1f} s (intervalo {interval:.1f} s)...")

            while elapsed < total_duration:
                await send_heartbeat(ws)
                sleep_time = min(interval, total_duration - elapsed)
                if sleep_time <= 0:
                    break
                t_end = time.time() + sleep_time
                while time.time() < t_end:
                    rem = t_end - time.time()
                    try:
                        resp_raw = await asyncio.wait_for(ws.recv(), timeout=rem)
                        resp = json.loads(resp_raw)
                        if resp.get("type") == "EVENT":
                            logger.info(f"<- EVENT recibido: {resp}")
                        else:
                            logger.info(f"<- Mensaje recibido: {resp}")
                    except asyncio.TimeoutError:
                        break
                elapsed += sleep_time

        # 5. Desconexión abrupta o limpia
        if args.abrupt:
            logger.warning("Desconexión abrupta solicitada: cerrando socket TCP sin frame CLOSE...")
            # Forzar cierre abrupto del socket TCP subyacente sin enviar WebSocket CLOSE frame
            transport = ws.transport
            if transport:
                transport.abort()
            logger.warning("✓ Socket TCP abortado abruptamente.")
            return

        logger.info("Cerrando sesión WebSocket de forma limpia (frame CLOSE)...")


def main():
    parser = argparse.ArgumentParser(
        description="Cliente de prueba para Bunny Communication Protocol (BCP).",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Ejemplos de uso:
  # Handshake y cierre limpio:
  python tools/bcp_client.py --host 192.168.1.50

  # Conectar y desconectarse de forma ABRUPTA (sin frame CLOSE):
  python tools/bcp_client.py --host 192.168.1.50 --abrupt

  # Mantener sesión viva por 300 segundos con heartbeat activo:
  python tools/bcp_client.py --host 192.168.1.50 --duration 300 --heartbeat-interval 5

  # Probar WS frame PING/PONG:
  python tools/bcp_client.py --host 192.168.1.50 --ping

  # Enviar comando tipado:
  python tools/bcp_client.py --host 192.168.1.50 --command setMotorSpeed --params '{"percent": 50}'

  # Leer o escribir estados (S01-04):
  python tools/bcp_client.py --host 192.168.1.50 --set-state fanState --set-value ON
  python tools/bcp_client.py --host 192.168.1.50 --get-state fanState

  # Enviar request de estado (equivalente directo BCP):
  python tools/bcp_client.py --host 192.168.1.50 --request getState:fanState
        """
    )
    parser.add_argument("--host", default="127.0.0.1", help="Dirección IP o host del ESP32 (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=8080, help="Puerto del webhook WebSocket (default: 8080)")
    parser.add_argument("--path", default="/bunny", help="Ruta del WebSocket (default: /bunny)")
    parser.add_argument("--engine-id", default="engine-test-01", help="Identificador del motor (default: engine-test-01)")
    parser.add_argument("--token", help="Token de autenticación para handshake BCP (S01-03)")
    parser.add_argument("--skip-handshake", action="store_true", help="Omitir el handshake de aplicación BCP")
    parser.add_argument("--heartbeat", action="store_true", help="Enviar un heartbeat de prueba")
    parser.add_argument("--heartbeat-interval", type=float, default=5.0, help="Intervalo en segundos entre heartbeats (default: 5.0)")
    parser.add_argument("--duration", type=float, default=0.0, help="Duración en segundos para mantener la sesión viva (default: 0)")
    parser.add_argument("--ping", action="store_true", help="Enviar un frame de control PING y esperar PONG")
    parser.add_argument("--command", help="Nombre del método del comando a ejecutar")
    parser.add_argument("--params", help="Parámetros del comando en formato JSON string")
    parser.add_argument("--message-id", help="Identificador messageId fijo para pruebas de idempotencia")
    parser.add_argument("--repeat", type=int, default=1, help="Número de veces a enviar la petición con el mismo messageId (default: 1)")
    parser.add_argument("--set-state", help="Nombre del estado a escribir vía setState:<name>")
    parser.add_argument("--set-value", help="Valor a escribir en el estado")
    parser.add_argument("--request", help="Nombre del método del request a consultar (ej. getState:fanState)")
    parser.add_argument("--get-state", help="Nombre del estado a consultar vía getState:<name>")
    parser.add_argument("--abrupt", action="store_true", help="Cerrar el socket TCP de forma abrupta sin frame CLOSE")

    args = parser.parse_args()

    try:
        asyncio.run(client_session(args))
    except KeyboardInterrupt:
        logger.info("Interrumpido por el usuario.")
    except Exception as exc:
        logger.error(f"Error en la sesión: {exc}")
        sys.exit(1)


if __name__ == "__main__":
    main()
