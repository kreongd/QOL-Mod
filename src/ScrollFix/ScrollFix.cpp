#include <Geode/Geode.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/utils/Keyboard.hpp>

using namespace geode::prelude;

namespace {
    bool g_invertEditorZoom = false;
    bool g_invertEditorPan = false;
    bool g_invertZoom = false;

    bool hasVisibleBlockingPopup(CCNode* node) {
        if (!node || !node->isVisible()) return false;
        if (typeinfo_cast<FLAlertLayer*>(node)) return true;

        for (auto child : CCArrayExt<CCNode*>(node->getChildren())) {
            if (hasVisibleBlockingPopup(child)) return true;
        }
        return false;
    }
}

class $modify(ConsistentScrollEditorUI, EditorUI) {
    static void onModify(auto& self) {
        if (!self.setHookPriorityPre("EditorUI::scrollWheel", Priority::VeryEarly)) {
            log::warn("Failed to set priority for EditorUI::scrollWheel");
        }
    }

    bool scrollWheel(float y, float x) {
        if (y != 0.0f) {
            auto kb = CCKeyboardDispatcher::get();
            bool zoomModifierHeld = kb && (kb->getControlKeyPressed() || kb->getCommandKeyPressed());
            bool invert = zoomModifierHeld ? g_invertEditorZoom : g_invertEditorPan;

            log::info("Editor Scroll: y={} x={} modifier={} invert={}", x, y, zoomModifierHeld, invert);
            if (invert) y = -y;
        }
        return EditorUI::scrollWheel(y, x);
    }
};

//Zoom Safeguard
$execute {
    g_invertEditorPan = Mod::get()->getSettingValue<bool>("invert-editor-pan");
    g_invertZoom = Mod::get()->getSettingValue<bool>("invert-zoom");

    listenForSettingChanges<bool>("invert-editor-pan", [](bool enabled) {
        g_invertEditorPan = enabled;
    });
    listenForSettingChanges<bool>("invert-zoom", [](bool enabled) {
        g_invertZoom = enabled;
    });

#ifdef GEODE_IS_MACOS
    g_invertEditorZoom = Mod::get()->getSettingValue<bool>("scroll-fix");
    listenForSettingChanges<bool>("scroll-fix", [](bool enabled) {
        g_invertEditorZoom = enabled;
    });
#endif

    ScrollWheelEvent().listen([](double x, double y) -> bool {
        if (!g_invertZoom || y == 0.0) return ListenerResult::Propagate;

        thread_local bool s_forwarding = false;
        if (s_forwarding) return ListenerResult::Propagate;

        auto scene = CCScene::get();
        if (!scene || !scene->getChildByID("PauseLayer") || hasVisibleBlockingPopup(scene)) {
            return ListenerResult::Propagate;
        }

        s_forwarding = true;
        ScrollWheelEvent().send(x, -y);
        s_forwarding = false;

        return ListenerResult::Stop;
    }, Priority::VeryEarly).leak();
}