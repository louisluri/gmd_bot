import socket
from collections import deque
import struct
import numpy as np
import cv2
import torch
import helpers as h

torch.set_num_threads(1) # Makes the state prep operations more efficient

port = 5555
header_size = 16

path = "macros/Stereo Madness.bin"

def load_macro(path, width, height):
    with open(path, "rb") as file:
        count = struct.unpack("<1I", file.read(4))[0]

        actions = torch.frombuffer(
            bytearray(file.read(count)),
            dtype=torch.uint8
        )

        frames = torch.frombuffer(
            bytearray(file.read()),
            dtype=torch.uint8
        )

        frames = frames.reshape(count, height, width)

    return frames[:-1], actions[1:]

print("\nWaiting for Geometry Dash...")

with socket.create_connection(("127.0.0.1", port), timeout=3) as sock:
    sock.setblocking(True)

    print("Connected to Geometry Dash!")

    # Receive frame metadata
    meta = h.recv_exact(sock, 12)

    width, height, nbytes = struct.unpack("!3I", meta)

    # Check frame metadata
    print(f"Frames width: {width}, height: {height}, bytes: {nbytes}")
    if nbytes != width * height:
        raise ValueError("Unexpected pixel format")
    if width == 0 or height == 0 or not (0 < nbytes <= 50_000_000):
        raise ValueError("Invalid frame metadata")

    print()

    frames, actions = load_macro(path, width, height)
    frames = frames.numpy()
    actions = actions.numpy()
    frame_counter = 0

    while True:
        # Receive frame header
        header = h.recv_exact(sock, header_size)

        dead, won, quit, progress = struct.unpack("!4I", header)

        #if restart:
        #    print(f"dead: {dead}, won: {won}, quit: {quit}, percent: {progress/100.0}%")

        if dead or won or quit:

            percent = progress / 100.0

            if dead: 
                print(f"Player dead after {percent}%. Waiting for respawn...")
            if won: 
                print(f"Level won after {percent}%. Waiting for respawn...")

            print()

            if quit: 
                print("Level quit.\n")
                break

            frame_counter = 0
                    
            continue

        # Receive image
        pixels = h.recv_exact(sock, nbytes)

        if actions[frame_counter] == 1:
            sock.sendall(b'1')
            print("jump!")
        elif actions[frame_counter] == 0:
            sock.sendall(b'0')
            print("dont!")
        else:
            print("Invalid action!")
            break

        cv2.imshow("Geometry Dash", frames[frame_counter])
        cv2.waitKey(1)

        frame_counter += 1