#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct ApFeedMessage
{
    std::string text;
    uint32_t rgba = 0xFFFFFFFF; // RRGGBBAA
};

struct ApSlotConfig
{
    std::string seedStr;
    uint32_t seed = 0;
    int startingRoom = 0;
    int minChapter = 1;
    int maxChapter = 10;
    bool shuffleSlots = false;
    bool shuffleEnemies = false;
    bool minibossesChapter = false;
    bool ngPlus = false;
    bool shuffleUpgrades = false;
    bool forceAncientSouls = false;
    bool shuffleBgm = false;
    bool balanceEnemies = false;
    bool deathLink = false;
    std::string goalName = "ending_c";
    std::vector<std::string> victoryLocations;
    std::unordered_map<std::string, int64_t> keyToAddress;
    std::unordered_map<int64_t, std::string> codeToKey;
    std::unordered_map<std::string, std::string> placements; // actor/portal key -> item/map key
};

class ApClient
{
public:
    enum class State
    {
        Disconnected,
        Connecting,
        Connected,
        SoloMode,
        Error
    };

    explicit ApClient(const std::string& modDir);
    ~ApClient();

    // Persistent config (ap_config.ini next to xinput1_3.dll)
    void LoadConfig();
    void SaveConfig() const;

    std::string server = "archipelago.gg:38281";
    std::string slotName = "Player1";
    std::string password;
    bool deathLinkEnabled = false;

    // Connection control
    void Connect(const std::string& hostPort, const std::string& slot, const std::string& pass, bool deathLink);
    void Disconnect();
    bool StartSoloFromFile(const std::string& seedFilePath = "");

    // Thread-safe state queries for Randomizer & Overlay
    State GetState() const { return state_.load(); }
    std::string GetStatusText() const;
    bool HasSlotData() const;
    ApSlotConfig GetSlotConfigSnapshot() const;

    // Outgoing game -> AP events
    void SendLocationCheck(const std::string& locationKey);
    void SendEndingReached(const std::string& endingKey);
    void SendChat(const std::string& text);
    void SendDeathLink(const std::string& cause = "");
    void UpdateItemSavedCount(uint32_t savedCount);
    void SetDeathLinkEnabled(bool enabled);

    // Incoming AP -> game queues
    std::vector<std::string> PollReceivedItems(uint32_t& outSavedCount);
    bool ConsumePendingDeathLink(std::string& outSource, std::string& outCause);
    std::vector<ApFeedMessage> GetRecentMessages(size_t maxCount = 18) const;
    void PushFeedMessage(const std::string& text, uint32_t rgba = 0xE6ECF5FF);

    // Stats for HUD
    size_t GetChecksSentCount() const;
    size_t GetTotalChecksCount() const;
    size_t GetReceivedItemCount() const;

private:
    void NetworkThreadMain(std::string hostPort, std::string slot, std::string pass, bool deathLink);
    void HandlePacket(const std::string& jsonText);
    void QueueSend(const std::string& packetJson);
    void FlushSendQueue(void* wsHandle);

    std::string modDir_;
    std::atomic<State> state_{ State::Disconnected };
    std::atomic<bool> stopRequested_{ false };
    std::thread netThread_;

    mutable std::mutex mutex_;
    std::string statusText_ = "Disconnected";
    bool hasSlotData_ = false;
    ApSlotConfig slotConfig_;
    std::unordered_set<int64_t> sentLocationIds_;
    std::vector<std::string> receivedItems_;
    uint32_t itemSavedCount_ = 0;
    bool goalSent_ = false;

    bool pendingDeathLink_ = false;
    std::string pendingDeathSource_;
    std::string pendingDeathCause_;
    double lastDeathLinkSentTime_ = 0.0;

    std::deque<std::string> sendQueue_;
    std::deque<ApFeedMessage> feed_;
    std::unordered_map<int, std::string> playerNames_;
    int mySlot_ = 0;
    int myTeam_ = 0;
};
