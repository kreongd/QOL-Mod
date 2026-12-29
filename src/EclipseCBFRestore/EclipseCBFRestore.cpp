#include <Geode/Geode.hpp>
#include <eclipse.eclipse-menu/config.hpp>

using namespace geode::prelude;

namespace {
    constexpr auto CBS_VARIABLE = "0177";

    Mod* getCBF() {
        return Loader::get()->getLoadedMod("syzzi.click_between_frames");
    }

    class EclipseWatcher : public CCObject {
        bool m_hasSnapshot = false;
        bool m_cbf = false, m_cbs = false;

        void setPending(bool pending) {
            Mod::get()->getSavedValue("eclipse-restore-pending", pending);
            (void) Mod::get()->saveData(); //Survives Crash
        }

        void restore() {
            auto cbf = getCBF();
            if (cbf && Mod::get()->getSavedValue<bool>("eclipse-had-cbf")) {
                cbf->setSettingValue<bool>("soft-toggle", false);
                log::info("(EclipseCBFRestore): Restored Click Between Frames");
            }
            if (Mod::get()->getSavedValue<bool>("eclipse-had-cbs")) {
                GameManager::get()->setGameVariable(CBS_VARIABLE, true);
                log::info("(EclipseCBFRestore): Restored Click Between Steps");
            }
            setPending(false);
        }
public:
        void update(float) override {
            bool pending = Mod::get()->getSavedValue<bool>("eclipse-restore-pending");

            if (!Mod::get()->getSettingValue<bool>("eclipse-restore")) {
                if (pending) restore();
                m_hasSnapshot = false;
                return;
            }
            //0 = disabled, 1 = record, 2 = playback, -1 = unavailable
            int state = eclipse::config::getInternal<int>("bot.state", -1);
            if (state == 0) {
                if (pending) restore();

                auto cbf = getCBF();
                m_cbf = cbf && !cbf->getSettingValue<bool>("soft-toggle");
                m_cbs = GameManager::get()->getGameVariable(CBS_VARIABLE);
                m_hasSnapshot = true;
            } else if (!pending && m_hasSnapshot) {
                Mod::get()->setSavedValue("eclipse-had-cbf", m_cbf);
                Mod::get()->setSavedValue("eclipse-had-cbs", m_cbs);
                setPending(true);
            }
        }
    };
}

$on_game(Loaded) {
    if (!Loader::get()->isModLoaded("eclipse.eclipse-menu")) return;

    Loader::get()->queueInMainThread([] {
        static auto watcher = new EclipseWatcher();
        CCScheduler::get()->scheduleUpdateForTarget(watcher, 0, false);
    });
}