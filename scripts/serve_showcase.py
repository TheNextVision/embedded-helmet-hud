"""Local static HTTP server for the PC 3D Showcase Landing Page."""
import functools
import http.server
import mimetypes
import pathlib
import socket
import sys
import threading
import webbrowser

ROOT = pathlib.Path(__file__).resolve().parents[1]

# Ensure GLB, WASM, and JS modules always return exact MIME types on Windows
mimetypes.add_type("model/gltf-binary", ".glb")
mimetypes.add_type("application/wasm", ".wasm")
mimetypes.add_type("application/javascript", ".js")
mimetypes.add_type("application/javascript", ".mjs")


class ShowcaseHandler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".glb": "model/gltf-binary",
        ".wasm": "application/wasm",
        ".js": "application/javascript",
        ".mjs": "application/javascript",
        ".css": "text/css; charset=utf-8",
        ".html": "text/html; charset=utf-8",
    }

    def do_GET(self):
        if self.path == "/" or self.path == "":
            self.send_response(302)
            self.send_header("Location", "/showcase/")
            self.end_headers()
            return
        super().do_GET()

    def send_head(self):
        # Never answer with 304: while iterating on the page a same-second
        # Last-Modified can hand the browser an old stylesheet or module.
        for name in ("If-Modified-Since", "If-None-Match"):
            if name in self.headers:
                del self.headers[name]
        return super().send_head()

    def end_headers(self):
        self.send_header("Cache-Control", "no-store, must-revalidate")
        self.send_header("Pragma", "no-cache")
        self.send_header("Expires", "0")
        super().end_headers()

    def log_message(self, format, *args):
        pass


def pick_port(preferred=8780):
    for port in range(preferred, preferred + 20):
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            if s.connect_ex(("127.0.0.1", port)) != 0:
                return port
    return 0


def main():
    no_open = "--no-open" in sys.argv
    port = pick_port(8780)
    handler = functools.partial(ShowcaseHandler, directory=str(ROOT))
    server = http.server.ThreadingHTTPServer(("127.0.0.1", port), handler)
    actual_port = server.server_address[1]
    url = f"http://127.0.0.1:{actual_port}/showcase/"
    print(f"Iron Man Helmet 3D Showcase running at: {url}", flush=True)
    if not no_open:
        threading.Timer(0.4, lambda: webbrowser.open(url)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nShowcase server stopped.")


if __name__ == "__main__":
    main()
