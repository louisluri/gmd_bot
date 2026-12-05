#include "env.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/GameManager.hpp>

#include <string_view>

using namespace geode::prelude;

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
        rl::reset_mod();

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