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

struct ApToast
{
    std::string title;
    std::string detail;
    uint32_t accentRgba = 0x7AA6FFFF; // RRGGBBAA
    double createdSec = 0.0;
    double durationSec = 5.0;
};

struct ApReceivedItem
{
    std::string itemKey;
    std::string itemName;
    int senderSlot = 0;
    std::string senderName;
    int flags = 0;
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
    std::atomic<bool> deathLinkEnabled{ false };
    std::atomic<bool> autoConnectEnabled{ false };

    // Connection control
    void Connect(const std::string& hostPort, const std::string& slot, const std::string& pass, bool deathLink);
    void Disconnect();
    bool StartSoloFromFile(const std::string& seedFilePath = "");

    // Thread-safe state queries for Randomizer & Overlay
    State GetState() const { return state_.load(); }
    std::string GetStatusText() const;
    bool HasSlotData() const;
    uint64_t GetSlotDataRevision() const { return slotDataRevision_.load(); }
    ApSlotConfig GetSlotConfigSnapshot() const;

    // Outgoing game -> AP events
    void SendLocationCheck(const std::string& locationKey);
    void SendEndingReached(const std::string& endingKey);
    void SendChat(const std::string& text);
    void SendDeathLink(const std::string& cause = "");
    void UpdateItemSavedCount(uint32_t savedCount);
    void SetDeathLinkEnabled(bool enabled);
    void SetAutoConnectEnabled(bool enabled);

    // Incoming AP -> game queues
    std::vector<ApReceivedItem> PollReceivedItems(uint32_t& outSavedCount, bool& outSyncReady);
    bool ConsumePendingDeathLink(std::string& outSource, std::string& outCause);
    std::vector<ApFeedMessage> GetRecentMessages(size_t maxCount = 18) const;
    std::vector<ApToast> GetActiveToasts(size_t maxCount = 5) const;
    void PushFeedMessage(const std::string& text, uint32_t rgba = 0xE6ECF5FF);
    void PushToast(const std::string& title, const std::string& detail, uint32_t accentRgba = 0x7AA6FFFF);

    // Monotonic revision counter so Overlay only repaints when state changes
    uint64_t GetUiRevision() const { return uiRevision_.load(); }

    // Stats for HUD
    size_t GetChecksSentCount() const;
    size_t GetTotalChecksCount() const;
    size_t GetReceivedItemCount() const;
    size_t GetStoneTabletCount() const;
    std::string GetGoalDisplayName() const;

private:
    void NetworkThreadMain(std::string hostPort, std::string slot, std::string pass, bool deathLink);
    void HandlePacket(const std::string& jsonText);
    void QueueSend(const std::string& packetJson);
    void FlushSendQueue(void* wsHandle);

    // Helpers (must be called with mutex_ held)
    std::string ResolvePlayerNameLocked(int slot) const;
    std::string ResolveItemNameLocked(int playerSlot, int64_t itemId) const;
    std::string ResolveLocationNameLocked(int playerSlot, int64_t locId) const;
    static std::string GenerateUuid();

    std::string modDir_;
    std::string clientUuid_;
    std::atomic<State> state_{ State::Disconnected };
    std::atomic<bool> stopRequested_{ false };
    std::atomic<uint64_t> uiRevision_{ 1 };
    std::atomic<uint64_t> slotDataRevision_{ 0 };
    std::thread netThread_;

    mutable std::mutex mutex_;
    std::string statusText_ = "Disconnected";
    bool hasSlotData_ = false;
    bool itemSavedCountReady_ = false;
    bool initialItemsSynced_ = false;
    ApSlotConfig slotConfig_;
    std::unordered_set<int64_t> sentLocationIds_;
    std::unordered_set<std::string> completedLocationKeys_;
    std::unordered_set<std::string> pendingEndingKeys_;
    std::vector<ApReceivedItem> receivedItems_;
    uint32_t itemSavedCount_ = 0;
    bool goalSent_ = false;

    bool pendingDeathLink_ = false;
    std::string pendingDeathSource_;
    std::string pendingDeathCause_;
    double lastDeathLinkSentTime_ = 0.0;

    std::deque<std::string> sendQueue_;
    std::deque<ApFeedMessage> feed_;
    std::deque<ApToast> toasts_;
    std::unordered_map<int, std::string> playerNames_;
    std::unordered_map<int, std::string> slotGames_;
    std::unordered_map<std::string, std::unordered_map<int64_t, std::string>> itemNamesByGame_;
    std::unordered_map<std::string, std::unordered_map<int64_t, std::string>> locationNamesByGame_;
    int mySlot_ = 0;
    int myTeam_ = 0;
};
