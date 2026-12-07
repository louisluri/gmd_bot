import torch
import csv
import struct
from collections import deque
from pathlib import Path

def get_reward(dead, won):
    if dead:
        return -1
    else:
        return 0
    
def reset_buffer(frames, first_frame, num_frames):
    frames.clear()

    # Fill the initial history with the starting frame
    for _ in range(num_frames):
        frames.append(first_frame.clone().unsqueeze(0))

def add_frame(frames, frame):
    frames.append(frame.clone().unsqueeze(0))

def get_observation(frames):
    # Each frame: (C, H, W)
    # Combine frames along the channel dimension
    stacked = torch.cat(list(frames), dim=0)

    # Add batch dimension
    return stacked.unsqueeze(0)

def recv_exact(sock, n):
    data = bytearray()

    while len(data) < n:
        chunk = sock.recv(n - len(data))

        if not chunk:
            raise ConnectionError("Disconnected from Geometry Dash")

        data.extend(chunk)

    return data

def save_checkpoint(model, optim, step, episode, optim_step, history, folder):
    # Save only the weights (state_dict) to a .pt file
    checkpoint = {
        "model": model.state_dict(),
        "optimizer": optim.state_dict(),
        "step": step,
        "episode": episode,
        "optim_step": optim_step
    }
    torch.save(checkpoint, f"{folder}/e{episode}.pt")

    print("Model checkpoint saved successfully!")

    with open(f"{folder}/metrics.csv", "a", newline="") as file:
        writer = csv.writer(file)
        writer.writerows(history)

    print(f"Metrics saved")

def load_macro(path):
    with open(path, "rb") as file:
        count, width, height = struct.unpack("<3I", file.read(12))

        actions = torch.frombuffer(
            bytearray(file.read(count)),
            dtype=torch.uint8
        )

        frames = torch.frombuffer(
            bytearray(file.read()),
            dtype=torch.uint8
        )

        frames = frames.reshape(count, height, width)

    return frames, actions

def setup_macros(folder, num_frames):
    frame_buffer = deque(maxlen=num_frames)
    macro_data = []
    # organize macros
    for file in Path(folder).glob("*.bin"):
        m_frames, m_actions = load_macro(file)

        for i in range(len(m_frames)):
            if i == 0:
                reset_buffer(frame_buffer, m_frames[i], num_frames)
                last_observation = get_observation(frame_buffer).detach().cpu()
            elif i == len(m_frames) - 1:
                macro_data.append((last_observation, int(m_actions[i]), get_reward(False, True), torch.zeros_like(last_observation), True))
            else:
                add_frame(frame_buffer, m_frames[i])
                current_observation = get_observation(frame_buffer).detach().cpu()
                macro_data.append((last_observation, int(m_actions[i]), get_reward(False, False), current_observation, False))
                last_observation = current_observation

    return macro_data