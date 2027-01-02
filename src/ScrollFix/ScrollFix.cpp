#include <Geode/Geode.hpp>

#ifdef GEODE_IS_MACOS
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/utils/Keyboard.hpp>

using namespace geode::prelude;

namespace {
    bool g_scrollFixEnabled = false;
    bool g_invertEditorZoom = false;
    bool g_invertEditorPan = false;
    bool g_invertZoom = false;

    bool hasVisibleBlockingPopup(CCScene* scene) {
        if (!scene) return false;
        auto children = scene->getChildren();
        if (!children) return false;

        for (auto child : CCArrayExt<CCNode*>(children)) {
            if (child && child->isVisible() && typeinfo_cast<FLAlertLayer*>(child)) return true;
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
        if (!g_scrollFixEnabled) return EditorUI::scrollWheel(y, x);

        auto kb = CCKeyboardDispatcher::get();
        bool ctrl = kb && kb->getControlKeyPressed();
        bool cmd = kb && kb->getCommandKeyPressed();
        bool alt = kb && kb->getAltKeyPressed();
        bool zoomModifierHeld = ctrl || cmd;
        bool invert = zoomModifierHeld ? g_invertEditorZoom : g_invertEditorPan;

        float newY = (y != 0.0f && invert) ? -y : y;
        log::debug(
            "Editor Scroll: y={} -> {} x={} ctrl={} cmd={} alt={} invert={}",
            y, newY, x, ctrl, cmd, alt, invert
        );
        return EditorUI::scrollWheel(newY, x);
    }
};

$execute {
    g_scrollFixEnabled = Mod::get()->getSettingValue<bool>("scroll-fix");
    g_invertEditorZoom = Mod::get()->getSettingValue<bool>("invert-editor-zoom");
    g_invertEditorPan = Mod::get()->getSettingValue<bool>("invert-editor-pan");
    g_invertZoom = Mod::get()->getSettingValue<bool>("invert-zoom");

    listenForSettingChanges<bool>("scroll-fix", [](bool enabled) {
        g_scrollFixEnabled = enabled;
    });
    listenForSettingChanges<bool>("invert-editor-zoom", [](bool enabled) {
        g_invertEditorZoom = enabled;
    });
    listenForSettingChanges<bool>("invert-editor-pan", [](bool enabled) {
        g_invertEditorPan = enabled;
    });
    listenForSettingChanges<bool>("invert-zoom", [](bool enabled) {
        g_invertZoom = enabled;
    });

    ScrollWheelEvent().listen([](double x, double y) -> bool {
        if (!g_scrollFixEnabled || !g_invertZoom || y == 0.0) return ListenerResult::Propagate;

        thread_local bool s_forwarding = false;
        if (s_forwarding) return ListenerResult::Propagate;

        auto scene = CCScene::get();
        if (!scene || !scene->getChildByID("PauseLayer") || hasVisibleBlockingPopup(scene)) {
            return ListenerResult::Propagate;
        }

        struct ForwardGuard {
            bool& flag;
            explicit ForwardGuard(bool& f) : flag(f) {flag = true; }
            ~ForwardGuard() {flag = false; }
        } guard(s_forwarding);

        ScrollWheelEvent().send(x, -y);
        return ListenerResult::Stop;
    }, Priority::VeryEarly).leak();
}
#endif