#!/usr/bin/env python3
"""Serve the production interface with a simulated local API."""
import argparse
from datetime import datetime, timedelta, timezone
from http.cookies import SimpleCookie
from http.server import SimpleHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import re
import secrets
from time import monotonic, time
from urllib.parse import parse_qs

WEB = Path(__file__).resolve().parents[1] / "web"
VERSION = re.search(r'RIEGO_VERSION="([^"]+)"', (WEB.parent / "platformio.ini").read_text())[1]


class Demo:
    def __init__(self, access):
        self.setup = access == "setup"
        self.direct = access != "home"
        self.password = "" if self.setup else "demo1234"
        self.token = secrets.token_hex(16)
        self.started = monotonic()
        self.schedule = dict(enabled=not self.setup, minute=390, days=0b0010101,
                             zone1=12, zone2=8, offset=-180)
        self.ap = "Riego"
        self.router = dict(enabled=False, ssid="", networks=[], scan="")
        self.utc_adjustment = 0
        self.phase = 0
        self.following = 0
        self.deadline = 0
        self.next = -1
        self.plan()

    def utc(self):
        return int(time()) + self.utc_adjustment

    def plan(self):
        self.next = -1
        if not self.schedule["enabled"]:
            return
        zone = timezone(timedelta(minutes=self.schedule["offset"]))
        now = datetime.fromtimestamp(self.utc(), zone)
        first = now.replace(hour=0, minute=0, second=0, microsecond=0)
        first += timedelta(minutes=self.schedule["minute"])
        for day in range(8):
            candidate = first + timedelta(days=day)
            if candidate > now and self.schedule["days"] & (1 << candidate.weekday()):
                self.next = int(candidate.timestamp())
                break

    def update(self):
        now = monotonic()
        was_busy = self.phase != 0
        if self.phase and self.deadline <= now:
            if self.phase == 1 and self.following:
                self.phase = 2
                self.deadline = now + 1
            elif self.phase == 2:
                self.phase = 3
                self.deadline = now + self.following * 60
                self.following = 0
            else:
                self.stop()
        if self.next >= 0 and self.utc() >= self.next:
            if self.utc() - self.next <= 2 and not was_busy:
                self.phase = 1
                self.deadline = now + self.schedule["zone1"] * 60
                self.following = self.schedule["zone2"]
            self.plan()

    def stop(self):
        self.phase = 0
        self.following = 0
        self.deadline = 0

    def status(self):
        self.update()
        return dict(version=VERSION, utc=self.utc(), rtc="Válido (simulado)", next=self.next,
                    phase=self.phase, remaining=max(0, int(self.deadline - monotonic() + .999)),
                    storageError=False, uptime=int(monotonic() - self.started), schedule=self.schedule)

    def settings(self):
        connected = self.router["enabled"]
        return dict(self.router, ap=self.ap, direct=self.direct,
                    state="Conectado (simulado)" if connected else "Deshabilitado",
                    ip="192.168.1.80" if connected else "", mdns="riego.local" if connected else "",
                    rssi=-54 if connected else None)


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(WEB), **kwargs)

    @property
    def demo(self):
        return self.server.demo

    def result(self, data, code=200, cookie=False):
        payload = json.dumps(data, ensure_ascii=False).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(payload)))
        self.send_header("Cache-Control", "no-store")
        if cookie:
            self.send_header("Set-Cookie", f"riego_session={self.demo.token}; Path=/; Max-Age=2592000; HttpOnly; SameSite=Strict")
        self.end_headers()
        self.wfile.write(payload)

    def access(self):
        if self.demo.setup:
            return "setup"
        if self.demo.direct:
            return "authorized"
        cookies = SimpleCookie(self.headers.get("Cookie", ""))
        cookie = cookies.get("riego_session")
        return "authorized" if cookie and cookie.value == self.demo.token else "login"

    def do_GET(self):
        if self.path in ("/", "/style.css", "/app.js"):
            super().do_GET()
        elif self.path == "/api/access":
            self.result(dict(access=self.access(), version=VERSION, demo=True))
        elif self.access() != "authorized":
            self.result(dict(error="Acceso restringido."), 403 if self.demo.setup else 401)
        elif self.path == "/api/status":
            self.result(self.demo.status())
        elif self.path == "/api/settings":
            self.result(self.demo.settings())
        else:
            self.result(dict(error="Ruta desconocida."), 404)

    def do_POST(self):
        origin = self.headers.get("Origin")
        expected_origin = f"http://{self.headers.get('Host')}"
        if self.headers.get("X-Riego") != "1" or (origin and origin != expected_origin):
            self.result(dict(error="Solicitud rechazada."), 403)
            return
        length = int(self.headers.get("Content-Length", "0"))
        if length > 1024 or self.headers.get_content_type() != "application/x-www-form-urlencoded":
            self.result(dict(error="Solicitud inválida."), 400)
            return
        fields = parse_qs(self.rfile.read(length).decode(), keep_blank_values=True)
        get = lambda key: fields.get(key, [""])[0]

        def number(key, low, high):
            value = int(get(key))
            if value < low or value > high:
                raise ValueError
            return value

        demo = self.demo
        demo.update()
        path = self.path
        mode = self.access()
        if path == "/api/login" and mode == "login":
            if get("password") == demo.password:
                self.result(dict(ok=True), cookie=True)
            else:
                self.result(dict(error="Contraseña incorrecta."), 401)
            return
        if path == "/api/access" and mode in ("setup", "authorized"):
            password, name = get("password"), get("name")
            if ((mode == "setup" or password) and
                (not 8 <= len(password) <= 63 or password == "riego123" or
                 any(not 32 <= ord(character) <= 126 for character in password))):
                self.result(dict(error="Elegí una contraseña personal válida."), 400)
                return
            if len(name.encode()) > 32:
                self.result(dict(error="El nombre de la red es demasiado largo."), 400)
                return
            changed = (name and name != demo.ap) or (password and password != demo.password)
            demo.ap = name or demo.ap
            if password and password != demo.password:
                demo.password, demo.token = password, secrets.token_hex(16)
            demo.setup = False
            self.result(dict(ok=True, reconnect=bool(demo.direct and changed), name=demo.ap),
                        cookie=not demo.direct and bool(password))
            return
        if mode != "authorized":
            self.result(dict(error="Acceso restringido."), 403)
            return

        try:
            if path == "/api/automatic":
                demo.schedule["enabled"] = bool(number("enabled", 0, 1))
                if not demo.schedule["enabled"]:
                    demo.stop()
                demo.plan()
            elif path == "/api/schedule":
                demo.schedule.update(minute=number("minute", 0, 1439), days=number("days", 0, 127),
                                     zone1=number("zone1", 1, 60), zone2=number("zone2", 1, 60))
                demo.plan()
            elif path == "/api/manual":
                if demo.phase:
                    self.result(dict(error="El controlador está ocupado."), 409)
                    return
                zone = number("zone", 1, 2)
                demo.phase = 1 if zone == 1 else 3
                demo.deadline = monotonic() + demo.schedule[f"zone{zone}"] * 60
            elif path == "/api/stop":
                demo.stop()
            elif path == "/api/sync":
                demo.utc_adjustment = number("utc", 1704067200, 2145916799) - int(time())
                demo.plan()
            elif path == "/api/offset":
                demo.schedule["offset"] = number("offset", -720, 840)
                demo.plan()
            elif path == "/api/scan":
                demo.router.update(networks=["Casa", "Patio", "Invitados"], scan="Elegí una red o ingresá su nombre.")
                self.result(dict(ok=True))
                return
            elif path == "/api/router":
                if get("forget") == "1":
                    demo.router.update(enabled=False, ssid="")
                else:
                    enabled = bool(number("enabled", 0, 1))
                    ssid = get("ssid") or demo.router["ssid"]
                    if enabled and not ssid or len(ssid.encode()) > 32:
                        raise ValueError
                    demo.router.update(enabled=enabled, ssid=ssid)
                self.result(dict(ok=True))
                return
            else:
                self.result(dict(error="Ruta desconocida."), 404)
                return
        except ValueError:
            self.result(dict(error="Datos fuera de rango."), 400)
            return
        self.result(demo.status())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--access", choices=("direct", "setup", "home"), default="direct")
    args = parser.parse_args()
    with HTTPServer(("127.0.0.1", args.port), Handler) as server:
        server.demo = Demo(args.access)
        print(f"Demostración de Riego en http://127.0.0.1:{server.server_port}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
