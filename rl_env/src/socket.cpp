#include "env.hpp"
#include "socket.hpp"
#include "capture.hpp"

#include <Geode/Geode.hpp>

using namespace geode::prelude;

namespace rl
{
    SOCKET sock = INVALID_SOCKET;
    SOCKET python_socket = INVALID_SOCKET;
    bool socket_initialized = false;
    bool p_socket_initialized = false;
}

bool rl::change_blocking_mode(SOCKET &socket, u_long mode)
{ // returns false to abort outer function
    if (ioctlsocket(socket, FIONBIO, &mode) == SOCKET_ERROR)
        {
            if (mode == 0) {log::error("Failed to enable blocking mode!");}
            else {log::error("Failed to enable nonblocking mode!");}
            disconnect_socket(socket);
            return false;
        }
    return true;
}

void rl::disconnect_socket(SOCKET &socket)
{
    if (socket != INVALID_SOCKET)
    {
        closesocket(socket);
    }
    socket = INVALID_SOCKET;
}

void rl::initialize_socket()
{
    if (socket_initialized) {return;}

    WSADATA wsa;

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        log::error("WSAStartup failed!");
        return;
    }

    sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (sock == INVALID_SOCKET)
    {
        log::error("Failed to create socket!");
        WSACleanup();
        return;
    }

    sockaddr_in address{};

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(static_cast<uint16_t>(settings.port));

    if (bind(sock, reinterpret_cast<sockaddr*>(&address), sizeof(address)) 
        == SOCKET_ERROR)
    {
        log::error("Failed to bind socket!");
        disconnect_socket(sock);
        WSACleanup();
        return;
    }

    if (listen(sock, 1) == SOCKET_ERROR)
    {
        log::error("Failed to listen: {}", WSAGetLastError());
        disconnect_socket(sock);
        WSACleanup();
        return;
    }

    if (!change_blocking_mode(sock, 1))
    {
        WSACleanup();
        return;
    }

    socket_initialized = true;

    log::info("Socket listening on port {}!", settings.port);
}

bool rl::check_socket()
{ // return false to abort outer function
    if (!socket_initialized) {return false;}

    if (python_socket == INVALID_SOCKET) 
    {
        if (p_socket_initialized) {return false;}

        python_socket = accept(sock, nullptr, nullptr);

        if (python_socket == INVALID_SOCKET)
        {
            int error = WSAGetLastError();

            if (error != WSAEWOULDBLOCK)
            {
                log::error("Accept failed: {}", error);
            }

            return false;
        }
        else 
        {
            log::info("Python socket connected!");
            p_socket_initialized = true;

            DWORD timeout_ms = 60000;
            if (setsockopt(python_socket, SOL_SOCKET, SO_SNDTIMEO,
               reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms)) == SOCKET_ERROR)
            {
                log::error("Failed to set send timeout: {}", WSAGetLastError());
                disconnect_socket(python_socket);
                return false;
            }

            std::vector<uint32_t> meta = {htonl(width), htonl(height), htonl(bytes)};

            if (!change_blocking_mode(python_socket, 0) ||
                !send_data(meta.data(), meta.size() * sizeof(uint32_t)) ||
                !change_blocking_mode(python_socket, 1))
            {
                log::error("Failed to send frame data: {}", WSAGetLastError());
                disconnect_socket(python_socket);
                return false;
            }
        }
    }
    return true;
}

bool rl::send_data(const void *data, int bytes)
{ // returns false to abort outer function
    int sent;
    int total = 0;
    while (total < bytes)
    {
        sent = send(python_socket, reinterpret_cast<const char*>(data) + total, bytes - total, 0);

        if (sent <= 0) 
        {
            if (sent == 0) {log::error("Send failed: Python disconnected");}
            else {log::error("Send failed: {}", WSAGetLastError());}
            disconnect_socket(python_socket);
            return false;
        }
        else {total += sent;}
    }
    return true;
}

void rl::receive_python_input()
{
    if (!check_socket()) {return;}

    char message;

    int received = recv(python_socket, &message, 1, 0);

    if (received == 1)
    {
        if (message == '1')
        {
            sim.jump_requested = true;
            sim.step_requested = true;
        }
        else if (message == '0')
        {
            sim.jump_requested = false;
            sim.step_requested = true;
        }
        else
        {
            log::error("Recived invalid action: {}", message);
        }
    }
    else if (received == SOCKET_ERROR)
    {
        int error = WSAGetLastError();

        if (error != WSAEWOULDBLOCK)
        {
            log::error("Socket receive failed: {}", error);
            disconnect_socket(python_socket);
        }
    }
    else if (received == 0)
    {
        log::info("Python disconnected!");
        disconnect_socket(python_socket);
    }
}

bool rl::capture_and_send_data()
{
    if (!check_socket()) {return false;}

    capture_frame();

    FrameHeader header{htonl(0), htonl(0), htonl(0), htonl(0)};

    if (!change_blocking_mode(python_socket, 0) ||
        !send_data(&header, sizeof(header)) || 
        !send_data(gray.data(), bytes) ||
        !change_blocking_mode(python_socket, 1)) 
    {return false;}

    return true;
}

void rl::send_terminal_packet()
{
    if (!check_socket()) {return;}
    
    if (!(terminal.dead || terminal.won || terminal.quit)) 
    {
        log::error("Terminal requested but no terminal value set to true");
        return;
    }

    FrameHeader header{htonl(terminal.dead), htonl(terminal.won), htonl(terminal.quit), htonl(terminal.progress)};

    if (!change_blocking_mode(python_socket, 0) ||
        !send_data(&header, sizeof(header))) 
    {
        return;
    }

    change_blocking_mode(python_socket, 1);

    reset_terminal();
}