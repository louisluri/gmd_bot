#pragma once

#include <cstdint>
#include <winsock2.h>

namespace rl
{
    extern SOCKET sock;
    extern SOCKET python_socket;
    extern bool socket_initialized;
    extern bool p_socket_initialized;

    struct FrameHeader
    {
        uint32_t dead;
        uint32_t level_won;
        uint32_t quit;
        uint32_t progress;
    };

    static_assert(sizeof(FrameHeader) == 16);

    bool change_blocking_mode(SOCKET &socket, u_long mode);
    void disconnect_socket(SOCKET &socket);
    void initialize_socket();
    bool check_socket();
    bool send_data(const void *data, int bytes);

    void receive_python_input();
    bool capture_and_send_data();
    void send_terminal_packet();
}