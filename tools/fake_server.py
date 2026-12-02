#!/usr/bin/env python3
"""Tiny TCP sink used to verify the gateway end to end.

    python tools/fake_server.py --port 9000

It prints how many samples each batch contained, plus a running total.
"""
import argparse
import socket
import time


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=9000)
    args = parser.parse_args()

    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind((args.host, args.port))
    server.listen(1)
    print(f"listening on {args.host}:{args.port}")

    total = 0
    start = time.time()
    while True:
        conn, addr = server.accept()
        print(f"client connected: {addr}")
        buf = b""
        try:
            while True:
                chunk = conn.recv(4096)
                if not chunk:
                    break
                buf += chunk
                while b"\n" in buf:
                    line, buf = buf.split(b"\n", 1)
                    if not line:
                        continue
                    total += 1
                    if total % 50 == 0:
                        rate = total / max(time.time() - start, 1e-6)
                        print(f"  total={total}  ~{rate:.1f} samples/s  last={line.decode()}")
        except ConnectionResetError:
            pass
        finally:
            conn.close()
            print("client disconnected")


if __name__ == "__main__":
    main()
