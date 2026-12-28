#include <Geode/Geode.hpp>
#include <Geode/modify/LevelBrowserLayer.hpp>
#include <Geode/Enums.hpp>
#include <Geode/utils/cocos.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/NineSlice.hpp>

#include <unordered_set>
#include <vector>

using namespace geode::prelude;

class $modify(DALLLevelBrowserLayer, LevelBrowserLayer) {
    bool init(GJSearchObject* object) {
        if (!LevelBrowserLayer::init(object)) return false;
        if (!Mod::get()->getSettingValue<bool>("delete-all-levels")) return true;
        if (!object || object->m_searchType != SearchType::SavedLevels) return true;

        auto menu = CCMenu::create();
        if (!menu) return true;
        menu->setPosition({0.f, 0.f});
        this->addChild(menu, 200);

        constexpr float kBadgeSize = 46.0f;
        auto badge = NineSlice::create("GJ_square01.png");
        if (!badge) return true;

        badge->setContentSize({kBadgeSize, kBadgeSize});
        badge->setColor({55, 25, 85});
        badge->setAnchorPoint({0.f, 0.f});

        auto xIcon = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
        if (!xIcon) return true;
        xIcon->setPosition({kBadgeSize / 2.0f, kBadgeSize / 2.0f});
        xIcon->setScale(1.4f);

        auto composite = CCNode::create();
        composite->setContentSize({kBadgeSize, kBadgeSize});
        composite->addChild(badge);
        composite->addChild(xIcon);

        auto xBtn = CCMenuItemSpriteExtra::create(
            composite, this, menu_selector(DALLLevelBrowserLayer::onNukeEverything)
        );
        if (!xBtn) return true;
        xBtn->setScale(0.55f);
        xBtn->setPosition({70.f, 25.0f});
        menu->addChild(xBtn);

        return true;
    }

    void onNukeEverything(CCObject*) {
        createQuickPopup(
            "Delete EVERYTHING?",
            "This Will <cr>Permanently Delete</c> All Favorited,\n"
            "Downloaded, And Created Levels\n\nThis <cr>Cannot Be Undone</c>"
            "...\nAre You Sure You Want To Continue?",
            "Cancel", "Delete All",
            [this](FLAlertLayer*, bool conf) {
                if (conf) this->nukeEverything();
            }
        );
    }

    void nukeEverything() {
        auto glm = GameLevelManager::sharedState();
        if (!glm) {
            Notification::create("Could Not Access The Level Manager", NotificationIcon::Error)->show();
            return;
        }

        //Folder zero is always included. A folder dictionary may also contain
        //zero, so use a set to avoid scanning it twice.
        std::unordered_set<int> folderIds;
        folderIds.insert(0);

        if (glm->m_onlineFolders) {
            CCDictionaryExt<int, CCObject*> folders(glm->m_onlineFolders);
            for (auto [id, _] : folders) folderIds.insert(id);
        }

        //Snapshot Pointers Before Deleting
        std::vector<GJGameLevel*> levelsToDelete;
        std::unordered_set<GJGameLevel*> seenLevels;

        for (int folder : folderIds) {
            for (bool favorite : {true, false}) {
                auto arr = glm->getSavedLevels(favorite, folder);
                if (!arr) continue;

                for (auto level : CCArrayExt<GJGameLevel*>(arr)) {
                    if (level && seenLevels.insert(level).second) levelsToDelete.push_back(level);
                }
            }
        }

        log::info("[QOL Mod]: Deleting {} Saved Levels", levelsToDelete.size());
        for (auto level : levelsToDelete) glm->deleteLevel(level);

        auto llm = LocalLevelManager::sharedState();
        if (llm) {
            if (llm->m_localLevels) llm->m_localLevels->removeAllObjects();
            llm->updateLevelOrder();
            llm->save(false);
        }

        Notification::create(
            fmt::format("Deleted {} Saved Levels And Cleared Created Levels", levelsToDelete.size()),
            NotificationIcon::Success
        )->show();

        this->onBack(nullptr);
    }
};
