#include "env.hpp"
#include "capture.hpp"

#include <filesystem>

#include <Geode/Geode.hpp>

using namespace geode::prelude;

namespace rl
{
    int width;
    int height;
    int bytes;

    CCRenderTexture* texture = nullptr;
    std::vector<uint8_t> gray;

    std::vector<uint8_t> recorded_frames;
    std::vector<uint8_t> recorded_actions;
}

void rl::initialize_texture()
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

    CCImage* image = texture->newCCImage(true);

    if (!image) 
    {
        log::error("Failed to fetch image");
        return;
    }

    width = image->getWidth();
    height = image->getHeight();
    bytes = width * height;

    delete image;
    texture->retain();
}

void rl::capture_frame()
{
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

    delete image;
}

void rl::record_frame(bool action)
{
    recorded_frames.insert(
        recorded_frames.end(),
        gray.begin(), gray.end()
    );

    recorded_actions.push_back(action);
}

void rl::terminal_recording()
{
    if (terminal.won)
    {
        std::filesystem::path folder = "Z:/home/user/Desktop/ml/gmd_bot/macros/";

        std::filesystem::create_directories(folder);

        std::string level_name = PlayLayer::get()->m_level->m_levelName.c_str();

        folder /= level_name;

        std::filesystem::create_directories(folder);

        int number = 0;

        for (const auto& entry : std::filesystem::directory_iterator(folder))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".bin")
            {
                std::string name = entry.path().stem().string();

                if (name.starts_with(level_name))
                {
                    std::string suffix = name.substr(level_name.size());
                    number = std::max(number, std::stoi(suffix) + 1);
                }
            }
        }

        std::filesystem::path path = folder / (level_name + std::to_string(number) + ".bin");

        std::ofstream file(path, std::ios::binary);

        if (!file.is_open()) 
        {
            log::error("Failed to open macro file!");
            return;
        }

        uint32_t count = recorded_actions.size();
        uint32_t w = width;
        uint32_t h = height;

        // Write the number of recorded frames
        file.write(reinterpret_cast<const char*>(&count), sizeof(count));

        // Write the width and height of each frame
        file.write(reinterpret_cast<const char*>(&w), sizeof(w));
        file.write(reinterpret_cast<const char*>(&h), sizeof(h));

        // Write all actions
        file.write(reinterpret_cast<const char*>(recorded_actions.data()), recorded_actions.size());

        // Write all frame pixels
        file.write(reinterpret_cast<const char*>(recorded_frames.data()), recorded_frames.size());

        file.close();

        log::info("Macro saved!");
    }

    recorded_frames.clear();
    recorded_actions.clear();

    reset_terminal();
}