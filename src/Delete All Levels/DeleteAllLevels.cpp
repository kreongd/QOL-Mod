#include <Geode/Geode.hpp>
#include <Geode/modify/LevelBrowserLayer.hpp>
#include <Geode/Enums.hpp>
#include <Geode/utils/cocos.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <vector>

using namespace geode::prelude;

class $modify(DALLLevelBrowserLayer, LevelBrowserLayer) {
    bool init(GJSearchObject* object) {
        if (!LevelBrowserLayer::init(object)) {
            return false;
        }

        if (!Mod::get()->getSettingValue<bool>("delete-all-levels")) {
            return true;
        }

        if (!object || object->m_searchType != SearchType::SavedLevels) {
            return true;
        }
        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        this->addChild(menu, 200);

        constexpr float kBadgeSize = 46.f;
        auto badge = NineSlice::create("GJ_square01.png");
        badge->setContentSize({kBadgeSize, kBadgeSize});
        badge->setColor({55, 25, 85});
        badge->setAnchorPoint({0.f, 0.f});

        auto xIcon = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
        xIcon->setPosition({kBadgeSize / 2.f, kBadgeSize / 2.f});
        xIcon->setScale(1.4f);

        auto composite = CCNode::create();
        composite->setContentSize({kBadgeSize, kBadgeSize});
        composite->addChild(badge);
        composite->addChild(xIcon);

        auto xBtn = CCMenuItemSpriteExtra::create(
            composite, this, menu_selector(DALLLevelBrowserLayer::onNukeEverything)
        );
        xBtn->setScale(0.55f);
        xBtn->setPosition({70.f, 25.f});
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
            [this](FLAlertLayer*, bool btn2) {
                if (btn2) this->nukeEverything();
            }
        );
    }

    void nukeEverything() {
        auto glm = GameLevelManager::sharedState();
        std::vector<GJGameLevel*> saved;

        std::vector<int> folders = { 0 };
        if (glm->m_onlineFolders) {
            CCDictionaryExt<int, CCObject*> folderDict(glm->m_onlineFolders);
            for (auto [id, _] : folderDict) folders.push_back(id);
        }

        for (int folder : folders) {
            for (bool favorite : {true, false}) {
                auto arr = glm->getSavedLevels(favorite, folder);
                if (!arr) continue;
                for (auto level : CCArrayExt<GJGameLevel*>(arr)) {
                    if (level) saved.push_back(level);
                }
            }
        }
        log::info("QOL: Found {} saved levels to delete", saved.size());
        for (auto level : saved) {
            glm->deleteLevel(level);
        }
        auto llm = LocalLevelManager::sharedState();
        if (llm->m_localLevels) {
            llm->m_localLevels->removeAllObjects();
        }
        llm->updateLevelOrder();
        llm->save(false);

        this->onBack(nullptr);
    }
};