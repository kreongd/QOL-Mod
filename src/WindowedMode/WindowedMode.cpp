#ifdef GEODE_IS_MACOS

#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include "WindowedModeMac.h"

using namespace geode::prelude;

class $modify(WMMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        static bool applied = false;
        if (!applied && Mod::get()->getSettingValue<bool>("windowed-mode")) {
            log::info("WM: applying windowed mode");
            QOL_ApplyWindowedMode();
            applied = true;
        }
        return true;
    }
};
#endif