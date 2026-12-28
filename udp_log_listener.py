import socket
import sys

s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(("0.0.0.0", 55555))
s.settimeout(1.0)
print("UDP_LOG_READY 0.0.0.0:55555", flush=True)
while True:
    try:
        data, addr = s.recvfrom(4096)
    except socket.timeout:
        continue
    print(f"[{addr[0]}] {data.decode('utf-8', 'replace').rstrip()}", flush=True)
