#include <ixwebsocket/IXNetSystem.h>
#include <ixwebsocket/IXWebSocket.h>

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <ctime>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace geode::prelude;
namespace fs = std::filesystem;

namespace {
    std::atomic<bool> g_enabled = true;
    std::mutex g_runMutex;
    std::string g_levelName = "Unknown Level";
    std::string g_runName = "No Run";
    int g_startPercent = 0;
    int g_endPercent = 0;

    //Cache Settings
    std::mutex g_settingsMutex;
    std::string g_filenameFormat = "{level} - {run} - {date} {time}";
    std::string g_obsPassword;

    std::mutex g_socketMutex;
    std::unique_ptr<ix::WebSocket> g_obsSocket;
    bool g_netInitialized = false;

    std::string getFilenameFormat() {
        std::lock_guard lock(g_settingsMutex);
        return g_filenameFormat;
    }

    std::string getObsPassword() {
        std::lock_guard lock(g_settingsMutex);
        return g_obsPassword;
    }

    void updateFilenameFormat(std::string value) {
        std::lock_guard lock(g_settingsMutex);
        g_filenameFormat = std::move(value);
    }

    void updateObsPassword(std::string value) {
        std::lock_guard lock(g_settingsMutex);
        g_obsPassword = std::move(value);
    }

    void setRun(std::string level, std::string run, int start, int end) {
        std::lock_guard lock(g_runMutex);
        g_levelName = std::move(level);
        g_runName = std::move(run);
        g_startPercent = start;
        g_endPercent = end;
    }

    std::uint32_t rotateRight(std::uint32_t value, std::uint32_t amount) {
        return (value >> amount) | (value << (32U - amount));
    }

    //Hashing
    std::array<std::uint8_t, 32> sha256(std::string_view input) {
        static constexpr std::array<std::uint32_t, 64> constants = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
            0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
            0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
            0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
            0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
            0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
            0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
            0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
            0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
        };

        std::vector<std::uint8_t> data(input.begin(), input.end());
        const std::uint64_t bitLength = static_cast<std::uint64_t>(data.size())  * 8ULL;

        data.push_back(0x80);
        while ((data.size() % 64U) != 56U) data.push_back(0x00);
        for (int shift = 56; shift >= 0; shift -= 8) data.push_back(static_cast<std::uint8_t>((bitLength >> shift) & 0xffU));

        std::array<std::uint32_t, 8> hash = {
            0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
            0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
        };

        for (size_t block = 0; block < data.size(); block += 64U) {
            std::array<std::uint32_t, 64> words{};

            for (size_t i = 0; i < 16; i++) {
                size_t offset = block + i * 4U;
                words[i] =
                    (static_cast<std::uint32_t>(data[offset]) << 24U) |
                    (static_cast<std::uint32_t>(data[offset + 1]) << 16U) |
                    (static_cast<std::uint32_t>(data[offset + 2]) << 8U) |
                    static_cast<std::uint32_t>(data[offset + 3]);
            }

            for (size_t i = 16; i < 64; i++) {
                auto s0 = rotateRight(words[i - 15], 7) ^ rotateRight(words[i - 15], 18) ^ (words[i - 15] >> 3U);
                auto s1 = rotateRight(words[i - 2], 17) ^ rotateRight(words[i - 2], 19) ^ (words[i - 2] >> 10U);
                words[i] = words[i - 16] + s0 + words[i - 7] + s1;
            }

            auto a = hash[0];
            auto b = hash[1];
            auto c = hash[2];
            auto d = hash[3];
            auto e = hash[4];
            auto f = hash[5];
            auto g = hash[6];
            auto h = hash[7];

            for (size_t i = 0; i < 64; i++) {
                auto sum1 = rotateRight(e, 6) ^ rotateRight(e, 11) ^ rotateRight(e, 25);
                auto choose = (e & f) ^ ((~e) & g);
                auto temp1 = h + sum1 + choose + constants[i] + words[i];

                auto sum0 = rotateRight(a, 2) ^ rotateRight(a, 13) ^ rotateRight(a, 22);
                auto majority = (a & b) ^ (a & c) ^ (b & c);
                auto temp2 = sum0 + majority;

                h = g; g = f; f = e; e = d + temp1; d = c; c = b; b = a; a = temp1 + temp2;
            }

            hash[0] += a;
            hash[1] += b;
            hash[2] += c;
            hash[3] += d;
            hash[4] += e;
            hash[5] += f;
            hash[6] += g;
            hash[7] += h;
        }

        std::array<std::uint8_t, 32> result{};
        for (size_t i = 0; i < hash.size(); i++) {
            result[i * 4U] = static_cast<std::uint8_t>((hash[i] >> 24U) & 0xffU);
            result[i * 4U + 1U] = static_cast<std::uint8_t>((hash[i] >> 16U) & 0xffU);
            result[i * 4U + 2U] = static_cast<std::uint8_t>((hash[i] >> 8U) & 0xffU);
            result[i * 4U + 3U] = static_cast<std::uint8_t>(hash[i] & 0xffU);
        }
        return result;
    }

    std::string base64Encode(std::uint8_t const* data, size_t size) {
        static constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string output;
        output.reserve(((size + 2U) / 3U) * 4U);

        for (size_t i = 0; i < size; i += 3U) {
            std::uint32_t value = static_cast<std::uint32_t>(data[i]) << 16U;
            bool hasSecond = i + 1U < size;
            bool hasThird = i + 2U < size;

            if (hasSecond) value |= static_cast<std::uint32_t>(data[i + 1U]) << 8U;
            if (hasThird) value |= static_cast<std::uint32_t>(data[i + 2U]);

            output.push_back(alphabet[(value >> 18U) & 0x3fU]);
            output.push_back(alphabet[(value >> 12U) & 0x3fU]);
            output.push_back(hasSecond ? alphabet[(value >> 6U) & 0x3fU] : '=');
            output.push_back(hasThird ? alphabet[value & 0x3fU] : '=');
        }
        return output;
    }

    std::string makeObsAuthentication(std::string const& pass, std::string const& salt, std::string const& chall) {
        auto secretHash = sha256(pass + salt);
        auto secret = base64Encode(secretHash.data(), secretHash.size());
        auto responseHash = sha256(secret + chall);
        return base64Encode(responseHash.data(), responseHash.size());
    }

    std::string expandTokens(
        std::string_view format,
        std::string_view level,
        std::string_view run,
        int start, int end,
        std::string_view date,
        std::string_view time,
        std::string_view datetime
    ) {
        std::string out;
        out.reserve(format.size() + level.size() + run.size() + 32);

        std::string startStr = std::to_string(start);
        std::string endStr = std::to_string(end);

        size_t i = 0;
        while (i < format.size()) {
            if (format[i] == '{') {
                size_t close = format.find('}', i + 1);
                if (close != std::string_view::npos) {
                    std::string_view token = format.substr(i, close - i + 1);
                    if (token == "{level}") {out += level; i = close + 1; continue; }
                    if (token == "{run}") {out += run; i = close + 1; continue; }
                    if (token == "{start}") {out += startStr; i = close + 1; continue; }
                    if (token == "{end}") {out += endStr; i = close + 1; continue; }
                    if (token == "{date}") {out += date; i = close + 1; continue; }
                    if (token == "{time}") {out += time; i = close + 1; continue; }
                    if (token == "{datetime}") {out += datetime; i = close + 1; continue; }
                }
            }
            out.push_back(format[i]);
            i++;
        }
        return out;
    }

    std::tm getLocalTime(std::time_t timestamp) {
        std::tm result{};
#ifdef _WIN32
        localtime_s(&result, &timestamp);
#else
        localtime_r(&timestamp, &result);
#endif
        return result;
    }

    bool isWindowsReservedName(std::string_view name) {
        auto stem = name.substr(0, name.find('.'));
        while (!stem.empty() && stem.back() == ' ') stem.remove_suffix(1);

        std::string upper;
        upper.reserve(stem.size());
        for (char c : stem) {
            auto uc = static_cast<unsigned char>(c);
            upper.push_back(static_cast<char>((uc >= 'a' && uc <= 'z') ? (uc - 32) : uc));
        }

        static constexpr std::array<std::string_view, 22> reserved = {
            "CON", "PRN", "AUX", "NUL",
            "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
            "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"
        };
        return std::find(reserved.begin(), reserved.end(), upper) != reserved.end();
    }

    std::string sanitizeFilename(std::string value) {
        static constexpr std::string_view invalid = "/\\:*?\"<>|";

        for (char& character : value) {
            auto byte = static_cast<unsigned char>(character);
            if (byte < 32 || invalid.find(character) != std::string_view::npos) character = '_';
        }

        while (!value.empty() && (value.back() == '.' || value.back() == ' ')) value.pop_back();
        constexpr size_t maxLen = 200;
        if (value.size() > maxLen) {
            size_t cut = maxLen;
            while (cut > 0 && (static_cast<unsigned char>(value[cut]) & 0xC0U) == 0x80U) cut--;
            value.resize(cut);
            while (!value.empty() && (value.back() == '.' || value.back() == ' ')) value.pop_back();
        }

        if (value.empty()) value = "Replay";
        if (isWindowsReservedName(value)) value.insert(value.begin(), '_');
        return value;
    }

    std::string makeName() {
        std::string level, run;
        int start = 0, end = 0;

        {
            std::lock_guard lock(g_runMutex);
            level = g_levelName;
            run = g_runName;
            start = g_startPercent;
            end = g_endPercent;
        }

        auto now = std::time(nullptr);
        auto local = getLocalTime(now);

        char dateBuffer[32]{};
        char timeBuffer[32]{};
        std::strftime(dateBuffer, sizeof(dateBuffer), "%Y-%m-%d", &local);
        std::strftime(timeBuffer, sizeof(timeBuffer), "%H-%M-%S", &local);

        std::string date = dateBuffer;
        std::string time = timeBuffer;
        std::string dateTime = date + " " + time;

        auto format = getFilenameFormat();
        if (format.empty()) format = "{level} - {run} - {date} {time}";

        auto expanded = expandTokens(format, level, run, start, end, date, time, dateTime);
        return sanitizeFilename(std::move(expanded));
    }

    void notify(std::string message, NotificationIcon icon) {
        queueInMainThread([message = std::move(message), icon] {
            Notification::create(message, icon)->show();
        });
    }

    fs::path pathFromUtf8(std::string_view text) {
        if (text.empty()) return {};
        return fs::path(std::u8string_view(
            reinterpret_cast<char8_t const*>(text.data()),
            text.size()
        ));
    }
    
    void renameReplay(std::string const& savedPath) {
        try {
            fs::path source = pathFromUtf8(savedPath);
            std::error_code error;

            if (!fs::exists(source, error) || error) {
                log::error("OBS Replay Namer: Saved Replay Path Is Unavailable: {}", savedPath);
                notify("Replay Saved, But Its File Could Not Be Found", NotificationIcon::Error);
                return;
            }

            auto baseName = makeName();
            auto extension = source.extension();
            auto parent = source.parent_path();
            fs::path target = parent / pathFromUtf8(baseName);
            target += extension;

            if (target == source) {
                log::info("(OBS Replay Namer): Replay Already Named {}", baseName);
                return;
            }

            for (unsigned int suffix = 2; fs::exists(target, error) && !error; suffix++) {
                target = parent / pathFromUtf8(fmt::format("{} ({})", baseName, suffix));
                target += extension;
            }

            if (error) {
                log::error("[QOL Mod (OBS Replay Namer)]: Could Not Check Destination Path: {}", error.message());
                notify("Replay Saved, But The Filename Could Not Be Checked", NotificationIcon::Error);
                return;
            }

            //ReplayBufferSaved Is Emitted After OBS Has Saved The Replay
            //Perform One Rename Attempt. Never Block The WebSocket Callback
            //With A Multi-Second Sleep/Retry Loop
            if (!g_enabled.load(std::memory_order_relaxed)) return;
            fs::rename(source, target, error);
            if (error) {
                log::error("[QOL Mod (OBS Replay Namer)]: Rename Failed For {}: {}", savedPath, error.message());
                notify("Replay Saved, But Renaming Failed", NotificationIcon::Error);
                return;
            }

            notify("Replay Renamed: " + baseName, NotificationIcon::Success);
        } catch (std::exception const& exception) {
            log::error("(OBS Replay Namer): Exception While Renaming Replay: {}", exception.what());
            notify("Replay Saved, But Renaming Failed", NotificationIcon::Error);
        }
    }

    void sendIdentify(ix::WebSocket& socket, matjson::Value const& hello) {
        auto rpcVersion = hello["d"]["rpcVersion"].asInt().unwrapOr(1);
        matjson::Value identify;

        if (hello["d"].contains("authentication") && hello["d"]["authentication"].isObject()) {
            auto salt = hello["d"]["authentication"]["salt"].asString().unwrapOr("");
            auto challenge = hello["d"]["authentication"]["challenge"].asString().unwrapOr("");
            auto password = getObsPassword();

            if (salt.empty() || challenge.empty() || password.empty()) {
                log::error("[QOL Mod (OBS Replay Namer)]: OBS Requires Authentication, But The Password Is Missing Or Invalid");
                notify("OBS Requires A WebSocket Password, But The Password Is Missing Or Invalid. Set It In QOLMod Settings", NotificationIcon::Error);
                return;
            }

            auto authentication = makeObsAuthentication(password, salt, challenge);
            identify = matjson::makeObject({
                {"op", 1},
                {"d", matjson::makeObject({
                    {"rpcVersion", rpcVersion},
                    {"eventSubscriptions", 64},
                    {"authentication", authentication}
                })}
            });
        } else {
            identify = matjson::makeObject({
                {"op", 1},
                {"d", matjson::makeObject({
                    {"rpcVersion", rpcVersion},
                    {"eventSubscriptions", 64}
                })}
            });
        }
        socket.send(identify.dump(matjson::NO_INDENTATION));
    }

    void onMessage(ix::WebSocket& socket, std::string const& message) {
        auto json = matjson::parse(message).unwrapOr(matjson::Value());
        auto opcode = json["op"].asInt().unwrapOr(-1);

        if (opcode == 0) {
            sendIdentify(socket, json);
            return;
        }
        if (opcode == 2) {
            log::info("[QOL Mod (OBS Replay Namer)]: Identified With OBS WebSocket");
            return;
        }
        if (opcode != 5) return;

        auto eventType = json["d"]["eventType"].asString().unwrapOr("");
        if (eventType != "ReplayBufferSaved") return;

        auto path = json["d"]["eventData"]["savedReplayPath"].asString().unwrapOr("");
        if (!path.empty()) renameReplay(path);
    }

    void startObsSocket() {
        std::lock_guard lock(g_socketMutex);
        if (g_obsSocket) return;

        if (!g_netInitialized) {
            ix::initNetSystem();
            g_netInitialized = true;
        }

        auto socket = std::make_unique<ix::WebSocket>();
        ix::WebSocket* rawSocket = socket.get();

        socket->setUrl("ws://127.0.0.1:4455");
        socket->setPingInterval(30);
        socket->enableAutomaticReconnection();
        socket->setMinWaitBetweenReconnectionRetries(1000);
        socket->setMaxWaitBetweenReconnectionRetries(10000);

        socket->setOnMessageCallback([rawSocket](ix::WebSocketMessagePtr const& message) {
            if (!message || !g_enabled.load(std::memory_order_relaxed)) return;

            switch (message->type) {
                case ix::WebSocketMessageType::Message:
                    onMessage(*rawSocket, message->str);
                    break;
                case ix::WebSocketMessageType::Open:
                    log::info("(OBS Replay Namer): WebSocket Connected! Waiting For OBS Handshake");
                    break;     
                case ix::WebSocketMessageType::Close:
                    log::warn("(OBS Replay Namer): WebSocket Disconnected. Automatic Reconnection Is Enabled");
                    break;
                case ix::WebSocketMessageType::Error:
                    log::warn("(OBS Replay Namer): WebSocket Connection Error: {}", message->errorInfo.reason);
                    break;
                default:
                    break;
            }
        });

        socket->start();
        g_obsSocket = std::move(socket);
    }

    void stopObsSocket() {
        std::unique_ptr<ix::WebSocket> socket;
        {
            std::lock_guard lock(g_socketMutex);
            socket = std::move(g_obsSocket);
        }
        if (socket) socket->stop();
    }
}

class $modify(NamerPlayLayer, PlayLayer) {
public:
    struct Fields {
        std::string levelName = "Unknown Level";
        bool isPlatformer = false;
        bool isStartPos = false;
        int start = 0;
        int lastEnd = -1;
        int lastFinalEnd = -1;
        bool attemptFinished = false;
        bool hasFinalRun = false;
    };

    void writeRun(int end, bool isFinal) {
        if (!g_enabled.load(std::memory_order_relaxed) || !m_level) return;

        int start = m_fields->isStartPos ? m_fields->start : 0;
        std::string run;

        if (m_fields->isPlatformer) run = "Platformer";
        else if (m_fields->isStartPos) run = fmt::format("{}%-{}%", start, end);
        else run = fmt::format("{}%", end);

        setRun(m_fields->levelName, std::move(run), start, end);

        if (isFinal) {
            m_fields->hasFinalRun = true;
            m_fields->attemptFinished = true;
            m_fields->lastFinalEnd = end;
        }
        m_fields->lastEnd = end;
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        m_fields->levelName = m_level ? std::string(m_level->m_levelName) : "Unknown Level";
        m_fields->isPlatformer = m_level && m_level->isPlatformer();
        m_fields->isStartPos = m_startPosObject != nullptr;
        m_fields->start = m_fields->isStartPos ? getCurrentPercentInt() : 0;
        m_fields->lastEnd = -1;
        m_fields->lastFinalEnd = -1;
        m_fields->attemptFinished = false;
        m_fields->hasFinalRun = false;

        setRun(m_fields->levelName, "No Run", m_fields->start, m_fields->start);
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();

        m_fields->isStartPos = m_startPosObject != nullptr;
        m_fields->start = m_startPosObject ? getCurrentPercentInt() : 0;
        m_fields->lastEnd = -1;
        m_fields->attemptFinished = false;

        if (!m_fields->hasFinalRun) {
            setRun(m_fields->levelName, "No Run", m_fields->start, m_fields->start);
        }
    }

    void update(float dt) {
        PlayLayer::update(dt);

        if (!g_enabled.load(std::memory_order_relaxed) || !m_level || m_isPaused || m_hasCompletedLevel || m_fields->attemptFinished) return;

        int end = getCurrentPercentInt();
        if (end == m_fields->lastEnd) return;
        if (m_fields->hasFinalRun && end <= m_fields->lastFinalEnd) return;

        writeRun(end, false);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);

        if (!g_enabled.load(std::memory_order_relaxed)) return;
        if (player && object != m_anticheatSpike && player->m_isDead && !m_fields->attemptFinished) {
            writeRun(getCurrentPercentInt(), true);
        }
    }

    void levelComplete() {
        writeRun(100, true);
        PlayLayer::levelComplete();
    }
};

class PasswordSettingV3 final : public SettingV3 {
protected:
    std::string m_defaultValue;
    std::string m_value;

public:
    static Result<std::shared_ptr<SettingV3>> parse(
        std::string const& key,
        std::string const& modID,
        matjson::Value const& json
    ) {
        auto res = std::make_shared<PasswordSettingV3>();
        auto root = checkJson(json, "PasswordSettingV3");

        res->init(key, modID, root);
        res->parseNameAndDescription(root);
        res->parseEnableIf(root);
        root.has("default").into(res->m_defaultValue);
        res->m_value = res->m_defaultValue;

        root.checkUnknownKeys();
        return root.ok(std::static_pointer_cast<SettingV3>(res));
    }

    std::string const& getDefaultValue() const {return m_defaultValue; }
    std::string const& getValue() const {return m_value; }

    void setValue(std::string value) {
        m_value = std::move(value);
        updateObsPassword(m_value);
        this->markChanged();
    }

    bool load(matjson::Value const& json) override {
        auto res = json.asString();
        if (!res) return false;
        m_value = res.unwrap();
        updateObsPassword(m_value);
        log::info("(OBS Replay Namer): load() Read Password");
        return true;
    }

    bool save(matjson::Value& json) const override {
        json = m_value;
        log::info("(OBS Replay Namer): save() Wrote Password");
        return true;
    }

    bool isDefaultValue() const override {return m_value == m_defaultValue; }
    void reset() override {this->setValue(m_defaultValue); }

    SettingNodeV3* createNode(float width) override;
};

class PasswordSettingNodeV3 final : public SettingNodeV3 {
protected:
    TextInput* m_input = nullptr;

    std::shared_ptr<PasswordSettingV3> getPasswordSetting() const {
        return std::static_pointer_cast<PasswordSettingV3>(this->getSetting());
    }

    bool init(std::shared_ptr<PasswordSettingV3> setting, float width) {
        if (!SettingNodeV3::init(setting, width)) return false;

        m_input = TextInput::create(140.f, "Password", "chatFont.fnt");
        m_input->setPasswordMode(true);
        m_input->setScale(0.75f);
        m_input->setAnchorPoint({0.5f, 0.5f});
        m_input->setString(setting->getValue(), false);
        m_input->setCallback([this](std::string const&) {
            this->markChanged(m_input);
        });

        auto menu = this->getButtonMenu();
        menu->setContentWidth(120.f);
        menu->addChild(m_input);
        if (menu->getLayout()) menu->updateLayout();
        else {
            m_input->setPosition({
                menu->getContentWidth() / 2.f,
                menu->getContentHeight() / 2.f
            });
        }

        this->updateState(nullptr);
        return true;
    }

    void updateState(CCNode* invoker) override {
        SettingNodeV3::updateState(invoker);
        if (m_input) m_input->setEnabled(this->getSetting()->shouldEnable());
    }

    void onCommit() override {
        auto value = std::string(m_input->getString());
        this->getPasswordSetting()->setValue(std::move(value));
        (void)Mod::get()->saveData();
    }

    void onResetToDefault() override {
        m_input->setString(this->getPasswordSetting()->getDefaultValue(), false);
        this->markChanged(m_input);
    }

public:
    static PasswordSettingNodeV3* create(std::shared_ptr<PasswordSettingV3> setting, float width) {
        auto ret = new PasswordSettingNodeV3();
        if (ret && ret->init(setting, width)) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }

    bool hasUncommittedChanges() const override {
        return m_input && std::string(m_input->getString()) != this->getPasswordSetting()->getValue();
    }

    bool hasNonDefaultValue() const override {
        return m_input && std::string(m_input->getString()) != this->getPasswordSetting()->getDefaultValue();
    }
};

SettingNodeV3* PasswordSettingV3::createNode(float width) {
    return PasswordSettingNodeV3::create(
        std::static_pointer_cast<PasswordSettingV3>(shared_from_this()),
        width
    );
}

$on_mod(Loaded) {
    if (auto res = Mod::get()->registerCustomSettingType("password-string", &PasswordSettingV3::parse); !res) {
        log::error("(OBS Replay Namer): Failed To Register Password Setting: {}", res.unwrapErr());
    }
    //Read Settings Before The WebSocket Starts, Then Keep Thread Safe
    //Cache Syncronized Whenever The User Changes Either Setting
    updateFilenameFormat(Mod::get()->getSettingValue<std::string>("obs-filename-format"));
    listenForSettingChanges<std::string>("obs-filename-format", [](std::string value) {
        updateFilenameFormat(std::move(value));
    });

    if (auto setting = std::dynamic_pointer_cast<PasswordSettingV3>(Mod::get()->getSetting("obs-websocket-password"))) {
        updateObsPassword(setting->getValue());
    }

    g_enabled.store(Mod::get()->getSettingValue<bool>("obs-replay-namer"));
    listenForSettingChanges<bool>("obs-replay-namer", [](bool enabled) {
        g_enabled.store(enabled);
        if (enabled) startObsSocket();
        else stopObsSocket();
    });

    if (g_enabled.load()) {
        startObsSocket();
    }
}
