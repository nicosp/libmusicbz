# SPDX-License-Identifier: LGPL-2.1-or-later
"""MusicBrainz's answers recorded in tests/data, served again: JSON when
the request asks for fmt=json (libmusicbz), XML otherwise
(libmusicbrainz5).

    server.py PORT DATA_DIR
"""
import http.server, os, sys, urllib.parse
DATA = sys.argv[2]
MAP = {('discid', 'I5l9cCSFccLKFEKS.7wqSZAorPU-'): 'disc',
       ('release', '8e061dc4-790e-4587-ba53-011e7852f88d'): 'release',
       ('artist', '5b11f4ce-a62d-471e-81fc-a69a8278c7da'): 'artist',
       ('recording', '5fb524f1-8cc8-4c04-a921-e34c0a911ea7'): 'recording',
       ('label', '0fadc2ce-f7de-4e27-bbe6-612b317e716b'): 'label',
       ('release-group', '1b022e01-4da6-387b-8658-8678046e4cef'): 'releasegroup',
       ('release', ''): 'search',
       ('discid', 'xxxxxxxxxxxxxxxxxxxxxxxxxxx-'): 'notfound'}
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        u = urllib.parse.urlsplit(self.path)
        q = urllib.parse.parse_qs(u.query)
        parts = u.path.split('/')[3:]
        key = (parts[0], parts[1] if len(parts) > 1 else '')
        fmt = 'json' if q.get('fmt') == ['json'] else 'xml'
        name = MAP.get(key)
        path = os.path.join(DATA, '%s.%s' % (name, fmt)) if name else None
        if not path or not os.path.exists(path):
            self.send_response(404); self.end_headers(); return
        body = open(path, 'rb').read()
        status = 404 if name == 'notfound' else 200
        self.send_response(status)
        self.send_header('Content-Type', 'application/json' if fmt == 'json' else 'application/xml')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers(); self.wfile.write(body)
        sys.stderr.write('%s %s -> %s\n' % (fmt, self.path, path))
    def log_message(self, *a): pass
http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
