# Use this to test that your recorded macro is valid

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

level_name = "Hexagon Force"
group_name = level_name
macro_number = "0"
path = f"macros/{group_name}/{level_name}{macro_number}.bin"

frames, actions = h.load_macro(path)
frames = frames.numpy()
actions = actions.numpy()
frame_counter = 0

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

    while True:
        # Receive frame header
        header = h.recv_exact(sock, header_size)

        dead, won, quit, progress = struct.unpack("!4I", header)

        cv2.imshow("Geometry Dash", frames[frame_counter])
        cv2.waitKey(1)

        frame_counter += 1

        #if restart:
        #    print(f"dead: {dead}, won: {won}, quit: {quit}, percent: {progress/100.0}%")

        if dead or won or quit:

            percent = progress / 100.0

            if dead: 
                print(f"Player dead after {percent}%. Waiting for respawn...")
            if won: 
                print(f"Level won after {percent}%. Waiting for respawn...")

            if quit: 
                print("Level quit.\n")
                break

            if frame_counter == len(frames) and len(frames) == len(actions):
                print("SUCCESS: Frames in macro fit perfectly in episode!")
            else:
                print("ERROR: Some frames and actions unused!")

            print()

            frame_counter = 0
                    
            continue

        # Receive image
        pixels = h.recv_exact(sock, nbytes)

        if actions[frame_counter] == 1:
            sock.sendall(b'1')
            print(" 1")
        elif actions[frame_counter] == 0:
            sock.sendall(b'0')
            print("0")
        else:
            print("Invalid action!")
            break