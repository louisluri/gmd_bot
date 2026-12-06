#pragma once

#include <vector>

#include <Geode/Geode.hpp>

namespace rl
{
    extern int width; 
    extern int height;
    extern int bytes; 
    
    extern cocos2d::CCRenderTexture* texture;
    extern std::vector<uint8_t> gray;

    extern std::vector<uint8_t> recorded_frames;
    extern std::vector<uint8_t> recorded_actions;

    void initialize_texture();
    void capture_frame();

    void record_frame(bool action);
    void terminal_recording();
}