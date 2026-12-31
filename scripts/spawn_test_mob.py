#!/usr/bin/env python3
"""Spawn entity ID 14 in front of the local player through the MCPI API."""

import argparse
import math
import socket


def command(connection, response_stream, text):
    connection.sendall(f"{text}\n".encode("ascii"))
    response = response_stream.readline()
    if not response:
        raise ConnectionError("MCPI Reborn API closed the connection")

    result = response.decode("utf-8").strip()
    if result == "Fail":
        raise RuntimeError(f"API command failed: {text}")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1", help="API server host")
    parser.add_argument("--port", type=int, default=4711, help="API server port")
    parser.add_argument("--distance", type=float, default=2.0, help="spawn distance")
    args = parser.parse_args()

    with socket.create_connection((args.host, args.port), timeout=5) as connection:
        connection.settimeout(5)
        with connection.makefile("rb") as response_stream:
            compat_mode_disabled = False
            try:
                command(connection, response_stream, "reborn.disableCompatMode()")
                compat_mode_disabled = True

                position = command(connection, response_stream, "player.getPos()")
                x, y, z = (float(value) for value in position.split(","))
                yaw = float(command(connection, response_stream, "player.getRotation()"))

                yaw_radians = math.radians(yaw)
                spawn_x = x - math.sin(yaw_radians) * args.distance
                spawn_z = z + math.cos(yaw_radians) * args.distance
                spawned_id = command(
                    connection,
                    response_stream,
                    f"world.spawnEntity({spawn_x:.3f},{y:.3f},{spawn_z:.3f},14)",
                )
                print(f"Spawned test mob as entity {spawned_id} at ({spawn_x:.2f}, {y:.2f}, {spawn_z:.2f})")
            finally:
                if compat_mode_disabled:
                    connection.sendall(b"reborn.enableCompatMode()\n")


if __name__ == "__main__":
    main()
