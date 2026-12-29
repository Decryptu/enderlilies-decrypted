#include "pch.h"
#include "SDK.h"
#include "Randomizer.h"
#include "Overlay.h"
#include "UnrealFunctions.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <sstream>

std::unordered_map<std::string, CG::UClass*> Randomizer::_bp_classes;

namespace
{
	int CharDiff(char c1, char c2)
	{
		if (tolower(static_cast<unsigned char>(c1)) < tolower(static_cast<unsigned char>(c2))) return -1;
		if (tolower(static_cast<unsigned char>(c1)) == tolower(static_cast<unsigned char>(c2))) return 0;
		return 1;
	}

	int StringCompareCI(const std::string& str1, const std::string& str2)
	{
		size_t size = (str1.size() < str2.size()) ? str1.size() : str2.size();
		for (size_t idx = 0; idx < size; ++idx)
		{
			int diff = CharDiff(str1[idx], str2[idx]);
			if (diff != 0)
				return diff;
		}
		if (str2.length() == str1.length()) return 0;
		return (str2.length() > str1.length()) ? 1 : -1;
	}

	bool IsChapterLocked(const CG::TArray<CG::FDataTableData>& data)
	{
		if (data.Num() < 2)
			return false;
		auto chapter1 = reinterpret_cast<CG::FEnemyParameterLevelData*>(data[0].ptr);
		auto chapter2 = reinterpret_cast<CG::FEnemyParameterLevelData*>(data[1].ptr);
		return chapter1->HP == chapter2->HP;
	}

	std::wstring Utf8ToWide(const std::string& utf8)
	{
		if (utf8.empty())
			return L"";
		int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
		if (needed <= 0)
			return std::wstring(utf8.begin(), utf8.end());
		std::wstring out(static_cast<size_t>(needed), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
		return out;
	}
}

Randomizer::Randomizer(const std::string& path)
	: _path(path)
{
	_apClient = std::make_unique<ApClient>(_path);
	_saveManager = std::make_unique<SaveManager>();
	Overlay::Initialize(_apClient.get(), _saveManager.get());
}

Randomizer::~Randomizer()
{
	Overlay::Shutdown();
	ClearReplacements();
	if (_saveManager)
		_saveManager->RestoreVanilla();
	_apClient.reset();
	_saveManager.reset();
}

void Randomizer::ClearReplacements()
{
	for (auto& [key, proxy] : _replacements)
	{
		FTableRowProxy* cur = proxy.progress;
		while (cur != nullptr)
		{
			FTableRowProxy* next = cur->progress;
			delete cur;
			cur = next;
		}
		proxy.progress = nullptr;
	}
	_replacements.clear();
}

CG::UDataTable* Randomizer::ResolveTable(CG::AGameModeZenithBase* gm, GameTableKind kind) const
{
	if (!gm)
		return nullptr;
	switch (kind)
	{
	case GameTableKind::Aptitude:  return gm->ItemAptitudeTable;
	case GameTableKind::Generic:   return gm->ItemGenericTable;
	case GameTableKind::Parameter: return gm->ItemParameterTable;
	case GameTableKind::Passive:   return gm->ItemPassiveTable;
	case GameTableKind::Spirit:    return gm->ItemSpiritTable;
	case GameTableKind::Tip:       return gm->ItemTipTable;
	case GameTableKind::Map:       return gm->GameMapTable;
	default:                       return nullptr;
	}
}

CG::UWorldLoaderSubsystem* Randomizer::GetWorldLoader(CG::UGameInstanceZenithBase* gi) const
{
	if (!gi || !gi->SubSystems)
		return nullptr;
	CG::UClass* loaderClass = CG::UWorldLoaderSubsystem::StaticClass();
	for (int i = 0; i < 48; ++i)
	{
		auto* sub = gi->SubSystems[i];
		if (sub && loaderClass && sub->IsA(loaderClass))
			return static_cast<CG::UWorldLoaderSubsystem*>(sub);
	}
	return static_cast<CG::UWorldLoaderSubsystem*>(gi->SubSystems[0x1F]);
}

void Randomizer::FindNames()
{
	uintptr_t lastFNameAddress = 0;
	int32_t nextFNameComparisonId = -1;
	CG::FNamePool pool = CG::FName::GetGlobalNames();
	BlueprintGeneratedClassIndex = -1;
	FunctionIndex = -1;
	StaminaRelicIndex = -1;
	const char* music = "/Game/FMOD/Events/Music/";
	const char* evt = "EVT_";

	for (CG::FNameEntry* name = pool.GetNext(lastFNameAddress, nextFNameComparisonId);
		name != nullptr && lastFNameAddress != 0;
		name = pool.GetNext(lastFNameAddress, nextFNameComparisonId))
	{
		auto str = name->GetAnsiName();
		if (str == "BlueprintGeneratedClass")
			BlueprintGeneratedClassIndex = nextFNameComparisonId;
		else if (str == "Function")
			FunctionIndex = nextFNameComparisonId;
		else if (str == "RestPoint")
			RestPointTag = nextFNameComparisonId;
		else if (str == "i_passive_stamina_up")
			StaminaRelicIndex = nextFNameComparisonId;
		else if (_shuffle_bgm && !strncmp(str.c_str(), music, strlen(music)) && str.find('.', strlen(music)) != std::string::npos)
			_musics.insert(nextFNameComparisonId);
		else if (!strncmp(str.c_str(), evt, strlen(evt)))
			_events[str] = nextFNameComparisonId;
	}

	for (auto& [tag, idx] : _player_start_tags)
	{
		if (idx == -1)
		{
			std::wstring wtag(tag.begin(), tag.end());
			Unreal::FName::ConstructorInternal(wtag.c_str(), Unreal::EFindName::FNAME_Add);
		}
	}
}

const CG::FGuid MainLevel = { 1674253860, 1178503981, -1366124878, -652381037 };
bool Randomizer::IsReady()
{
	CG::UWorld* world = World();
	if (world == nullptr)
		return false;
	if (world->AuthorityGameMode == nullptr ||
		world->PersistentLevel == nullptr ||
		world->PersistentLevel->LevelBuildDataId != MainLevel)
	{
		_new_game = true;
		return false;
	}
	auto* gi = static_cast<CG::UGameInstanceZenithBase*>(world->OwningGameInstance);
	auto* gm = static_cast<CG::AGameModeZenithBase*>(world->AuthorityGameMode);
	if (gi == nullptr || gi->LocalPlayers.Num() < 1 || gi->LocalPlayers[0]->PlayerController == nullptr)
	{
		_new_game = true;
		return false;
	}
	if (_new_game)
		this->NewGame();
	if (!gm->bGameDataReady)
	{
		_new_data = true;
		return false;
	}
	auto* loader = GetWorldLoader(gi);
	if (loader == nullptr || loader->bProcessingLoad)
	{
		_new_map = true;
		return false;
	}
	if (_new_data)
		this->GameDataReady();
	if (_new_map)
		this->NewMap();
	return true;
}

void Randomizer::OnInteract(CG::UObject* obj, CG::ABP_Interactable_Item_C_OnInteract_Params* params)
{
	(void)obj;
	(void)params;
}

void Randomizer::EquipSpirit(CG::USummonerComponent_OnEquipSpirit_Params* params)
{
	if (!params || !World() || !World()->AuthorityGameMode)
		return;

	if (_starting_weapon < 5)
	{
		_weapon_can_break_doors = true;
		_weapon_can_break_lantern = true;
		return;
	}
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	if (!gm->ItemSpiritTable || !gm->ItemSpiritTable->Data.IsValidIndex(_starting_weapon))
		return;

	CG::FName spiritID = gm->ItemSpiritTable->Data[_starting_weapon].Name;

	if (!_weapon_can_break_doors)
	{
		_weapon_can_break_doors = true;
		for (int i : weapons_special_doors)
		{
			if (gm->ItemSpiritTable->Data.IsValidIndex(i) &&
				params->SpiritData.SpiritID == gm->ItemSpiritTable->Data[i].Name)
			{
				_weapon_can_break_doors = false;
				break;
			}
		}
	}
	if (!_weapon_can_break_lantern)
	{
		_weapon_can_break_lantern = true;
		for (int i : weapons_special_lanterns)
		{
			if (gm->ItemSpiritTable->Data.IsValidIndex(i) &&
				params->SpiritData.SpiritID == gm->ItemSpiritTable->Data[i].Name)
			{
				_weapon_can_break_lantern = false;
				break;
			}
		}
	}
	if (params->SpiritData.SpiritID != spiritID || !params->SpiritData.CommandSettingsData)
		return;

	auto command_class = params->SpiritData.CommandSettingsData->CommandSettings.CommandActionType;
	auto count = CG::UObject::GetGlobalObjects().Num();
	for (int i = count; i > 0; --i)
	{
		auto object = CG::UObject::GetGlobalObjects().GetByIndex(i - 1);
		if (object == nullptr || object->Class != command_class)
			continue;
		if (object->IsA(CG::UCommandActionSummon::StaticClass()))
		{
			auto cas = static_cast<CG::UCommandActionSummon*>(object);
			cas->SettingsSummonCastLimit.CastLimitType = CG::Zenith_ECommandSummonLimitType::ECommandSummonLimitType__None;
		}
		else if (object->IsA(CG::UCommandActionComboSummon::StaticClass()))
		{
			auto cas = static_cast<CG::UCommandActionComboSummon*>(object);
			cas->SettingsSummonCastLimit.CastLimitType = CG::Zenith_ECommandSummonLimitType::ECommandSummonLimitType__None;
		}
		return;
	}
}

void Randomizer::ChangeStartingRoom(int room)
{
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	CG::UDataTable* table = gm->GameMapTable;
	if (!table || !table->Data.IsValidIndex(room))
		return;

	CG::FDataTableRowHandle handle;
	handle.DataTable = table;
	handle.RowName = table->Data[room].Name;
	auto pc = static_cast<CG::AZenithPlayerController*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
	pc->DefaultGameMap = handle;
	pc->DefaultPlayerStartTag = CG::FName(RestPointTag);
}

void Randomizer::LoadFromSlotConfig(const ApSlotConfig& cfg)
{
	ClearReplacements();
	_player_start_tags.clear();

	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	_seed = cfg.seed;
	_starting_room = cfg.startingRoom;
	_min_chapter = cfg.minChapter;
	_max_chapter = cfg.maxChapter;
	_shuffle_relics = cfg.shuffleSlots;
	_shuffle_enemies = cfg.shuffleEnemies;
	_minibosses_chapter = cfg.minibossesChapter;
	_shuffle_upgrades = cfg.shuffleUpgrades;
	_force_ancient_souls = cfg.forceAncientSouls;
	_shuffle_bgm = cfg.shuffleBgm;
	_rebalance_enemies = cfg.balanceEnemies;
	if (cfg.ngPlus && gm)
		gm->NewGamePlusGeneration = 1;

	for (const auto& [location, rawItem] : cfg.placements)
	{
		std::string item = rawItem;
		FTableRowProxy result;
		for (size_t index = item.rfind(','); index != std::string::npos; index = item.rfind(','))
		{
			auto* progress = new FTableRowProxy();
			std::string token = item.substr(index + 1);
			item = item.substr(0, index);
			if (FindTableRow(token, *progress))
			{
				progress->progress = result.progress;
				result.progress = progress;
			}
			else
			{
				delete progress;
			}
		}
		if (FindTableRow(item, result))
			_replacements[location] = result;
	}
}

void Randomizer::NewGame()
{
	_new_game = false;

	if (_apClient && !_apClient->HasSlotData())
	{
		// Fallback to solo file if player enters game without connecting first
		_apClient->StartSoloFromFile();
	}

	if (_apClient && _apClient->HasSlotData())
	{
		_appliedSlotRev = _apClient->GetSlotDataRevision();
		ApSlotConfig cfg = _apClient->GetSlotConfigSnapshot();
		if (_saveManager && !cfg.seedStr.empty())
		{
			_saveManager->ActivateProfile(_apClient->slotName, cfg.seedStr);
		}
		LoadFromSlotConfig(cfg);
	}

	ModifySpirits();
	FindNames();

	if (_starting_room > 0)
		ChangeStartingRoom(_starting_room);
	if (_shuffle_bgm)
		ShuffleMusic();
	if (_shuffle_relics)
		ShuffleRelicSlots();

	_completedChecks.clear();
	_receivedItems.clear();
	_lastRoomName.clear();

	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	_seenEndingA = gm->DidReachGameEnding(CG::Zenith_EGameEndingType::EGameEndingType__EndingA, false);
	_seenEndingB = gm->DidReachGameEnding(CG::Zenith_EGameEndingType::EGameEndingType__EndingB, false);
	_seenEndingC = gm->DidReachGameEnding(CG::Zenith_EGameEndingType::EGameEndingType__EndingC, false);

	_completedChecks.insert("starting_weapon");
	if (_apClient)
		_apClient->SendLocationCheck("starting_weapon");

	auto intent = static_cast<CG::UGameInstanceZenith_C*>(World()->OwningGameInstance)->GetLaunchGameIntent();
	if (intent == CG::Zenith_ELaunchGameIntent::ELaunchGameIntent__NewGame)
		_need_ap_refresh = true;
}

void Randomizer::GameDataReady()
{
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	_new_data = false;
	RefreshAptitudes();

	gm->MaxDifficultyLevel = _max_chapter;
	if (gm->DifficultyLevel > _max_chapter)
		gm->SetDifficultyLevel(_max_chapter);
	else if (gm->DifficultyLevel < _min_chapter)
		gm->SetDifficultyLevel(_min_chapter);

	if (gm->GameMapTable && gm->GameMapTable->Data.Num() > 0)
	{
		auto spawn_point = gm->GameMapTable->GetValue<CG::FGameMapData>(0);
		if (spawn_point)
			spawn_point->bContainsRestPoint = true;
	}
}

void Randomizer::CreateOutsetRespite()
{
	auto* pc = static_cast<CG::AZenithPlayerController*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	auto* gi = static_cast<CG::UGameInstanceZenithBase*>(World()->OwningGameInstance);
	auto* loader = GetWorldLoader(gi);
	if (!pc || !gm || !gm->GameMapTable || !loader)
		return;

	if (loader->CurrentGameMapID == gm->GameMapTable->GetName(0))
	{
		auto new_class = World()->LoadObject<CG::UClass>(nullptr, L"Blueprint'/Game/_Zenith/Gameplay/Interactables/BP_Interactable_RestingPoint.BP_Interactable_RestingPoint_C'");
		if (!new_class)
			return;

		auto* statics = reinterpret_cast<CG::UGameplayStatics*>(CG::UGameplayStatics::StaticClass());
		CG::TArray<CG::AActor*> out;
		statics->STATIC_GetAllActorsOfClass(World(), CG::APlayerStart::StaticClass(), &out);
		if (out.Num() == 0)
			return;
		auto* target = static_cast<CG::APlayerStart*>(out[0]);
		for (int i = 0; i < out.Num(); ++i)
		{
			if (out[i]->Name.GetName() == "PlayerStart2")
				target = static_cast<CG::APlayerStart*>(out[i]);
		}
		auto translate = target->GetTransform().Translation;
		translate.Z -= 100;
		auto* a = static_cast<CG::ABP_Interactable_RestingPoint_C*>(World()->SpawnActor(new_class, target, &translate, nullptr));
		if (a)
		{
			a->PlayerStart = target;
			CG::FHitResult result;
			a->PlayerStartLocation->K2_AddLocalOffset(CG::FVector(0, 0, -100), false, &result, false);
			a->SpiritLocation_2->K2_AddLocalOffset(CG::FVector(-10, 0, -100), false, &result, false);
			a->SpiritLocation_3->K2_AddLocalOffset(CG::FVector(-10, 0, -100), false, &result, false);
			a->SpiritLocation_4->K2_AddLocalOffset(CG::FVector(-10, 0, -100), false, &result, false);
		}
	}
}

void Randomizer::NewMap()
{
	_new_map = false;
	_done.clear();
	_bp_classes.clear();
	_mapChecks.clear();
	_roomTotalChecks = 0;
	_roomClearedChecks = 0;
	CG::UObject::ClearFunctions();

	for (int i = 0; i < CG::UObject::GetGlobalObjects().Num(); ++i)
	{
		auto object = CG::UObject::GetGlobalObjects().GetByIndex(i);
		if (object == nullptr || object->Name.ComparisonIndex == 0 || object->Class == nullptr || object->Class->SuperField == nullptr)
			continue;
		if (object->Class->Name.ComparisonIndex == BlueprintGeneratedClassIndex)
		{
			_bp_classes[object->Name.GetAnsiName()] = static_cast<CG::UClass*>(object);
		}
		else if (object->Class->Name.ComparisonIndex == FunctionIndex && object->Outer != nullptr)
		{
			CG::FNameEntry* entry = CG::FName::GetGlobalNames()[object->Outer->Name.ComparisonIndex];
			if (entry && entry->AnsiName[0] == 'B' && entry->AnsiName[1] == 'P')
				CG::UObject::CacheFunction(object->Outer->Name.GetAnsiName() + "." + object->Name.GetAnsiName(), static_cast<CG::UFunction*>(object));
		}
	}

	auto* pc = static_cast<CG::AZenithPlayerController*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
	if (_skin_override >= 0 && pc && pc->ParameterPlayerComponent != nullptr)
		pc->ParameterPlayerComponent->SetSkinLevelOverride(_skin_override, true);

	// Safely unlock fast travel (EVT_ev02) without clobbering PlayedEvents[0]
	if (pc && _events.count("EVT_ev02"))
	{
		int32_t evtIdx = _events["EVT_ev02"];
		bool hasFastTravel = false;
		for (int i = 0; i < pc->PlayedEvents.Num(); ++i)
		{
			if (pc->PlayedEvents[i].ComparisonIndex == evtIdx)
			{
				hasFastTravel = true;
				break;
			}
		}
		if (!hasFastTravel)
			pc->PlayedEvents.Add(CG::FName(evtIdx));
	}

	// Track room transition for Overlay / Entrance Randomizer log
	auto* gi = static_cast<CG::UGameInstanceZenithBase*>(World()->OwningGameInstance);
	auto* loader = GetWorldLoader(gi);
	if (loader)
	{
		std::string curRoom = loader->CurrentGameMapID.GetName();
		if (!curRoom.empty() && !_lastRoomName.empty() && curRoom != _lastRoomName)
			Overlay::RecordTransition(_lastRoomName, curRoom);
		_lastRoomName = curRoom;
	}

	ModifyEnemyTables();
	ModifySpawnPoints();
	CreateOutsetRespite();
	RemoveBreakable();

	// Immediate actor scan on room entry
	FindItems("BP_Character_Boss_Base_C");
	FindItems("BP_Interactable_Item_C");
	FindItems("BP_Interactable_Treasure_C");
	FindItems("BP_WorldTravelVolume_C");
	FindItems("BP_Interactable_WorldTravel_C");
}

void Randomizer::RemoveBreakable()
{
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	auto* statics = reinterpret_cast<CG::UGameplayStatics*>(CG::UGameplayStatics::StaticClass());

	if (!_weapon_can_break_doors)
	{
		CG::UClass* type = _bp_classes["BP_Breakable_Base_C"];
		if (type != nullptr)
		{
			CG::TArray<CG::AActor*> out;
			statics->STATIC_GetAllActorsOfClass(World(), type, &out);
			for (int i = 0; i < out.Num(); ++i)
			{
				auto* door = static_cast<CG::ABP_Breakable_Base_C*>(out[i]);
				if (door->bMarkClearedOnDeath && door->Class->SuperField->Name == type->Name.ComparisonIndex)
					door->OnBreak();
				else if (door->HPComponent)
					door->HPComponent->DoDamage(nullptr, 1000, false, false);
			}
		}
	}

	if (!_weapon_can_break_lantern)
	{
		CG::UClass* type = _bp_classes["BP_SwitchHitbox_Door_C"];
		if (type != nullptr)
		{
			CG::TArray<CG::AActor*> out;
			statics->STATIC_GetAllActorsOfClass(World(), type, &out);
			for (int i = 0; i < out.Num(); ++i)
			{
				auto* door = static_cast<CG::ABP_SwitchHitbox_Door_C*>(out[i]);
				if (!door->IsActivated && door->Door != nullptr && !door->Door->IsOpen && door->Clearable)
					door->Clearable->MarkCleared();
			}
		}
	}

	if (_starting_room == 68)
	{
		auto* gi = static_cast<CG::UGameInstanceZenithBase*>(World()->OwningGameInstance);
		auto* loader = GetWorldLoader(gi);
		if (!loader || !gm->GameMapTable || loader->CurrentGameMapID != gm->GameMapTable->GetName(68))
			return;
		CG::UClass* type = _bp_classes["BP_Interactable_Base_C"];
		if (type != nullptr)
		{
			CG::TArray<CG::AActor*> out;
			statics->STATIC_GetAllActorsOfClass(World(), type, &out);
			for (int i = 0; i < out.Num(); ++i)
			{
				auto* door = static_cast<CG::ABP_Interactable_Base_C*>(out[i]);
				if (door->ClearableComponent && !door->ClearableComponent->bCleared &&
					door->Name.GetName() == "BP_Interactable_Switch_Door_Unique3")
				{
					door->ClearableComponent->MarkCleared();
				}
			}
		}
	}
}

void Randomizer::ModifyEnemyTables()
{
	if (!_rebalance_enemies)
		return;
	auto parameters = CG::UObject::FindObjects<CG::UParameterEnemyComponent>();
	for (auto* parameter : parameters)
		FixChapterProgression(parameter);
}

void Randomizer::FixChapterProgression(CG::UParameterEnemyComponent* parameterEnemyComponent)
{
	if (!parameterEnemyComponent || !parameterEnemyComponent->LevelTable ||
		!IsChapterLocked(parameterEnemyComponent->LevelTable->Data))
		return;

	const CG::TArray<CG::FDataTableData>& data = parameterEnemyComponent->LevelTable->Data;
	int maxChapter = (data.Num() > 9) ? 9 : (data.Num() - 1);
	for (int i = 0; i < maxChapter; ++i)
	{
		auto* chapter = reinterpret_cast<CG::FEnemyParameterLevelData*>(data[i].ptr);
		auto* next = reinterpret_cast<CG::FEnemyParameterLevelData*>(data[i + 1].ptr);
		if (next->HP != chapter->HP)
		{
			maxChapter = i;
			break;
		}
	}
	auto* maxChapterData = reinterpret_cast<CG::FEnemyParameterLevelData*>(data[maxChapter].ptr);
	for (int i = 0; i < maxChapter; ++i)
	{
		auto* chapter = reinterpret_cast<CG::FEnemyParameterLevelData*>(data[i].ptr);
		chapter->HP = static_cast<int>((maxChapterData->HP / (maxChapter + 1.0)) *
			pow(maxChapterData->HP / (maxChapterData->HP / (maxChapter + 1.0)), i / static_cast<double>(maxChapter)));
		chapter->Attack = static_cast<int>(lerp(0, maxChapterData->Attack, (i + 1.0) / (maxChapter + 1.0)));
		chapter->DropExperience = static_cast<int>(lerp(0, maxChapterData->DropExperience, (i + 1.0) / (maxChapter + 1.0)));
	}
}

void Randomizer::ModifySpawnPoints()
{
	auto* statics = reinterpret_cast<CG::UGameplayStatics*>(CG::UGameplayStatics::StaticClass());
	if (_shuffle_bgm && !_musics.empty())
	{
		auto* gi = static_cast<CG::UGameInstanceZenithBase*>(World()->OwningGameInstance);
		auto* loader = GetWorldLoader(gi);
		if (loader && _bp_classes["BP_EnemySpawnPoint_Boss_C"])
		{
			CG::TArray<CG::AActor*> out;
			statics->STATIC_GetAllActorsOfClass(World(), _bp_classes["BP_EnemySpawnPoint_Boss_C"], &out);
			for (int i = 0; i < out.Num(); ++i)
			{
				auto* spawn1 = static_cast<CG::ABP_EnemySpawnPoint_Boss_C*>(out[i]);
				spawn1->BGMEvent = static_cast<CG::UFMODEvent*>(loader->CurrentGameMapData.BGMEvent.WeakPtr.Get());
			}
		}
	}
	if (!_shuffle_enemies && !_minibosses_chapter)
		return;
	if (!_bp_classes["BP_EnemySpawnPoint_C"])
		return;

	CG::TArray<CG::AActor*> out;
	statics->STATIC_GetAllActorsOfClass(World(), _bp_classes["BP_EnemySpawnPoint_C"], &out);
	int count = out.Num();
	if (count <= 0)
		return;

	std::vector<int> shuffled;
	for (int i = 0; i < count; ++i)
	{
		auto* spawn1 = static_cast<CG::ABP_EnemySpawnPoint_C*>(out[i]);
		if (spawn1->bHOOK_ConsiderAsBossSpawn)
		{
			if (_minibosses_chapter)
			{
				spawn1->bAddDifficultyLevelOnClear = true;
				spawn1->LockDifficultyLevelOfAreasOnClear.Empty();
			}
			continue;
		}
		shuffled.push_back(i);
	}
	if (_shuffle_enemies && shuffled.size() > 1)
	{
		srand(_seed + count);
		for (size_t i = shuffled.size(); i > 1;)
		{
			size_t k = static_cast<size_t>(rand()) % i;
			--i;
			auto* spawn1 = static_cast<CG::ABP_EnemySpawnPoint_C*>(out[shuffled[i]]);
			auto* spawn2 = static_cast<CG::ABP_EnemySpawnPoint_C*>(out[shuffled[k]]);
			spawn1->bShouldActivateByDefault = true;
			if (spawn1->CharacterToSpawn)
			{
				auto* a = static_cast<CG::ABP_Character_Enemy_Base_C*>(spawn1->CharacterToSpawn->CreateDefaultObject());
				if (a) a->KillOnSwim = false;
			}
			constexpr size_t from = 0x0268;
			constexpr size_t len = 0x03D9 - 0x0268;
			byte buf[len];
			memcpy(buf, reinterpret_cast<char*>(spawn1) + from, len);
			memcpy(reinterpret_cast<char*>(spawn1) + from, reinterpret_cast<char*>(spawn2) + from, len);
			memcpy(reinterpret_cast<char*>(spawn2) + from, buf, len);
		}
	}
}

void Randomizer::HotReloadSlotData()
{
	if (!_apClient || !_apClient->HasSlotData())
		return;

	uint64_t rev = _apClient->GetSlotDataRevision();
	if (rev == _appliedSlotRev)
		return;

	_appliedSlotRev = rev;
	ApSlotConfig cfg = _apClient->GetSlotConfigSnapshot();
	if (_saveManager && !cfg.seedStr.empty())
		_saveManager->ActivateProfile(_apClient->slotName, cfg.seedStr);

	LoadFromSlotConfig(cfg);
	ModifySpirits();
	FindNames();

	if (_starting_room > 0)
		ChangeStartingRoom(_starting_room);
	if (_shuffle_bgm)
		ShuffleMusic();
	if (_shuffle_relics)
		ShuffleRelicSlots();

	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	if (gm)
	{
		gm->MaxDifficultyLevel = _max_chapter;
		if (gm->DifficultyLevel > _max_chapter)
			gm->SetDifficultyLevel(_max_chapter);
		else if (gm->DifficultyLevel < _min_chapter)
			gm->SetDifficultyLevel(_min_chapter);
	}

	// Re-apply replacements to actors in the currently loaded room
	_done.clear();
	_receivedItems.clear();
	FindItems("BP_Character_Boss_Base_C");
	FindItems("BP_Interactable_Item_C");
	FindItems("BP_Interactable_Treasure_C");
	FindItems("BP_WorldTravelVolume_C");
	FindItems("BP_Interactable_WorldTravel_C");
}

void Randomizer::Update()
{
	++_tickCounter;

	// Throttle actor discovery to every 10 ticks (room entry already runs an immediate pass)
	if ((_tickCounter % 10) == 0)
	{
		if (_apClient && _apClient->HasSlotData() && _apClient->GetSlotDataRevision() != _appliedSlotRev)
			HotReloadSlotData();

		FindItems("BP_Character_Boss_Base_C");
		FindItems("BP_Interactable_Item_C");
		FindItems("BP_Interactable_Treasure_C");
		FindItems("BP_WorldTravelVolume_C");
		FindItems("BP_Interactable_WorldTravel_C");

		UpdateItems();
		UpdateDeathlink();
	}

	UpdateChecks();

	// Custom Heavy Boulder relic effect (using cached FName index)
	if (StaminaRelicIndex > 0)
	{
		auto* pc = static_cast<CG::AZenithPlayerController*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
		if (pc && pc->ZenithCharacter && pc->ZenithCharacter->CharacterMovement && pc->PassiveEquipComponent)
		{
			if (pc->ZenithCharacter->CharacterMovement->Buoyancy > 0.5f &&
				pc->PassiveEquipComponent->IsPassiveEquipped(CG::FName(StaminaRelicIndex)))
			{
				pc->ZenithCharacter->CharacterMovement->Buoyancy = 0.3f;
			}
		}
	}
}

void Randomizer::FindItems(const std::string& type_name)
{
	CG::UClass* type = _bp_classes[type_name];
	if (type == nullptr)
		return;
	if (type->Name.ComparisonIndex <= 0)
	{
		_new_map = true;
		return;
	}
	auto* statics = reinterpret_cast<CG::UGameplayStatics*>(CG::UGameplayStatics::StaticClass());
	CG::TArray<CG::AActor*> out;
	statics->STATIC_GetAllActorsOfClass(World(), type, &out);
	for (int i = 0; i < out.Num(); ++i)
	{
		if (type_name == "BP_Character_Boss_Base_C")
		{
			auto* boss = static_cast<CG::ABP_Character_Boss_Base_C*>(out[i]);
			auto* spawn = static_cast<CG::ABP_EnemySpawnPoint_Boss_C*>(boss->SourceSpawnPoint);
			if (spawn)
				ItemFound(out[i], &boss->Item, spawn->ClearableComponent);
		}
		else if (type_name == "BP_Interactable_Item_C")
		{
			auto* item = static_cast<CG::ABP_Interactable_Item_C*>(out[i]);
			ItemFound(out[i], &item->Item, item->ClearableComponent);
		}
		else if (type_name == "BP_Interactable_Treasure_C")
		{
			auto* item = static_cast<CG::ABP_Interactable_Treasure_C*>(out[i]);
			ItemFound(out[i], &item->UniqueItem, item->ClearableComponent);
		}
		else if (type_name == "BP_WorldTravelVolume_C")
		{
			auto* vol = static_cast<CG::ABP_WorldTravelVolume_C*>(out[i]);
			TransitionFound(out[i], &vol->GameMapToLoad, &vol->PlayerStartTag);
		}
		else if (type_name == "BP_Interactable_WorldTravel_C")
		{
			auto* vol = static_cast<CG::ABP_Interactable_WorldTravel_C*>(out[i]);
			TransitionFound(out[i], &vol->GameMapToLoad, &vol->PlayerStartTag);
		}
	}
}

void Randomizer::TransitionFound(CG::AActor* actor, CG::FDataTableRowHandle* handle, CG::FName* PlayerStartTag)
{
	if (!handle || !PlayerStartTag || _done.count(handle))
		return;

	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	auto map = actor->Outer->Outer->GetName();
	auto name = actor->GetName();
	if (name.find("_C") != std::string::npos)
	{
		name = actor->Class->GetName();
		if (name.length() >= 2)
			name.erase(name.length() - 2, 2);
	}
	name = map + "." + name;

	auto entry = _replacements.find(name);
	if (entry != _replacements.end())
	{
		FTableRowProxy replacement = entry->second;
		CG::UDataTable* table = ResolveTable(gm, replacement.tableKind);
		if (table && table->Data.IsValidIndex(replacement.entry))
		{
			handle->DataTable = table;
			handle->RowName = table->Data[replacement.entry].Name;
			std::wstring wtag(replacement.tag.begin(), replacement.tag.end());
			CG::FName tagName = Unreal::FName::ConstructorInternal(wtag.c_str(), Unreal::EFindName::FNAME_Add);
			PlayerStartTag->ComparisonIndex = tagName.ComparisonIndex;
			PlayerStartTag->Number = tagName.Number;
		}
		if (replacement.progress == nullptr)
			_done.insert(handle);
	}
	else
	{
		_done.insert(handle);
	}
}

FTableRowProxy Randomizer::ItemFound(CG::AActor* actor, CG::FDataTableRowHandle* itemhandle, CG::UClearableComponent* clearable)
{
	FTableRowProxy replacement;
	if (!itemhandle || _done.count(itemhandle))
		return replacement;

	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	auto map = actor->Outer->Outer->GetName();
	auto name = actor->GetName();
	if (name.find("_C") != std::string::npos)
	{
		name = actor->Class->GetName();
		if (name.length() >= 2)
			name.erase(name.length() - 2, 2);
	}
	name = map + "." + name;

	auto entry = _replacements.find(name);
	if (entry != _replacements.end())
	{
		replacement = entry->second;
		while (replacement.progress != nullptr)
		{
			if (PlayerHasItem(replacement))
				replacement = *replacement.progress;
			else
				break;
		}
		if (replacement.tableKind != GameTableKind::None)
		{
			CG::UDataTable* table = ResolveTable(gm, replacement.tableKind);
			if (table && table->Data.IsValidIndex(replacement.entry))
			{
				itemhandle->DataTable = table;
				itemhandle->RowName = table->Data[replacement.entry].Name;
			}
		}
		else
		{
			itemhandle->RowName.ComparisonIndex = 0;
			itemhandle->RowName.Number = 0;
		}
		if (replacement.progress == nullptr)
			_done.insert(itemhandle);
	}
	else
	{
		_done.insert(itemhandle);
	}

	AddClearableCheck(name, clearable);
	return replacement;
}

bool Randomizer::PlayerHasItem(const FTableRowProxy& proxy)
{
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	auto* pc = static_cast<CG::AZenithPlayerController*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
	if (!gm || !pc || !pc->InventoryComponent)
		return false;

	CG::UDataTable* table = ResolveTable(gm, proxy.tableKind);
	if (!table || !table->Data.IsValidIndex(proxy.entry))
		return false;

	CG::FDataTableRowHandle handle;
	handle.DataTable = table;
	handle.RowName = table->Data[proxy.entry].Name;

	switch (proxy.tableKind)
	{
	case GameTableKind::Aptitude:  return pc->InventoryComponent->ItemAptitudeInventory->HasItem(handle);
	case GameTableKind::Generic:   return pc->InventoryComponent->ItemGenericInventory->HasItem(handle);
	case GameTableKind::Parameter: return pc->InventoryComponent->ItemParameterInventory->HasItem(handle);
	case GameTableKind::Passive:   return pc->InventoryComponent->ItemPassiveInventory->HasItem(handle);
	case GameTableKind::Spirit:    return pc->InventoryComponent->ItemSpiritInventory->HasItem(handle);
	case GameTableKind::Tip:       return pc->InventoryComponent->ItemTipInventory->HasItem(handle);
	default:                       return false;
	}
}

void Randomizer::ShuffleRelicSlots()
{
	srand(_seed);
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	CG::UDataTable* table = gm->ItemPassiveTable;
	if (!table)
		return;
	for (int i = table->Data.Num(); i > 1;)
	{
		int k = rand() % i;
		--i;
		int count = reinterpret_cast<CG::FItemPassiveData*>(table->Data[k].ptr)->SlotCount;
		reinterpret_cast<CG::FItemPassiveData*>(table->Data[k].ptr)->SlotCount =
			reinterpret_cast<CG::FItemPassiveData*>(table->Data[i].ptr)->SlotCount;
		reinterpret_cast<CG::FItemPassiveData*>(table->Data[i].ptr)->SlotCount = count;
	}
}

void Randomizer::ShuffleMusic()
{
	if (_musics.empty())
		return;
	srand(_seed);
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	CG::UDataTable* table = gm->GameMapTable;
	if (!table)
		return;

	std::unordered_set<int> room_bgm;
	for (int i = table->Data.Num(); i > 0;)
	{
		--i;
		auto* map = reinterpret_cast<CG::FGameMapData*>(table->Data[i].ptr);
		if (map->BGMEvent.ObjectID.AssetPathName.ComparisonIndex != 0)
			room_bgm.insert(map->BGMEvent.ObjectID.AssetPathName.ComparisonIndex);
	}
	std::vector<int> musics(_musics.begin(), _musics.end());
	for (auto e : room_bgm)
		musics.push_back(e);
	if (musics.empty())
		return;
	for (int i = table->Data.Num(); i > 0;)
	{
		--i;
		auto* map = reinterpret_cast<CG::FGameMapData*>(table->Data[i].ptr);
		map->BGMEvent.ObjectID.AssetPathName = CG::FName(musics[rand() % musics.size()]);
	}
}

void Randomizer::OnDie()
{
	if (isProcessingDeathlink)
	{
		isProcessingDeathlink = false;
		return;
	}
	if (_apClient)
		_apClient->SendDeathLink();
}

void Randomizer::UpdateDeathlink()
{
	if (!_apClient)
		return;

	std::string src, cause;
	auto* pc = static_cast<CG::AZenithPlayerController*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
	if (!pc || !pc->ZenithCharacter || !pc->ZenithCharacter->DeathComponent)
		return;
	// Do not kill during cutscenes, boss transitions, or locked input
	if (pc->bInEvent || pc->LockInputCount > 0 || pc->LockPauseCount > 0)
		return;

	if (_apClient->ConsumePendingDeathLink(src, cause))
	{
		isProcessingDeathlink = true;
		pc->ZenithCharacter->DeathComponent->ForceDeath();
	}
}

void Randomizer::QueueTipNotification(const FTableRowProxy& result, const std::string& senderName)
{
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	auto* pc = static_cast<CG::APC_Base_C*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
	CG::UDataTable* datatable = ResolveTable(gm, result.tableKind);
	if (!pc || !pc->PlayerUI || !pc->PlayerUI->WBP_TipNotification || !datatable)
		return;

	auto* data = datatable->GetValue<CG::FBaseItemData>(result.entry);
	if (!data)
		return;

	CG::FString str = CG::UKismetTextLibrary::STATIC_Conv_TextToString(data->Name);
	std::wstring wstr = str.ToWString();
	if (!senderName.empty() && senderName != "Server")
	{
		std::wstring wsender = Utf8ToWide(senderName);
		wstr += L" received from " + wsender;
	}
	else
	{
		wstr += L" received from Archipelago";
	}

	CG::FText text = pc->PlayerUI->WBP_TipNotification->TipText->Text;
	text.SetFromString(CG::FString(wstr.c_str()));
	pc->PlayerUI->WBP_TipNotification->LaunchNewTipAnim();
	pc->PlayerUI->WBP_TipNotification->TipText->SetText(text);
}

int Randomizer::AddAPItem(const std::string& item)
{
	auto cached = _apItemRowCache.find(item);
	if (cached != _apItemRowCache.end())
		return cached->second;

	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	CG::UDataTable* table = gm->ItemTipTable;
	auto* tip = table->GetValue<CG::FItemTipData>(0);
	CG::FItemTipData new_tip;
	memcpy(&new_tip, tip, sizeof(CG::FItemTipData));

	CG::FName name;
	name.ComparisonIndex = table->Name.ComparisonIndex;
	name.Number = table->Data.Num();
	auto* switch_set = gm->ItemAptitudeTable->GetValue<CG::FItemAptitudeData>(13);

	size_t first = item.find('|', 3);
	size_t second = (first != std::string::npos) ? item.find('|', first + 1) : std::string::npos;
	std::string player = (first != std::string::npos) ? item.substr(3, first - 3) : "Player";
	std::string game = (second != std::string::npos) ? item.substr(first + 1, second - first - 1) : "Archipelago";
	std::string obj = (second != std::string::npos) ? item.substr(second + 1) : item;

	std::wstring wgame = Utf8ToWide(game);
	std::wstring wplayer = Utf8ToWide(player);
	std::wstring wobj = Utf8ToWide(obj);

	new_tip.ItemType = CG::Zenith_EItemType::EItemType__EItemType_MAX;
	if (switch_set)
		memcpy(new_tip.Icon, switch_set->Icon, 0x28);

	new_tip.Name = wobj.c_str();
	new_tip.ShortExplanation = L"Archipelago Item";
	std::wstring desc = L"This item belongs to " + wplayer + L" in " + wgame + L".";
	new_tip.Description = desc.c_str();
	new_tip.AddToInventory = false;

	table->AddRow(name, new_tip);
	_apItemRowCache[item] = name.Number;
	return name.Number;
}

bool Randomizer::FindTableRow(const std::string& item, FTableRowProxy& result)
{
	struct TableSpec
	{
		const char* prefix;
		GameTableKind kind;
	};
	static constexpr TableSpec kSpecs[] = {
		{ "Aptitude",  GameTableKind::Aptitude  },
		{ "Generic",   GameTableKind::Generic   },
		{ "Parameter", GameTableKind::Parameter },
		{ "Passive",   GameTableKind::Passive   },
		{ "Spirit",    GameTableKind::Spirit    },
		{ "Tip",       GameTableKind::Tip       },
		{ "Map",       GameTableKind::Map       },
	};

	if (item.starts_with("AP."))
	{
		result.tableKind = GameTableKind::Tip;
		result.entry = AddAPItem(item);
		return true;
	}

	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	for (const auto& spec : kSpecs)
	{
		size_t plen = strlen(spec.prefix);
		if (item.compare(0, plen, spec.prefix) == 0 && item.size() > plen && item[plen] == '.')
		{
			std::string entry = item.substr(plen + 1);
			size_t sep = entry.find('.');
			if (sep != std::string::npos)
			{
				result.tag = entry.substr(sep + 1);
				entry = entry.substr(0, sep);
			}
			CG::UDataTable* table = ResolveTable(gm, spec.kind);
			if (!table)
				return false;
			for (int j = 0; j < table->Data.Num(); ++j)
			{
				std::string row = table->Data[j].Name.GetName();
				if (StringCompareCI(row, entry) == 0)
				{
					result.tableKind = spec.kind;
					result.entry = j;
					if (spec.kind == GameTableKind::Map)
						_player_start_tags[result.tag] = -1;
					return true;
				}
			}
		}
	}
	return false;
}

static void ModifyRelics(const CG::UWorld* world)
{
	auto* gm = static_cast<CG::AGameModeZenithBase*>(world->AuthorityGameMode);
	CG::UDataTable* passiveTable = gm->ItemPassiveTable;
	if (!passiveTable)
		return;

	std::vector<std::pair<std::wstring, int>> relics = {
		{ L"Unused Royal Aegis Crest", 2 },
		{ L"Unused Giant's Ring", 8 },
		{ L"Unused Ancient Dragon Claw", 10 },
		{ L"Unused Aura's Ring", 18 },
		{ L"Unused Calivia's Ring", 21 },
		{ L"Heavy Boulder", 33 },
	};

	std::map<int, int> replace_icons = { {2, 1}, {8, 7}, {18, 17}, {21, 20}, {33, 3} };
	for (const auto& relic : relics)
	{
		if (!passiveTable->Data.IsValidIndex(relic.second))
			continue;
		auto* to = passiveTable->GetValue<CG::FBaseItemData>(relic.second);
		to->Name = relic.first.c_str();
		if (replace_icons.count(relic.second) && passiveTable->Data.IsValidIndex(replace_icons[relic.second]))
		{
			auto* from = passiveTable->GetValue<CG::FBaseItemData>(replace_icons[relic.second]);
			memcpy(to->Icon, from->Icon, 0x28);
		}
	}
	if (passiveTable->Data.IsValidIndex(33))
	{
		auto* to = passiveTable->GetValue<CG::FBaseItemData>(33);
		to->ShortExplanation.SetFromString(CG::FString(L"Stops Lily from floating into water"));
		to->Description.SetFromString(CG::FString(L"Custom relic"));
	}
}

void Randomizer::ModifySpirits()
{
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	CG::UDataTable* table = gm->ItemSpiritTable;
	if (!table || table->Data.Num() == 0)
		return;

	auto* firstData = reinterpret_cast<CG::FItemSpiritData*>(table->Data[0].ptr);
	CG::FDataTableRowHandle empty = firstData->AptitudeToUnlock;
	ModifyRelics(World());
	_starting_weapon = 0;

	auto entry = _replacements.find("starting_weapon");
	if (entry != _replacements.end())
		_starting_weapon = entry->second.entry;

	for (int i = 0; i < table->Data.Num(); ++i)
	{
		auto* data = reinterpret_cast<CG::FItemSpiritData*>(table->Data[i].ptr);
		data->AptitudeToUnlock = empty;
		data->AptitudeToUnlockTutorial = empty;
		data->SecondaryAptitudeToUnlock = empty;
		data->SecondaryAptitudeToUnlockTutorial = empty;
		if (_starting_weapon != 0)
			data->bInitialSpirit = (i == _starting_weapon);
	}

	srand(_seed);
	if (_shuffle_upgrades)
	{
		for (int i = table->Data.Num(); i > 2;)
		{
			int k = (rand() % (i - 1)) + 1;
			--i;
			CG::UDataTable* oldTable = reinterpret_cast<CG::FItemSpiritData*>(table->Data[k].ptr)->SpiritLevelTable;
			CG::UDataTable* newTable = reinterpret_cast<CG::FItemSpiritData*>(table->Data[i].ptr)->SpiritLevelTable;
			for (int j = 0; j < oldTable->Data.Num(); ++j)
			{
				auto* oldLevel = reinterpret_cast<CG::FSpiritParameterLevelData*>(oldTable->Data[j].ptr);
				auto* newLevel = reinterpret_cast<CG::FSpiritParameterLevelData*>(newTable->Data[j].ptr);
				std::swap(oldLevel->CurrencyTypeForLevelUp, newLevel->CurrencyTypeForLevelUp);
				std::swap(oldLevel->NecessaryCurrencyForLevelUp, newLevel->NecessaryCurrencyForLevelUp);
			}
		}
	}
	int k = _starting_weapon;
	if (!_force_ancient_souls)
		k = rand() % table->Data.Num();
	if ((_force_ancient_souls || _shuffle_upgrades) && k != 0)
	{
		CG::UDataTable* oldTable = reinterpret_cast<CG::FItemSpiritData*>(table->Data[0].ptr)->SpiritLevelTable;
		CG::UDataTable* newTable = reinterpret_cast<CG::FItemSpiritData*>(table->Data[k].ptr)->SpiritLevelTable;
		for (int j = 0; j < oldTable->Data.Num(); ++j)
		{
			auto* oldLevel = reinterpret_cast<CG::FSpiritParameterLevelData*>(oldTable->Data[j].ptr);
			auto* newLevel = reinterpret_cast<CG::FSpiritParameterLevelData*>(newTable->Data[j].ptr);
			std::swap(oldLevel->CurrencyTypeForLevelUp, newLevel->CurrencyTypeForLevelUp);
			std::swap(oldLevel->NecessaryCurrencyForLevelUp, newLevel->NecessaryCurrencyForLevelUp);
		}
	}
}

void Randomizer::RefreshAptitudes()
{
	auto* pc = static_cast<CG::AZenithPlayerController*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	if (!pc || !gm || !pc->InventoryComponent)
		return;

	pc->UnlockedAptitudes.Empty();
	const CG::TArray<CG::FInventoryBaseItemData>& AptitudeItems = pc->InventoryComponent->ItemAptitudeInventory->GetAllItems();
	for (int i = 0; i < AptitudeItems.Num(); ++i)
		pc->OnAptitudeItemAdded(AptitudeItems[i]);

	if (gm->TutorialTable)
	{
		for (int i = 0; i < gm->TutorialTable->Data.Num(); ++i)
			pc->MarkTutorialAsSeen(gm->TutorialTable->Data[i].Name);
	}
}

void Randomizer::AddItem(const std::string& item, const std::string& senderName)
{
	auto* pc = static_cast<CG::AZenithPlayerController*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	if (!pc || !gm || !pc->InventoryComponent)
		return;

	// Support progressive items (e.g. "Aptitude.dash,Aptitude.dash_attack")
	std::string resolvedItem = item;
	size_t comma = item.find(',');
	if (comma != std::string::npos)
	{
		std::string first = item.substr(0, comma);
		std::string second = item.substr(comma + 1);
		FTableRowProxy firstProxy;
		if (FindTableRow(first, firstProxy) && PlayerHasItem(firstProxy))
			resolvedItem = second;
		else
			resolvedItem = first;
	}

	FTableRowProxy result;
	if (FindTableRow(resolvedItem, result))
	{
		CG::UDataTable* table = ResolveTable(gm, result.tableKind);
		if (!table || !table->Data.IsValidIndex(result.entry))
			return;
		CG::FDataTableRowHandle handle;
		handle.DataTable = table;
		handle.RowName = table->Data[result.entry].Name;
		pc->InventoryComponent->AddItem(handle);
		if (!notif_visible)
		{
			QueueTipNotification(result, senderName);
			notif_visible = true;
		}
	}
}

void Randomizer::RemoveItem(const std::string& item)
{
	auto* pc = static_cast<CG::AZenithPlayerController*>(World()->OwningGameInstance->LocalPlayers[0]->PlayerController);
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	if (!pc || !gm || !pc->InventoryComponent)
		return;

	FTableRowProxy result;
	if (FindTableRow(item, result))
	{
		CG::UDataTable* table = ResolveTable(gm, result.tableKind);
		if (!table || !table->Data.IsValidIndex(result.entry))
			return;
		CG::FDataTableRowHandle handle;
		handle.DataTable = table;
		handle.RowName = table->Data[result.entry].Name;
		CG::UBaseInventory* inventory = nullptr;
		switch (result.tableKind)
		{
		case GameTableKind::Aptitude:  inventory = pc->InventoryComponent->GetItemAptitudeInventory(); break;
		case GameTableKind::Generic:   inventory = pc->InventoryComponent->GetItemGenericInventory(); break;
		case GameTableKind::Parameter: inventory = pc->InventoryComponent->GetItemParameterInventory(); break;
		case GameTableKind::Passive:   inventory = pc->InventoryComponent->GetItemPassiveInventory(); break;
		case GameTableKind::Spirit:    inventory = pc->InventoryComponent->GetItemSpiritInventory(); break;
		case GameTableKind::Tip:       inventory = pc->InventoryComponent->GetItemTipInventory(); break;
		default: return;
		}
		if (inventory)
			inventory->RemoveItem(handle);
	}
}

void Randomizer::AddClearableCheck(const std::string& name, CG::UClearableComponent* comp)
{
	if (!comp)
		return;
	if (_completedChecks.count(name))
		return;
	if (_mapChecks.emplace(comp, name).second)
		++_roomTotalChecks;
}

void Randomizer::UpdateChecks()
{
	for (auto it = _mapChecks.begin(); it != _mapChecks.end();)
	{
		if (it->first && it->first->bCleared)
		{
			std::string checkName = it->second;
			_completedChecks.insert(checkName);
			if (_apClient)
				_apClient->SendLocationCheck(checkName);

			if (!it->first->IsBeingDestroyed())
			{
				auto entry = _replacements.find(checkName);
				if (entry != _replacements.end() && entry->second.tableKind == GameTableKind::None)
				{
					if (auto* owner = it->first->GetOwner())
						owner->SetActorEnableCollision(false);
				}
			}
			it = _mapChecks.erase(it);
			++_roomClearedChecks;
		}
		else
		{
			++it;
		}
	}

	if (!_lastRoomName.empty())
		Overlay::UpdateRoomProgress(_lastRoomName, _roomClearedChecks, _roomTotalChecks);
}

void Randomizer::UpdateItems()
{
	if (!_apClient)
		return;

	uint32_t savedCount = 0;
	bool syncReady = false;
	auto items = _apClient->PollReceivedItems(savedCount, syncReady);
	if (!syncReady)
		return;

	for (size_t i = _receivedItems.size(); i < items.size(); ++i)
	{
		_receivedItems.push_back(items[i].itemKey);
		if (!items[i].itemKey.empty() && (_need_ap_refresh || i >= savedCount))
			AddItem(items[i].itemKey, items[i].senderName);
	}
	notif_visible = false;
	_need_ap_refresh = false;
}

void Randomizer::OnSave()
{
	if (_apClient)
		_apClient->UpdateItemSavedCount(static_cast<uint32_t>(_receivedItems.size()));
	if (_saveManager)
		_saveManager->CreateRollingBackup("save", 120.0);
}

void Randomizer::OnEndingReached()
{
	auto* gm = static_cast<CG::AGameModeZenithBase*>(World()->AuthorityGameMode);
	if (!gm)
		return;

	bool curC = gm->DidReachGameEnding(CG::Zenith_EGameEndingType::EGameEndingType__EndingC, false);
	bool curB = gm->DidReachGameEnding(CG::Zenith_EGameEndingType::EGameEndingType__EndingB, false);
	bool curA = gm->DidReachGameEnding(CG::Zenith_EGameEndingType::EGameEndingType__EndingA, false);

	std::string endingKey = "Ending_A";
	if (curC && !_seenEndingC)
		endingKey = "Ending_C";
	else if (curB && !_seenEndingB)
		endingKey = "Ending_B";
	else if (curA && !_seenEndingA)
		endingKey = "Ending_A";
	else if (curC)
		endingKey = "Ending_C";
	else if (curB)
		endingKey = "Ending_B";

	_seenEndingA = curA;
	_seenEndingB = curB;
	_seenEndingC = curC;

	if (_apClient)
		_apClient->SendEndingReached(endingKey);
}
