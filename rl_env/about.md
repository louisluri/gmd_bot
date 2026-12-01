# Geometry Dash Reinforcement Learning Environment

The mod connects to Python through a socket.

GD sends a frame scaled down by a scaling factor and in greyscale along with a boolean flag representing if the player died, won or quit.

Python sends a 1 or 0 back to advance the game and control the player.