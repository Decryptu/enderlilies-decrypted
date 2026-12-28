#include "pch.h"
#include "ApClient.h"
#include "JsonMini.h"

#include <Windows.h>
#include <winhttp.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>

#pragma comment(lib, "winhttp.lib")

namespace
{
    double NowSeconds()
    {
        return std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    double EpochSeconds()
    {
        return std::chrono::duration<double>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    std::string TrimCopy(std::string s)
    {
        auto notSpace = [](unsigned char ch) { return !std::isspace(ch); };
        s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
        s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
        return s;
    }

    std::string UrlDecode(const std::string& in)
    {
        std::string out;
        out.reserve(in.size());
        for (size_t i = 0; i < in.size(); ++i)
        {
            if (in[i] == '%' && i + 2 < in.size())
            {
                char hex[3] = { in[i + 1], in[i + 2], 0 };
                char* end = nullptr;
                long val = std::strtol(hex, &end, 16);
                if (end == hex + 2)
                {
                    out.push_back(static_cast<char>(val));
                    i += 2;
                    continue;
                }
            }
            out.push_back(in[i]);
        }
        return out;
    }

    // Parses host:port, ws://host:port, wss://host:port, /connect host:port, or archipelago://slot:pass@host:port
    bool ParseConnectionTarget(
        const std::string& input,
        std::wstring& outHost,
        INTERNET_PORT& outPort,
        bool& outForcePlain,
        std::string& ioSlot,
        std::string& ioPass)
    {
        std::string s = TrimCopy(input);
        if (s.size() >= 9 && _strnicmp(s.c_str(), "/connect ", 9) == 0)
            s = TrimCopy(s.substr(9));

        outForcePlain = false;
        if (s.rfind("wss://", 0) == 0)
        {
            s = s.substr(6);
        }
        else if (s.rfind("ws://", 0) == 0)
        {
            s = s.substr(5);
            outForcePlain = true;
        }
        else if (s.rfind("archipelago://", 0) == 0)
        {
            s = s.substr(14);
        }

        size_t slash = s.find('/');
        if (slash != std::string::npos)
            s = s.substr(0, slash);

        size_t atPos = s.find('@');
        if (atPos != std::string::npos)
        {
            std::string userInfo = s.substr(0, atPos);
            s = s.substr(atPos + 1);
            size_t sep = userInfo.find(':');
            if (sep != std::string::npos)
            {
                if (ioSlot.empty()) ioSlot = UrlDecode(userInfo.substr(0, sep));
                if (ioPass.empty()) ioPass = UrlDecode(userInfo.substr(sep + 1));
            }
            else if (ioSlot.empty())
            {
                ioSlot = UrlDecode(userInfo);
            }
        }

        std::string host = s;
        INTERNET_PORT port = 38281;
        size_t colon = s.rfind(':');
        if (colon != std::string::npos)
        {
            host = s.substr(0, colon);
            port = static_cast<INTERNET_PORT>(std::strtoul(s.substr(colon + 1).c_str(), nullptr, 10));
            if (port == 0) port = 38281;
        }
        if (host.empty())
            return false;

        if (host == "localhost" || host == "127.0.0.1")
            outForcePlain = true;

        outHost.assign(host.begin(), host.end());
        outPort = port;
        return true;
    }

    uint32_t ColorForItemFlags(int flags)
    {
        if (flags & 1) return 0xAF99EFFF; // Progression (plum/violet)
        if (flags & 2) return 0x6D8BE8FF; // Useful (slate blue)
        if (flags & 4) return 0xFA8072FF; // Trap (salmon)
        return 0x5CE1E6FF;                // Filler (cyan)
    }

    double ComputeToastDuration(const std::string& text)
    {
        double sec = 4.2 + static_cast<double>(text.size()) * 0.032;
        if (sec < 4.5) return 4.5;
        if (sec > 8.5) return 8.5;
        return sec;
    }

    void ApplySettingLine(ApSlotConfig& cfg, const std::string& item)
    {
        if (item == "shuffle_slots") cfg.shuffleSlots = true;
        else if (item == "shuffle_enemies") cfg.shuffleEnemies = true;
        else if (item == "minibosses_chapter") cfg.minibossesChapter = true;
        else if (item == "NG+") cfg.ngPlus = true;
        else if (item == "shuffle_upgrades") cfg.shuffleUpgrades = true;
        else if (item == "force_ancient_souls") cfg.forceAncientSouls = true;
        else if (item == "shuffle_bgm") cfg.shuffleBgm = true;
        else if (item == "balance_enemies") cfg.balanceEnemies = true;
        else if (item == "death_link") cfg.deathLink = true;
        else if (item.rfind("starting_room", 0) == 0)
        {
            size_t eq = item.find_first_of(":=");
            if (eq != std::string::npos)
                cfg.startingRoom = std::atoi(item.substr(eq + 1).c_str());
        }
        else if (item.rfind("start_chapter", 0) == 0)
        {
            size_t eq = item.find_first_of(":=");
            if (eq != std::string::npos)
                cfg.minChapter = std::atoi(item.substr(eq + 1).c_str());
        }
        else if (item.rfind("max_chapter", 0) == 0)
        {
            size_t eq = item.find_first_of(":=");
            if (eq != std::string::npos)
                cfg.maxChapter = std::atoi(item.substr(eq + 1).c_str());
        }
    }
}

ApClient::ApClient(const std::string& modDir) : modDir_(modDir)
{
    LoadConfig();
    PushFeedMessage("Ender Lilies Decrypted ready. Press F1 to open Archipelago overlay.", 0xC8D8F0FF);
}

ApClient::~ApClient()
{
    Disconnect();
}

void ApClient::LoadConfig()
{
    std::ifstream in(modDir_ + "/ap_config.ini");
    if (!in.is_open())
        return;

    std::string line;
    while (std::getline(in, line))
    {
        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string key = TrimCopy(line.substr(0, eq));
        std::string val = TrimCopy(line.substr(eq + 1));
        if (key == "server" && !val.empty()) server = val;
        else if (key == "slot" && !val.empty()) slotName = val;
        else if (key == "password") password = val;
        else if (key == "death_link") deathLinkEnabled = (val == "1" || val == "true");
    }
}

void ApClient::SaveConfig() const
{
    std::ofstream out(modDir_ + "/ap_config.ini", std::ios::trunc);
    if (!out.is_open())
        return;
    out << "server=" << server << "\n";
    out << "slot=" << slotName << "\n";
    out << "password=" << password << "\n";
    out << "death_link=" << (deathLinkEnabled ? "1" : "0") << "\n";
}

void ApClient::Connect(const std::string& hostPort, const std::string& slot, const std::string& pass, bool deathLink)
{
    Disconnect();

    server = TrimCopy(hostPort);
    slotName = TrimCopy(slot);
    password = pass;
    deathLinkEnabled = deathLink;
    SaveConfig();

    stopRequested_.store(false);
    state_.store(State::Connecting);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        statusText_ = "Connecting to " + server + "...";
        hasSlotData_ = false;
        itemSavedCountReady_ = false;
        initialItemsSynced_ = false;
        sentLocationIds_.clear();
        receivedItems_.clear();
        sendQueue_.clear();
        goalSent_ = false;
        pendingDeathLink_ = false;
    }
    ++uiRevision_;

    PushFeedMessage("Connecting to " + server + " as " + slotName + "...", 0xFFE082FF);
    netThread_ = std::thread(&ApClient::NetworkThreadMain, this, server, slotName, password, deathLinkEnabled);
}

void ApClient::Disconnect()
{
    stopRequested_.store(true);
    if (netThread_.joinable())
        netThread_.join();

    state_.store(State::Disconnected);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        statusText_ = "Disconnected";
        sendQueue_.clear();
    }
    ++uiRevision_;
}

bool ApClient::StartSoloFromFile(const std::string& seedFilePath)
{
    Disconnect();

    std::string path = seedFilePath.empty() ? (modDir_ + "/EnderLiliesSeed.txt") : seedFilePath;
    std::ifstream file(path);

    ApSlotConfig cfg;
    cfg.victoryLocations = { "Ending_A", "Ending_B", "Ending_C" };

    if (file.is_open())
    {
        std::string line;
        while (std::getline(file, line))
        {
            size_t sep = line.find(':');
            if (sep == std::string::npos || sep == 0)
                continue;
            std::string location = TrimCopy(line.substr(0, sep));
            std::string item = TrimCopy(line.substr(sep + 1));
            if (location == "SEED")
            {
                cfg.seedStr = item;
                unsigned long long parsed = 0;
                std::stringstream(item.substr(0, 19)) >> parsed;
                cfg.seed = static_cast<uint32_t>(parsed % INT_MAX);
            }
            else if (location == "SETTINGS")
            {
                ApplySettingLine(cfg, item);
            }
            else
            {
                cfg.placements[location] = item;
            }
        }
        PushFeedMessage("Play Solo loaded from " + path, 0x81C784FF);
    }
    else
    {
        cfg.seed = static_cast<uint32_t>(EpochSeconds()) % INT_MAX;
        cfg.seedStr = std::to_string(cfg.seed);
        PushFeedMessage("Play Solo active (no EnderLiliesSeed.txt found; running clean solo profile).", 0x81C784FF);
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        slotConfig_ = std::move(cfg);
        hasSlotData_ = true;
        itemSavedCountReady_ = true;
        initialItemsSynced_ = true;
        statusText_ = "Play Solo (Seed " + slotConfig_.seedStr + ")";
    }
    state_.store(State::SoloMode);
    ++uiRevision_;
    PushToast("Play Solo", "Seed " + slotConfig_.seedStr + " active", 0x81C784FF);
    return true;
}

std::string ApClient::GetStatusText() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return statusText_;
}

bool ApClient::HasSlotData() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return hasSlotData_;
}

ApSlotConfig ApClient::GetSlotConfigSnapshot() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return slotConfig_;
}

void ApClient::QueueSend(const std::string& packetJson)
{
    std::lock_guard<std::mutex> lock(mutex_);
    sendQueue_.push_back(packetJson);
}

void ApClient::SendLocationCheck(const std::string& locationKey)
{
    int64_t locId = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_.load() != State::Connected)
            return;
        auto it = slotConfig_.keyToAddress.find(locationKey);
        if (it == slotConfig_.keyToAddress.end())
            return;
        locId = it->second;
        if (!sentLocationIds_.insert(locId).second)
            return;
    }
    ++uiRevision_;

    JsonMini::Value pkt = JsonMini::Value::Object({
        { "cmd", JsonMini::Value::Str("LocationChecks") },
        { "locations", JsonMini::Value::Array({ JsonMini::Value::Int(locId) }) }
    });
    QueueSend(JsonMini::Dump(JsonMini::Value::Array({ std::move(pkt) })));
}

void ApClient::SendEndingReached(const std::string& endingKey)
{
    bool shouldSendGoal = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_.load() != State::Connected || goalSent_)
            return;
        for (const auto& v : slotConfig_.victoryLocations)
        {
            if (v == endingKey)
            {
                shouldSendGoal = true;
                goalSent_ = true;
                break;
            }
        }
    }
    if (shouldSendGoal)
    {
        JsonMini::Value pkt = JsonMini::Value::Object({
            { "cmd", JsonMini::Value::Str("StatusUpdate") },
            { "status", JsonMini::Value::Int(30) }
        });
        QueueSend(JsonMini::Dump(JsonMini::Value::Array({ std::move(pkt) })));
        PushFeedMessage("Goal completed (" + endingKey + ")! Sent ClientGoal to Archipelago.", 0xFFD54FFF);
        PushToast("Goal Completed!", "Reached " + endingKey + " — Victory sent!", 0xFFD54FFF);
    }
}

void ApClient::SendChat(const std::string& text)
{
    std::string trimmed = TrimCopy(text);
    if (trimmed.empty())
        return;

    if (state_.load() != State::Connected)
    {
        PushFeedMessage("[Local] Not connected to Archipelago.", 0xEF9A9AFF);
        return;
    }

    JsonMini::Value pkt = JsonMini::Value::Object({
        { "cmd", JsonMini::Value::Str("Say") },
        { "text", JsonMini::Value::Str(trimmed) }
    });
    QueueSend(JsonMini::Dump(JsonMini::Value::Array({ std::move(pkt) })));
}

void ApClient::SendDeathLink(const std::string& cause)
{
    if (!deathLinkEnabled || state_.load() != State::Connected)
        return;

    double now = EpochSeconds();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (now - lastDeathLinkSentTime_ < 3.0)
            return;
        lastDeathLinkSentTime_ = now;
    }

    JsonMini::Value data = JsonMini::Value::Object({
        { "time", JsonMini::Value::Num(now) },
        { "source", JsonMini::Value::Str(slotName) },
        { "cause", JsonMini::Value::Str(cause.empty() ? (slotName + " fell to the Blight.") : cause) }
    });
    JsonMini::Value pkt = JsonMini::Value::Object({
        { "cmd", JsonMini::Value::Str("Bounce") },
        { "tags", JsonMini::Value::Array({ JsonMini::Value::Str("DeathLink") }) },
        { "data", std::move(data) }
    });
    QueueSend(JsonMini::Dump(JsonMini::Value::Array({ std::move(pkt) })));
    PushFeedMessage("[DeathLink] Sent death to multiworld.", 0xFA8072FF);
    PushToast("DeathLink Sent", "Your death echoed across the multiworld.", 0xFA8072FF);
}

void ApClient::SetDeathLinkEnabled(bool enabled)
{
    deathLinkEnabled = enabled;
    SaveConfig();
    ++uiRevision_;
    if (state_.load() != State::Connected)
        return;

    JsonMini::Value tags = JsonMini::Value::Array();
    if (enabled)
        tags.arrVal.push_back(JsonMini::Value::Str("DeathLink"));

    JsonMini::Value pkt = JsonMini::Value::Object({
        { "cmd", JsonMini::Value::Str("ConnectUpdate") },
        { "tags", std::move(tags) }
    });
    QueueSend(JsonMini::Dump(JsonMini::Value::Array({ std::move(pkt) })));
}

void ApClient::UpdateItemSavedCount(uint32_t savedCount)
{
    int team = 0, slot = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (savedCount <= itemSavedCount_)
            return;
        itemSavedCount_ = savedCount;
        if (state_.load() != State::Connected)
            return;
        team = myTeam_;
        slot = mySlot_;
    }

    std::string key = "Slot:" + std::to_string(team) + ":" + std::to_string(slot) + ":ItemSavedCount";
    JsonMini::Value pkt = JsonMini::Value::Object({
        { "cmd", JsonMini::Value::Str("Set") },
        { "key", JsonMini::Value::Str(key) },
        { "default", JsonMini::Value::Int(0) },
        { "want_reply", JsonMini::Value::Bool(false) },
        { "operations", JsonMini::Value::Array({
            JsonMini::Value::Object({
                { "operation", JsonMini::Value::Str("replace") },
                { "value", JsonMini::Value::Int(savedCount) }
            })
        }) }
    });
    QueueSend(JsonMini::Dump(JsonMini::Value::Array({ std::move(pkt) })));
}

std::vector<ApReceivedItem> ApClient::PollReceivedItems(uint32_t& outSavedCount, bool& outSyncReady)
{
    std::lock_guard<std::mutex> lock(mutex_);
    outSavedCount = itemSavedCount_;
    outSyncReady = itemSavedCountReady_;
    return receivedItems_;
}

bool ApClient::ConsumePendingDeathLink(std::string& outSource, std::string& outCause)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!pendingDeathLink_)
        return false;
    pendingDeathLink_ = false;
    outSource = pendingDeathSource_;
    outCause = pendingDeathCause_;
    return true;
}

void ApClient::PushFeedMessage(const std::string& text, uint32_t rgba)
{
    std::lock_guard<std::mutex> lock(mutex_);
    feed_.push_back({ text, rgba });
    while (feed_.size() > 64)
        feed_.pop_front();
    ++uiRevision_;
}

void ApClient::PushToast(const std::string& title, const std::string& detail, uint32_t accentRgba)
{
    double now = NowSeconds();
    double dur = ComputeToastDuration(title + " " + detail);
    std::lock_guard<std::mutex> lock(mutex_);
    toasts_.push_back({ title, detail, accentRgba, now, dur });
    while (toasts_.size() > 16)
        toasts_.pop_front();
    ++uiRevision_;
}

std::vector<ApFeedMessage> ApClient::GetRecentMessages(size_t maxCount) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<ApFeedMessage> out;
    size_t start = feed_.size() > maxCount ? (feed_.size() - maxCount) : 0;
    for (size_t i = start; i < feed_.size(); ++i)
        out.push_back(feed_[i]);
    return out;
}

std::vector<ApToast> ApClient::GetActiveToasts(size_t maxCount) const
{
    double now = NowSeconds();
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<ApToast> active;
    for (const auto& t : toasts_)
    {
        if (now - t.createdSec < t.durationSec)
            active.push_back(t);
    }
    if (active.size() > maxCount)
        active.erase(active.begin(), active.begin() + (active.size() - maxCount));
    return active;
}

size_t ApClient::GetChecksSentCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return sentLocationIds_.size();
}

size_t ApClient::GetTotalChecksCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return slotConfig_.keyToAddress.size();
}

size_t ApClient::GetReceivedItemCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return receivedItems_.size();
}

std::string ApClient::ResolvePlayerNameLocked(int slot) const
{
    if (slot <= 0)
        return "Server";
    auto it = playerNames_.find(slot);
    if (it != playerNames_.end() && !it->second.empty())
        return it->second;
    return "Player " + std::to_string(slot);
}

std::string ApClient::ResolveItemNameLocked(int playerSlot, int64_t itemId) const
{
    auto git = slotGames_.find(playerSlot);
    std::string game = (git != slotGames_.end() && !git->second.empty()) ? git->second : "Ender Lilies";
    auto gmap = itemNamesByGame_.find(game);
    if (gmap != itemNamesByGame_.end())
    {
        auto iit = gmap->second.find(itemId);
        if (iit != gmap->second.end())
            return iit->second;
    }
    if (game == "Ender Lilies")
    {
        auto kit = slotConfig_.codeToKey.find(itemId);
        if (kit != slotConfig_.codeToKey.end())
            return kit->second;
    }
    return "Item #" + std::to_string(itemId);
}

std::string ApClient::ResolveLocationNameLocked(int playerSlot, int64_t locId) const
{
    auto git = slotGames_.find(playerSlot);
    std::string game = (git != slotGames_.end() && !git->second.empty()) ? git->second : "Ender Lilies";
    auto gmap = locationNamesByGame_.find(game);
    if (gmap != locationNamesByGame_.end())
    {
        auto lit = gmap->second.find(locId);
        if (lit != gmap->second.end())
            return lit->second;
    }
    return "Location #" + std::to_string(locId);
}

void ApClient::FlushSendQueue(void* wsHandle)
{
    HINTERNET hWs = reinterpret_cast<HINTERNET>(wsHandle);
    while (!stopRequested_.load())
    {
        std::string payload;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (sendQueue_.empty())
                break;
            payload = std::move(sendQueue_.front());
            sendQueue_.pop_front();
        }
        WinHttpWebSocketSend(
            hWs,
            WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
            const_cast<char*>(payload.data()),
            static_cast<DWORD>(payload.size()));
    }
}

void ApClient::HandlePacket(const std::string& jsonText)
{
    JsonMini::Value root;
    if (!JsonMini::Parse(jsonText, root) || !root.IsArray())
        return;

    for (const auto& pkt : root.arrVal)
    {
        if (!pkt.IsObject())
            continue;
        std::string cmd = pkt.Get("cmd").AsString();

        if (cmd == "RoomInfo")
        {
            JsonMini::Value tags = JsonMini::Value::Array();
            if (deathLinkEnabled)
                tags.arrVal.push_back(JsonMini::Value::Str("DeathLink"));

            JsonMini::Value connectPkt = JsonMini::Value::Object({
                { "cmd", JsonMini::Value::Str("Connect") },
                { "password", JsonMini::Value::Str(password) },
                { "game", JsonMini::Value::Str("Ender Lilies") },
                { "name", JsonMini::Value::Str(slotName) },
                { "uuid", JsonMini::Value::Str("el-decrypted-native") },
                { "version", JsonMini::Value::Object({
                    { "major", JsonMini::Value::Int(0) },
                    { "minor", JsonMini::Value::Int(6) },
                    { "build", JsonMini::Value::Int(8) },
                    { "class", JsonMini::Value::Str("Version") }
                }) },
                { "items_handling", JsonMini::Value::Int(5) }, // RemoteItems | StartingInventory
                { "tags", std::move(tags) },
                { "slot_data", JsonMini::Value::Bool(true) }
            });
            QueueSend(JsonMini::Dump(JsonMini::Value::Array({ std::move(connectPkt) })));
        }
        else if (cmd == "Connected")
        {
            ApSlotConfig cfg;
            int slot = static_cast<int>(pkt.Get("slot").AsInt(0));
            int team = static_cast<int>(pkt.Get("team").AsInt(0));

            std::unordered_map<int, std::string> players;
            const auto& playersArr = pkt.Get("players");
            if (playersArr.IsArray())
            {
                for (const auto& p : playersArr.arrVal)
                {
                    int pTeam = static_cast<int>(p.Get("team").AsInt(team));
                    if (pTeam != team)
                        continue;
                    int ps = static_cast<int>(p.Get("slot").AsInt(0));
                    std::string alias = p.Get("alias").AsString(p.Get("name").AsString());
                    players[ps] = alias;
                }
            }

            std::unordered_map<int, std::string> slotGames;
            std::unordered_set<std::string> uniqueGames;
            uniqueGames.insert("Ender Lilies");
            const auto& slotInfoObj = pkt.Get("slot_info");
            if (slotInfoObj.IsObject())
            {
                for (const auto& [slotKey, infoVal] : slotInfoObj.objVal)
                {
                    int sNum = std::atoi(slotKey.c_str());
                    std::string gName = infoVal.Get("game").AsString();
                    if (!gName.empty())
                    {
                        slotGames[sNum] = gName;
                        uniqueGames.insert(gName);
                    }
                }
            }

            std::unordered_set<int64_t> alreadyChecked;
            const auto& checkedArr = pkt.Get("checked_locations");
            if (checkedArr.IsArray())
            {
                for (const auto& loc : checkedArr.arrVal)
                    alreadyChecked.insert(loc.AsInt());
            }

            const auto& sd = pkt.Get("slot_data");
            if (sd.IsObject())
            {
                for (const auto& [k, v] : sd.objVal)
                {
                    if (k == "AP.victory" && v.IsArray())
                    {
                        for (const auto& elem : v.arrVal)
                            cfg.victoryLocations.push_back(elem.AsString());
                    }
                    else if (k == "AP.goal")
                    {
                        cfg.goalName = v.AsString("ending_c");
                    }
                    else if (k == "AP.key_to_address" && v.IsObject())
                    {
                        for (const auto& [locKey, addrVal] : v.objVal)
                            cfg.keyToAddress[locKey] = addrVal.AsInt();
                    }
                    else if (k == "AP.key_to_code" && v.IsObject())
                    {
                        for (const auto& [itemKey, codeVal] : v.objVal)
                            cfg.codeToKey[codeVal.AsInt()] = itemKey;
                    }
                    else if (k == "SEED")
                    {
                        cfg.seedStr = v.AsString();
                        unsigned long long parsed = 0;
                        std::stringstream(cfg.seedStr.substr(0, 19)) >> parsed;
                        cfg.seed = static_cast<uint32_t>(parsed % INT_MAX);
                    }
                    else if (k.rfind("SETTINGS:", 0) == 0)
                    {
                        std::string setting = k.substr(9);
                        if (!v.IsNull())
                            setting += "=" + v.AsString();
                        ApplySettingLine(cfg, setting);
                    }
                    else if (k.rfind("AP.", 0) != 0)
                    {
                        cfg.placements[k] = v.AsString();
                    }
                }
            }

            if (cfg.deathLink && !deathLinkEnabled)
                SetDeathLinkEnabled(true);

            {
                std::lock_guard<std::mutex> lock(mutex_);
                mySlot_ = slot;
                myTeam_ = team;
                playerNames_ = std::move(players);
                slotGames_ = std::move(slotGames);
                slotConfig_ = std::move(cfg);
                sentLocationIds_ = std::move(alreadyChecked);
                hasSlotData_ = true;
                itemSavedCountReady_ = false;
                statusText_ = "Connected (" + slotName + ")";
            }
            state_.store(State::Connected);
            ++uiRevision_;
            PushFeedMessage("Connected to Archipelago as " + slotName + "!", 0x81C784FF);
            PushToast("Archipelago Connected", "Connected as " + slotName, 0x81C784FF);

            // Request DataPackage for all games in this multiworld so item & location names resolve properly
            JsonMini::Value gamesArr = JsonMini::Value::Array();
            for (const auto& g : uniqueGames)
                gamesArr.arrVal.push_back(JsonMini::Value::Str(g));
            JsonMini::Value dpPkt = JsonMini::Value::Object({
                { "cmd", JsonMini::Value::Str("GetDataPackage") },
                { "games", std::move(gamesArr) }
            });

            // Fetch persisted ItemSavedCount
            std::string dsKey = "Slot:" + std::to_string(team) + ":" + std::to_string(slot) + ":ItemSavedCount";
            JsonMini::Value getPkt = JsonMini::Value::Object({
                { "cmd", JsonMini::Value::Str("Get") },
                { "keys", JsonMini::Value::Array({ JsonMini::Value::Str(dsKey) }) }
            });
            QueueSend(JsonMini::Dump(JsonMini::Value::Array({ std::move(dpPkt), std::move(getPkt) })));
        }
        else if (cmd == "DataPackage")
        {
            const auto& gamesObj = pkt.Get("data").Get("games");
            if (gamesObj.IsObject())
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (const auto& [gameName, gData] : gamesObj.objVal)
                {
                    const auto& itemsObj = gData.Get("item_name_to_id");
                    if (itemsObj.IsObject())
                    {
                        auto& dest = itemNamesByGame_[gameName];
                        for (const auto& [iName, iId] : itemsObj.objVal)
                            dest[iId.AsInt()] = iName;
                    }
                    const auto& locsObj = gData.Get("location_name_to_id");
                    if (locsObj.IsObject())
                    {
                        auto& dest = locationNamesByGame_[gameName];
                        for (const auto& [lName, lId] : locsObj.objVal)
                            dest[lId.AsInt()] = lName;
                    }
                }
                // Backfill human-readable names for any already-received items
                for (auto& ri : receivedItems_)
                {
                    if (ri.itemName.empty() || ri.itemName == ri.itemKey)
                    {
                        for (const auto& [code, key] : slotConfig_.codeToKey)
                        {
                            if (key == ri.itemKey)
                            {
                                ri.itemName = ResolveItemNameLocked(mySlot_, code);
                                break;
                            }
                        }
                    }
                }
            }
        }
        else if (cmd == "RoomUpdate")
        {
            bool changed = false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                const auto& checkedArr = pkt.Get("checked_locations");
                if (checkedArr.IsArray())
                {
                    for (const auto& loc : checkedArr.arrVal)
                    {
                        if (sentLocationIds_.insert(loc.AsInt()).second)
                            changed = true;
                    }
                }
                const auto& playersArr = pkt.Get("players");
                if (playersArr.IsArray())
                {
                    for (const auto& p : playersArr.arrVal)
                    {
                        int pTeam = static_cast<int>(p.Get("team").AsInt(myTeam_));
                        if (pTeam != myTeam_)
                            continue;
                        int ps = static_cast<int>(p.Get("slot").AsInt(0));
                        std::string alias = p.Get("alias").AsString(p.Get("name").AsString());
                        if (ps > 0 && !alias.empty())
                        {
                            playerNames_[ps] = alias;
                            changed = true;
                        }
                    }
                }
            }
            if (changed)
                ++uiRevision_;
        }
        else if (cmd == "ConnectionRefused")
        {
            std::string errs;
            const auto& arr = pkt.Get("errors");
            if (arr.IsArray())
            {
                for (const auto& e : arr.arrVal)
                {
                    if (!errs.empty()) errs += ", ";
                    errs += e.AsString();
                }
            }
            {
                std::lock_guard<std::mutex> lock(mutex_);
                statusText_ = "Refused: " + errs;
            }
            state_.store(State::Error);
            stopRequested_.store(true);
            ++uiRevision_;
            PushFeedMessage("Connection refused: " + errs, 0xEF5350FF);
            PushToast("Connection Refused", errs, 0xEF5350FF);
        }
        else if (cmd == "Retrieved")
        {
            const auto& keys = pkt.Get("keys");
            if (keys.IsObject())
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (const auto& [k, v] : keys.objVal)
                {
                    if (k.find("ItemSavedCount") != std::string::npos)
                    {
                        if (!v.IsNull())
                            itemSavedCount_ = static_cast<uint32_t>(v.AsInt(0));
                        itemSavedCountReady_ = true;
                    }
                }
            }
            ++uiRevision_;
        }
        else if (cmd == "ReceivedItems")
        {
            size_t index = static_cast<size_t>(pkt.Get("index").AsInt(0));
            const auto& itemsArr = pkt.Get("items");
            std::vector<ApToast> pendingToasts;
            if (itemsArr.IsArray())
            {
                std::lock_guard<std::mutex> lock(mutex_);
                bool isLiveDelta = initialItemsSynced_ && index > 0;
                if (index == 0)
                    receivedItems_.clear();
                for (size_t i = 0; i < itemsArr.arrVal.size(); ++i)
                {
                    const auto& itemObj = itemsArr.arrVal[i];
                    int64_t code = itemObj.Get("item").AsInt(0);
                    int senderSlot = static_cast<int>(itemObj.Get("player").AsInt(0));
                    int flags = static_cast<int>(itemObj.Get("flags").AsInt(0));
                    auto it = slotConfig_.codeToKey.find(code);
                    if (it != slotConfig_.codeToKey.end())
                    {
                        size_t globalIdx = index + i;
                        if (globalIdx >= receivedItems_.size())
                        {
                            ApReceivedItem ri;
                            ri.itemKey = it->second;
                            ri.itemName = ResolveItemNameLocked(mySlot_, code);
                            ri.senderSlot = senderSlot;
                            ri.senderName = ResolvePlayerNameLocked(senderSlot);
                            ri.flags = flags;
                            receivedItems_.push_back(ri);

                            // Only toast live arrivals (not historical replay on initial connect)
                            if (isLiveDelta || (itemSavedCountReady_ && globalIdx >= itemSavedCount_))
                            {
                                std::string detail;
                                if (senderSlot == mySlot_ && mySlot_ > 0)
                                    detail = "Found " + ri.itemName + "!";
                                else if (senderSlot <= 0)
                                    detail = ri.itemName + " (Server)";
                                else
                                    detail = ri.itemName + " from " + ri.senderName;
                                pendingToasts.push_back({
                                    "Item Received",
                                    detail,
                                    ColorForItemFlags(flags),
                                    0.0,
                                    0.0
                                });
                            }
                        }
                    }
                }
                initialItemsSynced_ = true;
            }
            ++uiRevision_;
            for (const auto& t : pendingToasts)
                PushToast(t.title, t.detail, t.accentRgba);
        }
        else if (cmd == "PrintJSON")
        {
            std::string msgType = pkt.Get("type").AsString();
            const auto& dataArr = pkt.Get("data");
            if (dataArr.IsArray())
            {
                std::string line;
                uint32_t color = 0xE6ECF5FF;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    for (const auto& part : dataArr.arrVal)
                    {
                        std::string ptype = part.Get("type").AsString();
                        std::string text = part.Get("text").AsString();
                        if (ptype == "player_id")
                        {
                            int pid = std::atoi(text.c_str());
                            line += ResolvePlayerNameLocked(pid);
                        }
                        else if (ptype == "item_id")
                        {
                            int flags = static_cast<int>(part.Get("flags").AsInt(0));
                            int ownerSlot = static_cast<int>(part.Get("player").AsInt(mySlot_));
                            int64_t itemId = std::strtoll(text.c_str(), nullptr, 10);
                            color = ColorForItemFlags(flags);
                            line += ResolveItemNameLocked(ownerSlot, itemId);
                        }
                        else if (ptype == "location_id")
                        {
                            int ownerSlot = static_cast<int>(part.Get("player").AsInt(mySlot_));
                            int64_t locId = std::strtoll(text.c_str(), nullptr, 10);
                            line += ResolveLocationNameLocked(ownerSlot, locId);
                        }
                        else
                        {
                            line += text;
                        }
                    }
                }
                if (!line.empty())
                    PushFeedMessage(line, color);

                // Emit targeted in-game toast notifications for ItemSend and Hint involving this player
                if (msgType == "ItemSend")
                {
                    int receiving = static_cast<int>(pkt.Get("receiving").AsInt(0));
                    const auto& itemObj = pkt.Get("item");
                    int sender = static_cast<int>(itemObj.Get("player").AsInt(0));
                    int64_t itemId = itemObj.Get("item").AsInt(0);
                    int flags = static_cast<int>(itemObj.Get("flags").AsInt(0));

                    std::string toastTitle, toastDetail;
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        if (sender == mySlot_ && receiving != mySlot_ && receiving > 0)
                        {
                            std::string iName = ResolveItemNameLocked(receiving, itemId);
                            std::string rName = ResolvePlayerNameLocked(receiving);
                            toastTitle = "Check Sent";
                            toastDetail = "Sent " + iName + " to " + rName + "!";
                        }
                        else if (sender == mySlot_ && receiving == mySlot_ && mySlot_ > 0)
                        {
                            std::string iName = ResolveItemNameLocked(mySlot_, itemId);
                            toastTitle = "Item Found";
                            toastDetail = "Found " + iName + "!";
                        }
                    }
                    if (!toastTitle.empty())
                        PushToast(toastTitle, toastDetail, ColorForItemFlags(flags));
                }
                else if (msgType == "Hint")
                {
                    int receiving = static_cast<int>(pkt.Get("receiving").AsInt(0));
                    const auto& itemObj = pkt.Get("item");
                    int finder = static_cast<int>(itemObj.Get("player").AsInt(0));
                    int64_t itemId = itemObj.Get("item").AsInt(0);
                    int64_t locId = itemObj.Get("location").AsInt(0);
                    int flags = static_cast<int>(itemObj.Get("flags").AsInt(0));

                    std::string toastDetail;
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        if (receiving == mySlot_ || finder == mySlot_)
                        {
                            std::string iName = ResolveItemNameLocked(receiving, itemId);
                            std::string lName = ResolveLocationNameLocked(finder, locId);
                            std::string fName = ResolvePlayerNameLocked(finder);
                            std::string rName = ResolvePlayerNameLocked(receiving);
                            if (receiving == mySlot_ && finder == mySlot_)
                                toastDetail = "Your " + iName + " is at " + lName;
                            else if (receiving == mySlot_)
                                toastDetail = "Your " + iName + " is at " + lName + " (" + fName + ")";
                            else
                                toastDetail = rName + "'s " + iName + " is at your " + lName;
                        }
                    }
                    if (!toastDetail.empty())
                        PushToast("Hint", toastDetail, ColorForItemFlags(flags));
                }
            }
        }
        else if (cmd == "Bounced")
        {
            const auto& tags = pkt.Get("tags");
            bool isDeathLink = false;
            if (tags.IsArray())
            {
                for (const auto& t : tags.arrVal)
                {
                    if (t.AsString() == "DeathLink")
                    {
                        isDeathLink = true;
                        break;
                    }
                }
            }
            if (isDeathLink && deathLinkEnabled)
            {
                const auto& data = pkt.Get("data");
                std::string source = data.Get("source").AsString("Unknown");
                std::string cause = data.Get("cause").AsString();
                if (source != slotName)
                {
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        pendingDeathLink_ = true;
                        pendingDeathSource_ = source;
                        pendingDeathCause_ = cause;
                    }
                    std::string msg = cause.empty() ? (source + " died!") : cause;
                    PushFeedMessage("[DeathLink] " + msg, 0xFA8072FF);
                    PushToast("DeathLink", msg, 0xFA8072FF);
                }
            }
        }
    }
}

void ApClient::NetworkThreadMain(std::string hostPort, std::string slot, std::string pass, bool deathLink)
{
    (void)deathLink;

    std::wstring host;
    INTERNET_PORT port = 38281;
    bool forcePlain = false;
    if (!ParseConnectionTarget(hostPort, host, port, forcePlain, slot, pass))
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            statusText_ = "Invalid server address";
        }
        state_.store(State::Error);
        ++uiRevision_;
        return;
    }
    if (!slot.empty() && slot != slotName)
        slotName = slot;
    if (!pass.empty() && pass != password)
        password = pass;

    static constexpr int kRetryDelays[] = { 2, 5, 10, 20, 30 };
    int retryAttempt = 0;
    bool everConnected = false;

    while (!stopRequested_.load())
    {
        HINTERNET hSession = WinHttpOpen(
            L"EnderLiliesDecrypted/1.1",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
        if (!hSession)
        {
            state_.store(State::Error);
            ++uiRevision_;
            return;
        }

        DWORD timeoutMs = 5000;
        WinHttpSetOption(hSession, WINHTTP_OPTION_CONNECT_TIMEOUT, &timeoutMs, sizeof(timeoutMs));
        WinHttpSetOption(hSession, WINHTTP_OPTION_RECEIVE_TIMEOUT, &timeoutMs, sizeof(timeoutMs));

        HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), port, 0);
        if (!hConnect)
        {
            WinHttpCloseHandle(hSession);
            state_.store(State::Error);
            ++uiRevision_;
            return;
        }

        auto tryUpgrade = [&](bool useTls) -> HINTERNET {
            DWORD flags = useTls ? WINHTTP_FLAG_SECURE : 0;
            HINTERNET hReq = WinHttpOpenRequest(
                hConnect, L"GET", L"/", nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
            if (!hReq)
                return nullptr;
            if (!WinHttpSetOption(hReq, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0))
            {
                WinHttpCloseHandle(hReq);
                return nullptr;
            }
            if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
                !WinHttpReceiveResponse(hReq, nullptr))
            {
                WinHttpCloseHandle(hReq);
                return nullptr;
            }
            HINTERNET hWs = WinHttpWebSocketCompleteUpgrade(hReq, 0);
            WinHttpCloseHandle(hReq);
            return hWs;
        };

        HINTERNET hWs = nullptr;
        if (!forcePlain)
            hWs = tryUpgrade(true);
        if (!hWs && !stopRequested_.load())
            hWs = tryUpgrade(false);

        if (!hWs)
        {
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            if (!everConnected)
            {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    statusText_ = "Connection failed";
                }
                state_.store(State::Error);
                ++uiRevision_;
                PushFeedMessage("Failed to connect to " + hostPort, 0xEF5350FF);
                return;
            }
        }
        else
        {
            std::string recvAccum;
            std::vector<char> chunk(16384);

            while (!stopRequested_.load())
            {
                FlushSendQueue(hWs);
                if (state_.load() == State::Connected)
                {
                    everConnected = true;
                    retryAttempt = 0;
                }

                DWORD bytesRead = 0;
                WINHTTP_WEB_SOCKET_BUFFER_TYPE bufType = WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE;
                DWORD err = WinHttpWebSocketReceive(hWs, chunk.data(), static_cast<DWORD>(chunk.size()), &bytesRead, &bufType);
                if (err == ERROR_WINHTTP_TIMEOUT)
                {
                    continue;
                }
                if (err != ERROR_SUCCESS || bufType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE)
                {
                    break;
                }

                recvAccum.append(chunk.data(), bytesRead);
                if (bufType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE)
                {
                    HandlePacket(recvAccum);
                    recvAccum.clear();
                    FlushSendQueue(hWs);
                }
            }

            WinHttpWebSocketClose(hWs, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
            WinHttpCloseHandle(hWs);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
        }

        if (stopRequested_.load() || !everConnected)
            break;

        int delaySec = kRetryDelays[std::min<int>(retryAttempt++, 4)];
        {
            std::lock_guard<std::mutex> lock(mutex_);
            statusText_ = "Reconnecting in " + std::to_string(delaySec) + "s...";
        }
        state_.store(State::Connecting);
        ++uiRevision_;
        PushFeedMessage("Connection lost. Reconnecting in " + std::to_string(delaySec) + "s...", 0xFFE082FF);

        for (int ms = 0; ms < delaySec * 1000 && !stopRequested_.load(); ms += 100)
            Sleep(100);
    }

    if (state_.load() != State::Error && state_.load() != State::SoloMode)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            statusText_ = "Disconnected";
        }
        state_.store(State::Disconnected);
        ++uiRevision_;
    }
}
