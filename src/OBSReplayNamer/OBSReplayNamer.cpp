#include <ixwebsocket/IXNetSystem.h>
#include <ixwebsocket/IXWebSocket.h>

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <thread>
#include <string>
#include <string_view>
#include <utility>

using namespace geode::prelude;
namespace fs = std::filesystem;

static std::mutex g_mutex;
static std::string g_level = "Unknown Level";
static std::string g_run = "No Run";

static void setRun(std::string level, std::string run) {
    std::lock_guard lock(g_mutex);
    g_level = std::move(level);
    g_run = std::move(run);
}

class $modify(NamerPlayLayer, PlayLayer) {
public:
    struct Fields {int start = 0;};

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        setRun(std::string(level->m_levelName), "No Run");
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->start = m_startPosObject ? getCurrentPercentInt() : 0;
    }

    void saveRun(int end) {
        std::string run;
        if (m_level->isPlatformer()) run = "Platformer";
        else if (m_startPosObject) run = fmt::format("{}%-{}%", m_fields->start, end);
        else run = fmt::format("{}%", end);
        setRun(std::string(m_level->m_levelName), run);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        if (object != m_anticheatSpike && player->m_isDead) {
            saveRun(getCurrentPercentInt());
        }
    }

    void levelComplete() {
        saveRun(100);
        PlayLayer::levelComplete();
    }
};

static std::string makeName() {
    std::string level, run;
    {
        std::lock_guard lock(g_mutex);
        level = g_level;
        run = g_run;
    }
    for (char& c : level) {
        if (static_cast<unsigned char>(c) < 32 ||
            std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos) {
                c = '_';
        }
    }
    std::time_t now = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H-%M-%S", std::localtime(&now));
    return fmt::format("{} - {} - {}", level, run, date);
}

static fs::path fromUtf8(std::string const& s) {
    return fs::path(std::u8string(s.begin(), s.end()));
}

static void notify(std::string text, NotificationIcon icon) {
    queueInMainThread([text, icon] {
        Notification::create(text, icon)->show();
    });
}

static void renameReplay(std::string const& saved) {
    fs::path source = fromUtf8(saved);
    std::string base = makeName();
    std::string ext = source.extension().string();

    std::error_code ec;
    fs::path target = source.parent_path() / fromUtf8(base + ext);
    for (int i = 2; fs::exists(target, ec); ++i) {
        target = source.parent_path() / fromUtf8(fmt::format("{} ({}){}", base, i, ext));
    }

    for (int attempt = 0; attempt < 10; ++attempt) {
        fs::rename(source, target, ec);
        if (!ec) {
            notify("Replay Saved: " + base, NotificationIcon::Success);
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    log::error("Rename Failed For {}: {}", saved, ec.message());
    notify("Replay Saved, But Rename Failed", NotificationIcon::Error);
}

static void onMessage(ix::WebSocket& socket, std::string const& text) {
    auto json = matjson::parse(text).unwrapOr(matjson::Value());
    auto op = json["op"].asInt().unwrapOr(-1);

    if (op == 0) {
        if (json["d"].contains("authentication")) {
            log::error("Turn Off Authentication In OBS WebSocket Settings");
            notify("Disable OBS WebSocket Authentication", NotificationIcon::Error);
            return;
        }
        auto identify = matjson::makeObject({
            {"op", 1},
            {"d", matjson::makeObject({
                {"rpcVersion", 1},
                {"eventSubscriptions", 64}
            })}
        });
        socket.send(identify.dump(matjson::NO_INDENTATION));
    } else if (op == 2) {
        log::info("Connected To OBS");
    } else if (op == 5) {
        auto type = json["d"]["eventType"].asString().unwrapOr("");
        if (type != "ReplayBufferSaved") return;
        auto path = json["d"]["eventData"]["savedReplayPath"].asString().unwrapOr("");
        if (!path.empty()) renameReplay(path);
    }
}

$on_mod(Loaded) {
    ix::initNetSystem();
    static auto* socket = new ix::WebSocket();
    socket->setUrl("ws://127.0.0.1:4455");
    socket->setOnMessageCallback([](ix::WebSocketMessagePtr const& msg) {
        if (msg->type == ix::WebSocketMessageType::Message) {
            onMessage(*socket, msg->str);
        }
    });
    socket->start();
}
