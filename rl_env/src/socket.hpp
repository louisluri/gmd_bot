#pragma once

#include <vector>
#include <cstdint>
#include <winsock2.h>

#include <Geode/Geode.hpp>

namespace rl
{
    extern SOCKET sock;
    extern SOCKET python_socket;
    extern bool socket_initialized;
    extern bool p_socket_initialized;

    extern cocos2d::CCRenderTexture* texture;
    extern std::vector<uint8_t> gray;

    struct FrameHeader
    {
        uint32_t dead;
        uint32_t level_won;
        uint32_t quit;
        uint32_t progress;
        uint32_t width;
        uint32_t height;
        uint32_t bytes;
    };

    static_assert(sizeof(FrameHeader) == 28);
}

void initialize_texture();

bool change_blocking_mode(SOCKET &socket, u_long mode);

void initialize_socket();

bool check_socket();

bool send_data(const void *data, int bytes);

void receive_python_input();

void capture_and_send_data();