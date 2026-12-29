#ifdef GEODE_IS_MACOS

#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include "WindowedModeMac.h"

using namespace geode::prelude;

namespace {
    void applyWindowedMode(bool enabled) {
        if (!QOL_SetWindowedMode(enabled)) log::warn("(Windowed Mode): MacOS Window Was Not Available Yet. It May Need To Be Applied Again After The Menu Loads");
    }
}

class $modify(WMMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        queueInMainThread([] {
            applyWindowedMode(Mod::get()->getSettingValue<bool>("windowed-mode"));
        });
        return true;
    }
};

$execute {
    listenForSettingChanges<bool>("windowed-mode", [](bool enabled) {
        if (enabled) {
            queueInMainThread([enabled] {
                applyWindowedMode(enabled);
            });
        }
    });
}
#endif
