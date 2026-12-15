import asyncio
import contextlib
import http.server
import json
import socketserver
import threading

from common.structs import (
    MsgBox,
    Tab,
)
from external import (
    async_thread,
    error,
)
from modules import (
    callbacks,
    colors,
    globals,
    icons,
    msgbox,
    utils,
)

EXTENSION_SCHEMES = (
    "moz-extension://",
    "chrome-extension://",
    "safari-web-extension://",
)
ALLOWED_WEB_ORIGINS = (
    "https://f95zone.to",
    "https://www.f95zone.to",
)


def origin_allowed(origin: str | None):
    if not origin:
        return True
    if origin.startswith(EXTENSION_SCHEMES):
        return True
    return origin in ALLOWED_WEB_ORIGINS


server: socketserver.TCPServer = None
thread: threading.Thread = None


@contextlib.contextmanager
def setup():
    if globals.settings.rpc_enabled:
        start()
    try:
        yield
    finally:
        stop()


def start():
    global thread

    def run_loop():
        global server

        mdi_webfont = icons.font_path.read_bytes()

        class RPCHandler(http.server.SimpleHTTPRequestHandler):
            if not globals.debug:
                log_message = lambda *_, **__: None

            def deny_origin(self):
                if origin_allowed(self.headers.get("Origin")):
                    return False
                self.send_response(403)
                self.send_header("Content-Type", "text/plain")
                self.end_headers()
                self.wfile.write(b"Origin not allowed")
                return True

            def send_cors(self):
                origin = self.headers.get("Origin")
                if origin:
                    self.send_header("Access-Control-Allow-Origin", origin)
                    self.send_header("Vary", "Origin")

            def do_OPTIONS(self):
                if self.deny_origin():
                    return
                self.send_response(200, "ok")
                self.send_cors()
                self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
                self.send_header("Access-Control-Allow-Headers", "X-Requested-With, Content-Type")
                if self.headers.get("Access-Control-Request-Private-Network") == "true":
                    self.send_header("Access-Control-Allow-Private-Network", "true")
                self.end_headers()

            def send_resp(self, code: int, content_type: str = "application/octet-stream", headers: dict[str, str] = {}):
                self.send_response(code)
                self.send_cors()
                self.send_header("Content-Type", content_type)
                for key, value in headers.items():
                    self.send_header(key, value)
                self.end_headers()

            def send_json(self, code: int, data: list | dict):
                self.send_resp(code, "application/json")
                self.wfile.write(json.dumps(data).encode())

            def do_GET(self):
                if self.deny_origin():
                    return
                try:
                    match self.path:
                        case "/games":
                            self.send_json(200, [
                                {
                                    "id": g.id,
                                    "icon": g.tab.icon if g.tab else Tab.first_tab_label()[0],
                                    "color": colors.rgba_0_1_to_hex(g.tab.color) if g.tab and g.tab.color else "#FD5555",
                                    "notes": g.notes,
                                }
                                for g in globals.games.values()
                            ])
                            return
                        case "/tabs":
                            first_label = Tab.first_tab_label()
                            self.send_json(200, [
                                {
                                    "id": -1,  # -1 means the first tab (Default / New), i.e. no tab
                                    "icon": first_label[0],
                                    "name": first_label[2:],
                                    "color": "#FD5555",
                                },
                                *(
                                    {
                                        "id": t.id,
                                        "icon": t.icon,
                                        "name": t.name or "New Tab",
                                        "color": colors.rgba_0_1_to_hex(t.color) if t.color else "#FD5555",
                                    }
                                    for t in Tab.instances
                                ),
                            ])
                            return
                        case "/settings":
                            self.send_json(200, {
                                "icon_glow": globals.settings.ext_icon_glow,
                                "highlight_tags": globals.settings.ext_highlight_tags,
                                "tags_highlights": {t.text: h.value for t, h in globals.settings.tags_highlights.items()},
                            })
                            return
                        case "/assets/mdi-webfont.ttf":
                            self.send_resp(200, "font/ttf", headers={"Cache-Control": "public, max-age=3600"})
                            self.wfile.write(mdi_webfont)
                            return
                        case _:
                            self.send_resp(404)
                            return
                    self.send_resp(200)
                except Exception:
                    self.send_resp(500)

            def do_POST(self):
                if self.deny_origin():
                    return
                try:
                    match self.path:
                        case "/window/show":
                            globals.gui.show()
                        case "/window/hide":
                            globals.gui.hide()
                        case "/window/refresh_styles":
                            globals.gui.load_styles_from_toml()
                        case "/games/add":
                            body = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
                            if isinstance(body, dict):
                                # New format: {"urls": [...], "tab": <tab id or -1/null for first tab>}
                                urls = body.get("urls") or []
                                tab_id = body.get("tab")
                            else:
                                # Legacy format: plain list of urls
                                urls = body
                                tab_id = None
                            tab = Tab.get(tab_id) if tab_id not in (None, -1) else None
                            if matches := utils.extract_thread_matches("\n".join(urls)):
                                if not globals.settings.ext_background_add:
                                    globals.gui.show()
                                async def _add_game():
                                    await asyncio.sleep(0.1)
                                    # Only games that are actually new get moved, duplicates stay where they are
                                    new_ids = [m.id for m in matches if m.id not in globals.games]
                                    await callbacks.add_games(*matches)
                                    if tab:
                                        for game_id in new_ids:
                                            if game := globals.games.get(game_id):
                                                game.tab = tab
                                        globals.gui.recalculate_ids = True
                                async_thread.run(_add_game())
                        case _:
                            self.send_resp(404)
                            return
                    self.send_resp(200)
                except Exception:
                    self.send_resp(500)

        try:
            socketserver.TCPServer.allow_reuse_address = True
            socketserver.TCPServer.allow_reuse_port = True
            server = socketserver.TCPServer(("127.0.0.1", globals.rpc_port), RPCHandler)
        except Exception:
            raise msgbox.Exc(
                "RPC server error",
                f"Failed to start RPC server on localhost port {globals.rpc_port}:\n{error.text()}\n"
                "\n"
                "This means that the web browser extension will not work, while F95Checker\n"
                "itself should be unaffected. Some common causes are:\n"
                " - Antivirus or firewall"
                " - Docker\n"
                " - Hyper-V\n",
                MsgBox.warn,
                more=error.traceback()
            )

        server.serve_forever()

    thread = threading.Thread(target=run_loop, daemon=True)
    thread.start()


def stop():
    global server, thread
    if thread is not None and thread.is_alive() and server is not None:
        server.shutdown()
        server.server_close()
        thread.join()
    server = None
    thread = None
