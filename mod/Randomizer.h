#pragma once

#include "pch.h"
#include "SDK.h"
#include "ApClient.h"
#include "SaveManager.h"
#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

static inline void ltrim(std::string& s) {
	s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](unsigned char ch) {
		return !std::isspace(ch);
	}));
}
static inline void rtrim(std::string& s) {
	s.erase(std::find_if(s.rbegin(), s.rend(), [](unsigned char ch) {
		return !std::isspace(ch);
	}).base(), s.end());
}
static inline void trim(std::string& s) {
	ltrim(s);
	rtrim(s);
}

static inline double lerp(double a, double b, double f)
{
	return a * (1.0 - f) + (b * f);
}

enum class GameTableKind
{
	None = 0,
	Aptitude,
	Generic,
	Parameter,
	Passive,
	Spirit,
	Tip,
	Map
};

struct FTableRowProxy
{
	GameTableKind tableKind = GameTableKind::None;
	int entry = 0;
	std::string tag;
	FTableRowProxy* progress = nullptr;
};

class Randomizer
{
public:
	CG::UWorld* World() { return CG::UWorld::GWorld ? *(CG::UWorld::GWorld) : nullptr; }

	explicit Randomizer(const std::string& path);
	~Randomizer();

	bool	IsReady();
	void	Update();
	void	OnSave();
	void	OnDie();
	void	OnEndingReached();
	void	EquipSpirit(CG::USummonerComponent_OnEquipSpirit_Params* params);
	void	OnInteract(CG::UObject* obj, CG::ABP_Interactable_Item_C_OnInteract_Params* params);

	ApClient* GetApClient() { return _apClient.get(); }
	SaveManager* GetSaveManager() { return _saveManager.get(); }

	bool _new_map = true;
	bool notif_visible = false;

private:
	static std::unordered_map<std::string, CG::UClass*> _bp_classes;
	std::unordered_set<int> _musics;

	std::unordered_map<CG::UClearableComponent*, std::string> _mapChecks;
	std::unordered_set<std::string> _completedChecks;
	std::vector<std::string> _receivedItems;

	std::unique_ptr<ApClient> _apClient;
	std::unique_ptr<SaveManager> _saveManager;

	bool _new_game = true;
	bool _new_data = true;
	static constexpr const int weapons_special_doors[] = { 10, 11, 12, 18 };
	static constexpr const int weapons_special_lanterns[] = { 5, 9, 10, 11, 12, 18, 22 };

	int _starting_weapon = 0;
	unsigned int _seed = 0;
	int _skin_override = -1;
	int _starting_room = 0;
	bool _weapon_can_break_doors = false;
	bool _weapon_can_break_lantern = false;
	bool _shuffle_relics = false;
	bool _shuffle_upgrades = false;
	bool _shuffle_enemies = false;
	bool _shuffle_bgm = false;
	bool _rebalance_enemies = false;
	bool _force_ancient_souls = false;
	bool _minibosses_chapter = false;
	bool _need_ap_refresh = false;

	int _min_chapter = 1;
	int _max_chapter = 10;
	int _tickCounter = 0;
	uint64_t _appliedSlotRev = 0;
	size_t _roomTotalChecks = 0;
	size_t _roomClearedChecks = 0;

	int32_t RestPointTag = -1;
	int32_t BlueprintGeneratedClassIndex = -1;
	int32_t FunctionIndex = -1;
	int32_t StaminaRelicIndex = -1;

	bool isProcessingDeathlink = false;
	bool _seenEndingA = false;
	bool _seenEndingB = false;
	bool _seenEndingC = false;
	std::string _lastRoomName;

	std::string _path;

	std::unordered_map<std::string, FTableRowProxy> _replacements;
	std::unordered_map<std::string, int> _apItemRowCache;
	std::unordered_map<std::string, int32_t> _player_start_tags;
	std::unordered_map<std::string, int32_t> _events;
	std::unordered_set<CG::FDataTableRowHandle*> _done;

	CG::UDataTable* ResolveTable(CG::AGameModeZenithBase* gm, GameTableKind kind) const;
	CG::UWorldLoaderSubsystem* GetWorldLoader(CG::UGameInstanceZenithBase* gi) const;
	void ClearReplacements();
	void LoadFromSlotConfig(const ApSlotConfig& cfg);
	void HotReloadSlotData();
	void UpdateDeathlink();

	void ModifySpirits();
	void RefreshAptitudes();
	void ShuffleRelicSlots();
	void ShuffleMusic();
	void ModifySpawnPoints();
	void RemoveBreakable();
	void FindItems(const std::string& type_name);
	FTableRowProxy ItemFound(CG::AActor* actor, CG::FDataTableRowHandle* itemhandle, CG::UClearableComponent* clearable);
	void TransitionFound(CG::AActor* actor, CG::FDataTableRowHandle* handle, CG::FName* PlayerStartTag);
	void FindNames();
	void NewGame();
	void NewMap();
	void ChangeStartingRoom(int room);
	void GameDataReady();
	bool FindTableRow(const std::string& item, FTableRowProxy& result);
	bool PlayerHasItem(const FTableRowProxy& proxy);
	void AddItem(const std::string& item, const std::string& senderName = "");
	void RemoveItem(const std::string& item);
	void AddClearableCheck(const std::string& name, CG::UClearableComponent* comp);
	void UpdateChecks();
	void UpdateItems();
	void QueueTipNotification(const FTableRowProxy& result, const std::string& senderName = "");
	void CreateOutsetRespite();
	void ModifyEnemyTables();
	void FixChapterProgression(CG::UParameterEnemyComponent* parameterEnemyComponent);

	int AddAPItem(const std::string& item);
};
