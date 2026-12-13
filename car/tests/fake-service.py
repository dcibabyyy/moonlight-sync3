#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""A service that says what the app's test tells it to say, and remembers what it was asked."""
import http.server, json, sys, urllib.parse

state, asked = {'raw': 'nothing yet'}, []


class H(http.server.BaseHTTPRequestHandler):
    def answer(self, text):
        data = text.encode()
        self.send_response(200)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        path = self.path
        if path.startswith('/state'):
            self.answer(state['raw'])
        elif path == '/asked':
            self.answer('\n'.join(asked))
            asked.clear()
        else:
            asked.append(urllib.parse.unquote(path))
            self.answer('{"ok":1}')

    def do_PUT(self):
        state['raw'] = self.rfile.read(int(self.headers['Content-Length'])).decode()
        self.answer('{}')

    def log_message(self, *a):
        pass


http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
