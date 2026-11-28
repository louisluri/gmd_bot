#include <chrono>
#include <string_view>
#include <cstdint>
#include <vector>

#include <winsock2.h>
#include <ws2tcpip.h>

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;

namespace 
{
    struct RLSettings 
    {
        int port = 5555;
        bool debug_logging = false;
        float step_dt = 1.0f / 240.0f;
        int render_scale = 4;
    };

    RLSettings settings;

    struct IconManager 
    {
        int player;
        int ship;
        int ball;
        int bird;
        int dart;
        int robot;
        int spider;
        int swing;
        int jetpack;
        int color;
        int color2;
        bool glow;
        int trail;
        int ship_fire;

        bool captured = false;

        void capture() 
        {
            if (captured) {return;}

            auto gm = GameManager::get();

            player = gm->getPlayerFrame();
            ship = gm->getPlayerShip();
            ball = gm->getPlayerBall();
            bird = gm->getPlayerBird();
            dart = gm->getPlayerDart();
            robot = gm->getPlayerRobot();
            spider = gm->getPlayerSpider();
            swing = gm->getPlayerSwing();
            jetpack = gm->getPlayerJetpack();
            color = gm->getPlayerColor();
            color2 = gm->getPlayerColor2();
            glow = gm->getPlayerGlow();
            trail = gm->getPlayerStreak();
            ship_fire = gm->getPlayerShipFire();

            captured = true;
        }

        void restore() 
        {
            if (!captured) {return;}

            auto gm = GameManager::get();

            gm->setPlayerFrame(player);
            gm->setPlayerShip(ship);
            gm->setPlayerBall(ball);
            gm->setPlayerBird(bird);
            gm->setPlayerDart(dart);
            gm->setPlayerRobot(robot);
            gm->setPlayerSpider(spider);
            gm->setPlayerSwing(swing);
            gm->setPlayerJetpack(jetpack);
            gm->setPlayerColor(color);
            gm->setPlayerColor2(color2);
            gm->setPlayerGlow(glow);
            gm->setPlayerStreak(trail);
            gm->setPlayerShipStreak(ship_fire);

            captured = false;
        }

        void apply_defaults() 
        {
            auto gm = GameManager::get();

            gm->setPlayerFrame(1);
            gm->setPlayerShip(1);
            gm->setPlayerBall(1);
            gm->setPlayerBird(1);
            gm->setPlayerDart(1);
            gm->setPlayerRobot(1);
            gm->setPlayerSpider(1);
            gm->setPlayerSwing(1);
            gm->setPlayerJetpack(1);
            gm->setPlayerColor(0);
            gm->setPlayerColor2(3);
            gm->setPlayerGlow(false);
            gm->setPlayerStreak(1);
            gm->setPlayerShipStreak(1);
        }
    };

    IconManager icon_manager{};

    SOCKET sock = INVALID_SOCKET;
    SOCKET python_socket = INVALID_SOCKET;
    bool socket_initialized = false;
    bool p_socket_initialized = false;

    CCRenderTexture* texture = nullptr;
    std::vector<uint8_t> gray;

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

	struct SimulationState 
	{
        bool jump_requested = false;
		bool jump_held = false;
		bool step_requested = false;
		bool injecting_input = false;
        bool frame_requested = false;
        bool terminal_requested = false;
        bool reset_pending = false;
    };

    SimulationState sim;

    bool dead = false;
    bool won = false;
    bool quit = false;
    uint32_t terminal_progress = 0;
}

void load_settings()
{
    auto* mod = Mod::get();

    settings.port = static_cast<int>(
        mod->getSettingValue<int64_t>("port")
    );

    settings.debug_logging =
        mod->getSettingValue<bool>("debug-logging");

    settings.step_dt = 1.0f / static_cast<int>(
        mod->getSettingValue<int64_t>("step-size")
    );

    settings.render_scale = static_cast<int>(
        mod->getSettingValue<int64_t>("render-scale")
    );
}

void reset_mod()
{
    // Close Python connection
    if (python_socket != INVALID_SOCKET) {
        closesocket(python_socket);
        python_socket = INVALID_SOCKET;
    }

    // Close listening socket
    if (sock != INVALID_SOCKET) {
        closesocket(sock);
        sock = INVALID_SOCKET;
    }

    // Clean up Winsock
    if (socket_initialized) {
        WSACleanup();
        socket_initialized = false;
    }

    // Reset connection state
    p_socket_initialized = false;

    // Release texture
    if (texture) {
        texture->release();
        texture = nullptr;
    }

    gray.clear();

    // Reset simulation
    sim = SimulationState{};

    // Reset terminal flags
    dead = false;
    won = false;
    quit = false;

    icon_manager.restore();

    log::info("RL mod successfully reset!");
}

void reset_sim()
{
    sim.jump_requested = false;
    sim.jump_held = false;
    sim.step_requested = false;
    sim.injecting_input = false;
    sim.frame_requested = true;
    sim.reset_pending = false;
}

bool change_blocking_mode(SOCKET &socket, u_long mode)
{ // returns false to abort outer function
    if (ioctlsocket(socket, FIONBIO, &mode) == SOCKET_ERROR)
        {
            if (mode == 0) {log::error("Failed to enable blocking mode!");}
            else {log::error("Failed to enable nonblocking mode!");}
            closesocket(socket);
            socket = INVALID_SOCKET;
            return false;
        }
    return true;
}

void initialize_socket()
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
        closesocket(sock);
        sock = INVALID_SOCKET;
        WSACleanup();
        return;
    }

    if (listen(sock, 1) == SOCKET_ERROR)
    {
        log::error("Failed to listen: {}", WSAGetLastError());
        closesocket(sock);
        sock = INVALID_SOCKET;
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

bool check_socket()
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
                closesocket(python_socket);
                python_socket = INVALID_SOCKET;
                return false;
            }
            sim.frame_requested = true;
        }
    }

    return true;
}

void initialize_texture()
{
    if (texture) {
        texture->release();
        texture = nullptr;
    }

    CCDirector* director = CCDirector::sharedDirector();

    auto size = director->getWinSize();

    texture = CCRenderTexture::create(static_cast<int>(size.width / settings.render_scale), 
                                        static_cast<int>(size.height / settings.render_scale));

    if (!texture) 
    {
        log::error("Failed to create RenderTexture");
        return;
    }

    texture->retain();
}

bool send_data(const void *data, int bytes)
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
            closesocket(python_socket);
            python_socket = INVALID_SOCKET; 
            return false;
        }
        else {total += sent;}
    }
    return true;
}

void receive_python_input()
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
            closesocket(python_socket);
            python_socket = INVALID_SOCKET;
        }
    }
    else if (received == 0)
    {
        log::info("Python disconnected!");

        closesocket(python_socket);
        python_socket = INVALID_SOCKET;
    }

    //log::info("Python sent: {}", message);
}

void capture_and_send_data()
{
    if (!check_socket()) {return;}

    if (sim.terminal_requested)
    {
        if (!(dead || won || quit)) 
        {
            log::error("Terminal requested but no terminal value set to true");
            return;
        }

        FrameHeader header{htonl(dead), htonl(won), htonl(quit), 
            htonl(terminal_progress), 
            htonl(0), htonl(0), htonl(0)};

        if (!change_blocking_mode(python_socket, 0) ||
            !send_data(&header, sizeof(header))) 
        {
            return;
        }

        change_blocking_mode(python_socket, 1);

        dead = false;
        won = false;
        quit = false;
        sim.terminal_requested = false;
        return;
    }
    else if (sim.reset_pending) {return;}

    CCDirector* director = CCDirector::sharedDirector();
    CCScene* scene = director->getRunningScene();

    if (!scene) 
    {
        log::error("Failed to fetch Running Scene");
        return;
    }
    if (!texture) 
    {
        log::error("No texture");
        return;
    }

    texture->beginWithClear(0, 0, 0, 1);

    kmGLMatrixMode(KM_GL_MODELVIEW);
    kmGLPushMatrix();

    kmGLScalef(1.0f / settings.render_scale, 1.0f / settings.render_scale, 1.0f);

    scene->visit();

    kmGLPopMatrix();

    texture->end();

    CCImage* image = texture->newCCImage(true);

    if (!image) 
    {
        log::error("Failed to fetch image");
        return;
    }

    auto* pixels = image->getData();

    int width = image->getWidth();
    int height = image->getHeight();
    int bytes = width * height;

    //log::info("Captured {}x{} frame, {} bytes", width, height, bytes);

    FrameHeader header{htonl(0), htonl(0), htonl(0), 
        htonl(static_cast<uint32_t>(PlayLayer::get()->getCurrentPercent() * 100.0f)), 
        htonl(width), htonl(height), htonl(bytes)};

    gray.resize(width * height);
    for (int i = 0; i < width * height; i++)
    {
        int index = i * 4;

        gray[i] = static_cast<uint8_t>(
            0.299f * pixels[index] +
            0.587f * pixels[index + 1] +
            0.114f * pixels[index + 2]
        );
    }

    if (!change_blocking_mode(python_socket, 0) ||
        !send_data(&header, sizeof(header)) || 
        !send_data(gray.data(), bytes)) 
    {delete image; return;}

    change_blocking_mode(python_socket, 1);

    delete image;
    sim.frame_requested = false;
}

class $modify(MyGameLayer, GJBaseGameLayer) 
{
    void update(float dt) 
    {
        // Allow non-gameplay layers to update normally
        if (!PlayLayer::get()) 
        {
            GJBaseGameLayer::update(dt);
            return;
        }

        static auto last_time = std::chrono::steady_clock::now();
        static int total_updates = 0;
        static int successful_updates = 0;

        if (settings.debug_logging)
        {
            total_updates++;
            auto now = std::chrono::steady_clock::now();
            double elapsed = std::chrono::duration<double>(now - last_time).count();
            if (elapsed >= 5.0)
            {
                log::info("Updates/sec: {:.1f}", total_updates / elapsed);
                log::info("Successful steps/sec: {:.1f}", successful_updates / elapsed);
                total_updates = 0;
                successful_updates = 0;
                last_time = now;
            }
        }
        

        if (sim.frame_requested || sim.terminal_requested) 
        {
            capture_and_send_data();
        }

        // Check whether Python sent a command
        receive_python_input();

        // Wait for Python to request a step
        if (!sim.step_requested) {return;}

		sim.step_requested = false;

        // Only send input when the button state changes
        if (sim.jump_requested != sim.jump_held) 
        {
            sim.injecting_input = true;
            handleButton(sim.jump_requested, 1, true);
            sim.injecting_input = false;

            sim.jump_held = sim.jump_requested;
    	}

        // Advance the simulation
        GJBaseGameLayer::update(settings.step_dt);

        if (settings.debug_logging) {successful_updates++;}

        // request another frame
        sim.frame_requested = true;
        capture_and_send_data();
    }

	void handleButton(bool down, int button, bool player1) 
    {
        // Ignore real gameplay inputs during simulation
        if (!sim.injecting_input) {return;}

        // Otherwise process the input normally
        GJBaseGameLayer::handleButton(down, button, player1);
    }
};

class $modify(MyPlayLayer, PlayLayer)
{
    bool init(GJGameLevel* level, bool dontCreateObjects) 
    {
        icon_manager.capture();
        icon_manager.apply_defaults();

        if (!PlayLayer::init(level, dontCreateObjects)) 
        {
            icon_manager.restore();
            return false;
        }

        if (m_progressBar) {m_progressBar->setVisible(false);}
        if (m_percentageLabel) {m_percentageLabel->setVisible(false);}
        CCDirector::sharedDirector()->setDisplayStats(false);

        PlayLayer::resetLevel(); // so it always has the same starting frame

        // settings that may have been changed
        load_settings();

        // Set up socket
        initialize_socket();

        // initialize a texture to load new frames into
        initialize_texture();

        reset_sim();

        sim.injecting_input = true;
        GJBaseGameLayer::handleButton(false, 1, true);
        sim.injecting_input = false;

        return true;
    }

    void resetLevel()
    {
        PlayLayer::resetLevel();
        if (settings.debug_logging) {log::info("resetLevel hook called");}

        sim.injecting_input = true;
        GJBaseGameLayer::handleButton(false, 1, true);
        sim.injecting_input = false;

        reset_sim();
    }
    
    void destroyPlayer(PlayerObject* player, GameObject* cause) 
    {
        bool wasDead = m_playerDied;

        terminal_progress = static_cast<uint32_t>(getCurrentPercent() * 100.0f);

        PlayLayer::destroyPlayer(player, cause);

        // Only report a death if the player actually died
        if (!wasDead && m_playerDied) 
        {
            dead = true;
            sim.terminal_requested = true;
            sim.reset_pending = true;

            if (settings.debug_logging) {log::info("Player actually died!");}
        }
    }

    void levelComplete() 
    {
        if (settings.debug_logging) {log::info("Level complete hook called!");}

        terminal_progress = 10000; // 100%
        won = true;
        sim.terminal_requested = true;
        sim.reset_pending = true;

        resetLevel(); // my reset level hook
    }

    void onQuit() 
    {
        if (python_socket != INVALID_SOCKET) 
        {
            if (!sim.terminal_requested) 
            {
                terminal_progress = static_cast<uint32_t>(getCurrentPercent() * 100.0f);
            }
            quit = true;
            sim.terminal_requested = true;

            capture_and_send_data();
        }

        icon_manager.restore();
        
        PlayLayer::onQuit();
    }
};

class $modify(MyMenuLayer, MenuLayer)
{
    bool init()
    {
        if (!MenuLayer::init()) {return false;}

        auto size = CCDirector::sharedDirector()->getWinSize();

        // Create button
        auto sprite = ButtonSprite::create("Reset Env");
        sprite->setScale(0.6f);

        auto button = CCMenuItemSpriteExtra::create(
            sprite,
            this,
            menu_selector(MyMenuLayer::onResetMod)
        );

        // Create menu
        auto menu = CCMenu::create();
        menu->setPosition(CCPointZero);

        // Position button in top-right corner
        button->setPosition({size.width - 47.f, size.height - 13.f});

        if (menu) 
        {
            menu->addChild(button);
            this->addChild(menu, 100);
        }

        return true;
    }

    void onResetMod(CCObject*)
    {
        reset_mod();

        FLAlertLayer::create(
            "RL Mod",
            "Mod successfully reset!",
            "OK"
        )->show();
    }
};

class $modify(GameManager) 
{
    bool getGameVariable(char const* key) 
    {
        std::string_view id(key);

        if (
            id == "0177" || // CBS
            id == "0176" || // COS
            id == "0040" || // Show Percentage
            id == "0115" || // Show FPS
            id == "0179" || // Hitboxes on Death
            id == "0129" || // Disable Portal Guide
            id == "0060" || // Default Mini Icon
            id == "0096" || // Switch Wave Trail Color	false
            id == "0061" || // Switch Spider Teleport Color	false
            id == "0062" || // Switch Dash Fire Color	false
            id == "0145" || // Show Time	false
            id == "0144" || // Audio Visualizer
            id == "0197"	// Disable Wave Trail
        )
        {
            return false;
        }

        if (
            id == "0014" || // Disable Explosion Shake
            id == "0072" || // Disable Gravity Effect
            id == "0081" || // Disable Shake Effects
            id == "0172" || // Disable Shake (2.2)
            id == "0130" || // Enable Orb Guide
            id == "0140" || // Disable Orb Scale
            id == "0141" || // Disable Trigger Orb Scale
            id == "0134" ||	// Hide Attempts
            id == "0207" || // Disable Death Markers
            id == "0196" || // Disable Player Trail
            id == "0135" 	// Hide Practice Attempts
        )
        {
            return true;
        }

        return GameManager::getGameVariable(key);
    }
};