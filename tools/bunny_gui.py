#!/usr/bin/env python3
"""
Bunny GUI — Interfaz Gráfica para Bunny Framework y Pruebas BCP.
Permite conectar al ESP32, enviar comandos (OLED, Relé, Motores) y ver logs en tiempo real.
"""

import sys
import json
import time
import uuid
import queue
import threading
import asyncio
import tkinter as tk
from tkinter import ttk, scrolledtext, messagebox

try:
    import websockets
    from websockets.exceptions import ConnectionClosed
except ImportError:
    print("Error: Se requiere la librería 'websockets'. Instálala con: pip install websockets")
    sys.exit(1)


def is_ws_open(ws) -> bool:
    """Comprueba si un socket WebSocket sigue abierto de forma compatible."""
    if ws is None:
        return False
    if hasattr(ws, "state"):
        try:
            from websockets.protocol import State
            return ws.state == State.OPEN
        except Exception:
            pass
    if hasattr(ws, "closed"):
        return not ws.closed
    return True


# ============================================================================
# CLIENTE WEBSOCKET EN HILO DE FONDO (ASYNCIO)
# ============================================================================

class BcpNetworkClient:
    def __init__(self, host, port, path, token, msg_queue):
        self.host = host
        self.port = port
        self.path = path
        self.token = token
        self.queue = msg_queue

        self.ws = None
        self.loop = None
        self.thread = None
        self.is_connected = False
        self._stop_event = threading.Event()

    def start(self):
        self._stop_event.clear()
        self.thread = threading.Thread(target=self._run_loop, daemon=True)
        self.thread.start()

    def stop(self):
        self._stop_event.set()
        if self.loop and self.loop.is_running():
            asyncio.run_coroutine_threadsafe(self._disconnect(), self.loop)

    def send_command(self, method, params=None):
        if not self.is_connected or not self.loop:
            self.queue.put(("ERROR", "No hay conexión activa con el ESP32"))
            return
        asyncio.run_coroutine_threadsafe(self._send_command_async(method, params or {}), self.loop)

    def send_request(self, method):
        if not self.is_connected or not self.loop:
            self.queue.put(("ERROR", "No hay conexión activa con el ESP32"))
            return
        asyncio.run_coroutine_threadsafe(self._send_request_async(method), self.loop)

    def ping(self):
        if not self.is_connected or not self.loop:
            self.queue.put(("ERROR", "No hay conexión activa con el ESP32"))
            return
        asyncio.run_coroutine_threadsafe(self._ping_async(), self.loop)

    def _run_loop(self):
        self.loop = asyncio.new_event_loop()
        asyncio.set_event_loop(self.loop)
        try:
            self.loop.run_until_complete(self._main_async())
        finally:
            self.loop.close()

    async def _main_async(self):
        uri = f"ws://{self.host}:{self.port}{self.path}"
        self.queue.put(("STATUS", f"Conectando a {uri}..."))

        try:
            async with websockets.connect(uri, close_timeout=2.0) as ws:
                self.ws = ws
                self.queue.put(("STATUS", "✓ Conexión TCP establecida. Enviando handshake BCP..."))

                # 1. Handshake
                h_init = {
                    "type": "handshake_init",
                    "engine_id": "bunny-gui-01",
                    "protocol_version": "0.1.0",
                    "capabilities": {
                        "supported_kinds": ["sensor", "command", "event", "state"]
                    },
                    "auth_token": self.token
                }
                await ws.send(json.dumps(h_init))
                self.queue.put(("OUT", f"-> handshake_init (engine=bunny-gui-01)"))

                # Recibir ack
                raw_ack = await ws.recv()
                ack = json.loads(raw_ack)
                if ack.get("type") == "handshake_error":
                    self.queue.put(("ERROR", f"✗ Autenticación rechazada: {ack.get('message', 'AUTH_FAILED')}"))
                    return

                self.queue.put(("IN", f"<- handshake_ack: status={ack.get('status')} device={ack.get('device_id')}"))

                # Recibir manifiesto
                raw_man = await ws.recv()
                man = json.loads(raw_man)
                self.queue.put(("IN", f"<- Manifiesto recibido ({len(raw_man)} bytes)"))
                self.queue.put(("MANIFEST", man))

                self.is_connected = True
                self.queue.put(("CONNECTED", ack.get("device_id", "esp32")))

                # Tareas de fondo: heartbeat y listener
                listener_task = asyncio.create_task(self._listener(ws))
                heartbeat_task = asyncio.create_task(self._heartbeat(ws))

                await listener_task
                heartbeat_task.cancel()

        except Exception as exc:
            self.queue.put(("ERROR", f"Fallo de conexión: {exc}"))
        finally:
            self.is_connected = False
            self.queue.put(("DISCONNECTED", "Desconectado"))

    async def _listener(self, ws):
        try:
            async for raw in ws:
                try:
                    msg = json.loads(raw)
                    mtype = msg.get("type", "")
                    if mtype == "heartbeat_pong":
                        continue
                    elif mtype == "RESPONSE":
                        status = msg.get("payload", {}).get("status", "")
                        data = msg.get("payload", {}).get("data", "")
                        self.queue.put(("IN", f"<- RESPONSE ({status}): {data}"))
                    elif mtype == "event":
                        self.queue.put(("EVENT", f"[EVENTO] {msg.get('event')}: {msg.get('payload')}"))
                    else:
                        self.queue.put(("IN", f"<- {json.dumps(msg)}"))
                except json.JSONDecodeError:
                    self.queue.put(("IN", f"<- RAW: {raw}"))
        except ConnectionClosed:
            self.queue.put(("INFO", "Conexión cerrada por el dispositivo."))
        except asyncio.CancelledError:
            pass

    async def _heartbeat(self, ws):
        try:
            while not self._stop_event.is_set():
                await asyncio.sleep(4.0)
                if is_ws_open(ws):
                    hb = {
                        "type": "heartbeat_ping",
                        "timestamp": str(int(time.time() * 1000))
                    }
                    await ws.send(json.dumps(hb))
        except asyncio.CancelledError:
            pass
        except Exception as e:
            if not self._stop_event.is_set():
                self.queue.put(("ERROR", f"Error en heartbeat: {e}"))

    async def _send_command_async(self, method, params):
        if not is_ws_open(self.ws):
            self.queue.put(("ERROR", "Socket WebSocket no está abierto"))
            return
        msg = {
            "type": "COMMAND",
            "messageId": f"cmd-{uuid.uuid4().hex[:6]}",
            "payload": {
                "method": method,
                "params": params
            }
        }
        await self.ws.send(json.dumps(msg))
        self.queue.put(("OUT", f"-> COMMAND: {method} {params}"))

    async def _send_request_async(self, method):
        if not is_ws_open(self.ws):
            self.queue.put(("ERROR", "Socket WebSocket no está abierto"))
            return
        msg = {
            "type": "REQUEST",
            "messageId": f"req-{uuid.uuid4().hex[:6]}",
            "payload": {
                "method": method
            }
        }
        await self.ws.send(json.dumps(msg))
        self.queue.put(("OUT", f"-> REQUEST: {method}"))

    async def _ping_async(self):
        if not is_ws_open(self.ws):
            return
        t0 = time.perf_counter()
        pong = await self.ws.ping(b"bunny-gui-ping")
        await pong
        rtt = (time.perf_counter() - t0) * 1000.0
        self.queue.put(("INFO", f"✓ WS Ping/Pong RTT: {rtt:.2f} ms"))

    async def _disconnect(self):
        if self.ws and self.ws.open:
            await self.ws.close()


# ============================================================================
# INTERFAZ GRÁFICA TKINTER
# ============================================================================

class BunnyGuiApp:
    def __init__(self, root):
        self.root = root
        self.root.title("Bunny Server — Panel de Control y Pruebas BCP")
        self.root.geometry("900x680")
        self.root.minsize(800, 600)

        # Configuración de estilos
        self.style = ttk.Style()
        self.style.theme_use("clam")

        self.msg_queue = queue.Queue()
        self.client = None

        self._build_ui()
        self._check_queue_loop()

    def _build_ui(self):
        # 1. Barra Superior: Conexión
        conn_frame = ttk.LabelFrame(self.root, text=" Conexión con Dispositivo (ESP32) ", padding=10)
        conn_frame.pack(fill=tk.X, padx=10, pady=5)

        ttk.Label(conn_frame, text="IP:").pack(side=tk.LEFT, padx=(0, 2))
        self.ent_host = ttk.Entry(conn_frame, width=15)
        self.ent_host.insert(0, "192.168.100.176")
        self.ent_host.pack(side=tk.LEFT, padx=(0, 10))

        ttk.Label(conn_frame, text="Puerto:").pack(side=tk.LEFT, padx=(0, 2))
        self.ent_port = ttk.Entry(conn_frame, width=6)
        self.ent_port.insert(0, "8080")
        self.ent_port.pack(side=tk.LEFT, padx=(0, 10))

        ttk.Label(conn_frame, text="Token:").pack(side=tk.LEFT, padx=(0, 2))
        self.ent_token = ttk.Entry(conn_frame, width=12, show="*")
        self.ent_token.insert(0, "secreto123")
        self.ent_token.pack(side=tk.LEFT, padx=(0, 15))

        self.btn_connect = ttk.Button(conn_frame, text="Conectar", command=self._toggle_connection)
        self.btn_connect.pack(side=tk.LEFT, padx=5)

        self.lbl_status = ttk.Label(conn_frame, text="● Desconectado", foreground="gray", font=("Arial", 9, "bold"))
        self.lbl_status.pack(side=tk.LEFT, padx=15)

        # 2. Contenedor Principal (Tabs + Consola)
        paned = ttk.PanedWindow(self.root, orient=tk.VERTICAL)
        paned.pack(fill=tk.BOTH, expand=True, padx=10, pady=5)

        # Cuaderno de Pestañas (Controles)
        notebook = ttk.Notebook(paned)
        paned.add(notebook, weight=3)

        # Pestaña 1: Pantalla OLED
        tab_display = ttk.Frame(notebook, padding=15)
        notebook.add(tab_display, text="  Pantalla OLED (SSD1306)  ")
        self._build_display_tab(tab_display)

        # Pestaña 2: Actuadores (Relé Fan y Motores)
        tab_actuators = ttk.Frame(notebook, padding=15)
        notebook.add(tab_actuators, text="  Actuadores (Fan & Motores)  ")
        self._build_actuators_tab(tab_actuators)

        # Pestaña 3: Sensores y Diagnóstico
        tab_sensors = ttk.Frame(notebook, padding=15)
        notebook.add(tab_sensors, text="  Sensores & Diagnóstico  ")
        self._build_sensors_tab(tab_sensors)

        # Consola de Logs Inferior
        log_frame = ttk.LabelFrame(paned, text=" Consola de Comunicación BCP (Tiempo Real) ", padding=5)
        paned.add(log_frame, weight=2)

        self.txt_log = scrolledtext.ScrolledText(log_frame, height=10, bg="#1E1E1E", fg="#D4D4D4",
                                                 insertbackground="white", font=("Consolas", 9))
        self.txt_log.pack(fill=tk.BOTH, expand=True)

        self.txt_log.tag_config("IN", foreground="#4EC9B0")      # Cyan para entradas
        self.txt_log.tag_config("OUT", foreground="#9CDCFE")     # Azul claro para salidas
        self.txt_log.tag_config("STATUS", foreground="#DCDCAA")  # Amarillo para estados
        self.txt_log.tag_config("ERROR", foreground="#F44747")   # Rojo para errores
        self.txt_log.tag_config("EVENT", foreground="#CE9178")   # Naranja para eventos

        btn_clear = ttk.Button(log_frame, text="Limpiar Consola", command=lambda: self.txt_log.delete("1.0", tk.END))
        btn_clear.pack(anchor=tk.E, pady=(2, 0))

    def _build_display_tab(self, parent):
        # Frame Dibujar Texto
        f_text = ttk.LabelFrame(parent, text=" Comando drawText (Escribir en Pantalla) ", padding=10)
        f_text.pack(fill=tk.X, pady=(0, 10))

        ttk.Label(f_text, text="Texto:").grid(row=0, column=0, sticky=tk.W, padx=5, pady=5)
        self.ent_oled_text = ttk.Entry(f_text, width=30)
        self.ent_oled_text.insert(0, "HOLA BUNNY!")
        self.ent_oled_text.grid(row=0, column=1, padx=5, pady=5)

        ttk.Label(f_text, text="Pos X:").grid(row=0, column=2, sticky=tk.W, padx=5, pady=5)
        self.ent_oled_x = ttk.Spinbox(f_text, from_=0, to=120, width=5)
        self.ent_oled_x.set("5")
        self.ent_oled_x.grid(row=0, column=3, padx=5, pady=5)

        ttk.Label(f_text, text="Pos Y:").grid(row=0, column=4, sticky=tk.W, padx=5, pady=5)
        self.ent_oled_y = ttk.Spinbox(f_text, from_=0, to=56, width=5)
        self.ent_oled_y.set("20")
        self.ent_oled_y.grid(row=0, column=5, padx=5, pady=5)

        btn_draw = ttk.Button(f_text, text="🖋️ Enviar Texto a OLED", command=self._send_draw_text)
        btn_draw.grid(row=0, column=6, padx=15, pady=5)

        # Frame Limpiar Pantalla
        f_fill = ttk.LabelFrame(parent, text=" Comando fillScreen (Rellenar / Limpiar Pantalla) ", padding=10)
        f_fill.pack(fill=tk.X, pady=5)

        ttk.Label(f_fill, text="Color:").pack(side=tk.LEFT, padx=5)
        self.cmb_color = ttk.Combobox(f_fill, values=["black", "white"], width=10, state="readonly")
        self.cmb_color.set("black")
        self.cmb_color.pack(side=tk.LEFT, padx=5)

        btn_fill = ttk.Button(f_fill, text="🧹 Aplicar Fondo / Limpiar", command=self._send_fill_screen)
        btn_fill.pack(side=tk.LEFT, padx=15)

        # Guía rápida
        guide_text = (
            "📌 Guía OLED SSD1306:\n"
            "• Resolución: 128 píxeles de ancho (X: 0-127) × 64 píxeles de alto (Y: 0-63).\n"
            "• 'black' apaga los píxeles (limpia la pantalla), 'white' enciende todos los píxeles.\n"
            "• El texto se dibuja en píxeles blancos sobre fondo negro por defecto."
        )
        ttk.Label(parent, text=guide_text, foreground="#555", justify=tk.LEFT).pack(anchor=tk.W, pady=10)

    def _build_actuators_tab(self, parent):
        # Relé Ventilador (fanState)
        f_fan = ttk.LabelFrame(parent, text=" Ventilador / Relé (GPIO 15) ", padding=10)
        f_fan.pack(fill=tk.X, pady=(0, 10))

        ttk.Label(f_fan, text="Comando setFanState:").pack(side=tk.LEFT, padx=5)
        btn_fan_on = ttk.Button(f_fan, text="⚡ Encender (ON)", command=lambda: self._send_fan("ON"))
        btn_fan_on.pack(side=tk.LEFT, padx=10)

        btn_fan_off = ttk.Button(f_fan, text="⭕ Apagar (OFF)", command=lambda: self._send_fan("OFF"))
        btn_fan_off.pack(side=tk.LEFT, padx=10)

        # Motores
        f_motor = ttk.LabelFrame(parent, text=" Control de Motores (PWM GPIO 18) ", padding=10)
        f_motor.pack(fill=tk.X, pady=10)

        ttk.Label(f_motor, text="Velocidad (%):").grid(row=0, column=0, padx=5, pady=5)
        self.scale_speed = ttk.Scale(f_motor, from_=0, to=100, orient=tk.HORIZONTAL, length=200)
        self.scale_speed.set(50)
        self.scale_speed.grid(row=0, column=1, padx=5, pady=5)

        self.lbl_speed_val = ttk.Label(f_motor, text="50%")
        self.lbl_speed_val.grid(row=0, column=2, padx=5, pady=5)
        self.scale_speed.config(command=lambda v: self.lbl_speed_val.config(text=f"{int(float(v))}%"))

        btn_motor_set = ttk.Button(f_motor, text="Aplicar Velocidad", command=self._send_motor_speed)
        btn_motor_set.grid(row=0, column=3, padx=10, pady=5)

        btn_motor_stop = ttk.Button(f_motor, text="🛑 Detener Motores (stopMotors)", command=self._send_motor_stop)
        btn_motor_stop.grid(row=0, column=4, padx=10, pady=5)

    def _build_sensors_tab(self, parent):
        f_sensors = ttk.LabelFrame(parent, text=" Consulta de Sensores ", padding=10)
        f_sensors.pack(fill=tk.X, pady=(0, 10))

        btn_temp = ttk.Button(f_sensors, text="🌡️ Consultar Sensor de Temperatura",
                              command=lambda: self._send_request("temperature"))
        btn_temp.pack(side=tk.LEFT, padx=5)

        btn_fan_state = ttk.Button(f_sensors, text="🔍 Consultar Estado fanState",
                                  command=lambda: self._send_request("getState:fanState"))
        btn_fan_state.pack(side=tk.LEFT, padx=10)

        f_diag = ttk.LabelFrame(parent, text=" Diagnóstico de Conexión ", padding=10)
        f_diag.pack(fill=tk.X, pady=10)

        btn_ping = ttk.Button(f_diag, text="📶 WebSocket PING / PONG", command=self._send_ping)
        btn_ping.pack(side=tk.LEFT, padx=5)

        ttk.Label(f_diag, text="Envía un frame de control PING y mide el tiempo de respuesta (RTT)").pack(side=tk.LEFT, padx=10)

    # ========================================================================
    # EVENTOS Y ACCIONES DE INTERFAZ
    # ========================================================================

    def _toggle_connection(self):
        if self.client and self.client.is_connected:
            self.client.stop()
            self.client = None
            self._set_status(False)
        else:
            host = self.ent_host.get().strip()
            port = int(self.ent_port.get().strip())
            token = self.ent_token.get().strip()

            self.client = BcpNetworkClient(host=host, port=port, path="/bunny", token=token, msg_queue=self.msg_queue)
            self.client.start()
            self.lbl_status.config(text="● Conectando...", foreground="#E5C07B")

    def _send_draw_text(self):
        text = self.ent_oled_text.get()
        x = int(self.ent_oled_x.get())
        y = int(self.ent_oled_y.get())
        if self.client:
            self.client.send_command("drawText", {"text": text, "x": x, "y": y})

    def _send_fill_screen(self):
        color = self.cmb_color.get()
        if self.client:
            self.client.send_command("fillScreen", {"color": color})

    def _send_fan(self, state):
        if self.client:
            self.client.send_command("setFanState", {"state": state})

    def _send_motor_speed(self):
        speed = int(float(self.scale_speed.get()))
        if self.client:
            self.client.send_command("setMotorSpeed", {"percent": speed})

    def _send_motor_stop(self):
        self.scale_speed.set(0)
        self.lbl_speed_val.config(text="0%")
        if self.client:
            self.client.send_command("stopMotors", {})

    def _send_request(self, name):
        if self.client:
            self.client.send_request(name)

    def _send_ping(self):
        if self.client:
            self.client.ping()

    def _set_status(self, connected, device_id=""):
        if connected:
            self.lbl_status.config(text=f"● Conectado ({device_id})", foreground="#98C379")
            self.btn_connect.config(text="Desconectar")
        else:
            self.lbl_status.config(text="● Desconectado", foreground="gray")
            self.btn_connect.config(text="Conectar")

    def _log(self, tag, message):
        timestamp = time.strftime("%H:%M:%S")
        self.txt_log.insert(tk.END, f"{timestamp} {message}\n", tag)
        self.txt_log.see(tk.END)

    def _check_queue_loop(self):
        while not self.msg_queue.empty():
            try:
                tag, msg = self.msg_queue.get_nowait()
                if tag == "CONNECTED":
                    self._set_status(True, msg)
                elif tag == "DISCONNECTED":
                    self._set_status(False)
                    self._log("STATUS", f"[INFO] {msg}")
                elif tag == "MANIFEST":
                    self._log("STATUS", f"[MANIFIESTO] Recibidas capacidades de {msg.get('device_id', 'dispositivo')}")
                else:
                    self._log(tag, msg)
            except queue.Empty:
                break
        self.root.after(100, self._check_queue_loop)


def main():
    root = tk.Tk()
    app = BunnyGuiApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
