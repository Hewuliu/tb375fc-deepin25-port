import socket, sys, time
host, port, path = sys.argv[1], int(sys.argv[2]), sys.argv[3]
deadline = time.time() + 20
while True:
    try:
        s = socket.create_connection((host, port), timeout=10); break
    except OSError:
        if time.time() > deadline: raise
        time.sleep(0.5)
n = 0
with open(path, 'rb') as f:
    while True:
        b = f.read(1 << 20)
        if not b: break
        s.sendall(b); n += len(b)
s.shutdown(socket.SHUT_WR)
s.settimeout(5)
try:
    s.recv(1)
except OSError:
    pass
s.close()
print('sent', n)
