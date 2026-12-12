"""Strike Commander copy of D:/development/dosbox-x/tools/bridge.py (ports 5575/5576, not X-COM's 5555/5556).
Events go to events.log in this folder.

Bridge between DOSBox-X's debugger control client and a command line.

DOSBox-X (mcp_server = PORT_DOSBOX) connects to us. Clients connect to PORT_CMD,
send one line ("EXEC <debugger command>", "BREAK" or "PING"), and get back the
response lines. Events (breakpoints hit, etc.) are appended to events.log.
"""
import os
import socket
import sys
import threading
import time

PORT_DOSBOX = int(os.environ.get("DBX_PORT", "5575"))
PORT_CMD = int(os.environ.get("DBX_CMD_PORT", "5576"))
HERE = os.path.dirname(os.path.abspath(__file__))
EVENTS = os.path.join(HERE, "events.log")

lock = threading.Lock()
request_lock = threading.Lock()  # The debugger executes one stateful command at a time.
dosbox = None
pending = {}  # id -> list of lines, or None while waiting
cond = threading.Condition(lock)
next_id = 1


def log_event(text):
    with open(EVENTS, "a", encoding="utf-8") as f:
        f.write(time.strftime("%H:%M:%S ") + text + "\n")


def reader(sock):
    global dosbox
    buf = b""  # Each connection owns its parser state; an old reader cannot corrupt a reconnect.
    cur = None
    lines = []
    while True:
        try:
            data = sock.recv(65536)
        except OSError:
            data = b""
        if not data:
            with lock:
                if dosbox is sock:
                    dosbox = None
                cond.notify_all()
            log_event("DOSBOX DISCONNECTED")
            return
        buf += data
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            line = line.decode("latin-1").rstrip("\r")
            if cur is None:
                if line.startswith("BEGIN "):
                    parts = line.split()
                    cur = parts[1]
                    lines = [line]
                continue
            if line == "END " + cur:
                with lock:
                    if cur == "event":
                        log_event(" | ".join(lines[1:]))
                    pending[cur] = lines
                    cond.notify_all()
                cur = None
            else:
                lines.append(line)


def accept_dosbox():
    global dosbox
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", PORT_DOSBOX))
    srv.listen(1)
    while True:
        s, _ = srv.accept()
        with lock:
            dosbox = s
        log_event("DOSBOX CONNECTED")
        threading.Thread(target=reader, args=(s,), daemon=True).start()


def request(cmd, timeout):
    global next_id
    # DOSBox-X's debugger is stateful, and MEMDUMPBIN writes a shared filename.
    # Do not let concurrent command clients overlap on the debugger socket.
    with request_lock:
        with lock:
            sock = dosbox
            if sock is None:
                return ["ERR dosbox not connected"]
            rid = str(next_id)
            next_id += 1
            pending.pop(rid, None)
            try:
                sock.sendall(("REQ %s %s\n" % (rid, cmd)).encode("latin-1"))
            except OSError as e:
                return ["ERR dosbox send failed: %s" % e]
            end = time.time() + timeout
            while rid not in pending:
                left = end - time.time()
                if left <= 0 or dosbox is not sock:
                    pending.pop(rid, None)
                    return ["ERR dosbox disconnected" if dosbox is not sock else "ERR timeout"]
                cond.wait(left)
            return pending.pop(rid)


def serve_client(c):
    with c:
        f = c.makefile("rwb")
        line = f.readline().decode("latin-1").strip()
        timeout = 30.0
        if line.startswith("@"):
            t, line = line[1:].split(" ", 1)
            timeout = float(t)
        out = request(line, timeout)
        f.write(("\n".join(out) + "\n").encode("latin-1"))
        f.flush()


def main():
    threading.Thread(target=accept_dosbox, daemon=True).start()
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", PORT_CMD))
    srv.listen(4)
    print("bridge: dosbox port %d, command port %d" % (PORT_DOSBOX, PORT_CMD), flush=True)
    while True:
        c, _ = srv.accept()
        threading.Thread(target=serve_client, args=(c,), daemon=True).start()


if __name__ == "__main__":
    main()
