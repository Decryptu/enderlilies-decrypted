// Name: enderlilies, Version: 1.1.6+ (AOB pattern scan + fallback)

#include "pch.h"
#include "../SDK.h"
#include "../UnrealFunctions.hpp"
#include "../PatternScan.h"
#include <iostream>
#include <sstream>

#ifdef _MSC_VER
	#pragma pack(push, 0x01)
#endif

namespace CG
{
GNAME_TYPE* FName::GNames = nullptr;
TUObjectArray* UObject::GObjects = nullptr;
UWorld** UWorld::GWorld = nullptr;

#if defined(EXTERNAL_PROPS)
MemoryManager* Mem = new MemoryManager();
#else
bool InitSdk(const std::string& moduleName, const uintptr_t gObjectsOffset, const uintptr_t gNamesOffset, const uintptr_t gWorldOffset)
{
	auto mBaseAddress = reinterpret_cast<uintptr_t>(GetModuleHandleA(moduleName.c_str()));
	if (mBaseAddress == 0x00)
		return false;

	UObject::GObjects = reinterpret_cast<CG::TUObjectArray*>(mBaseAddress + gObjectsOffset);
	FName::GNames = reinterpret_cast<CG::GNAME_TYPE*>(mBaseAddress + gNamesOffset);
	UWorld::GWorld = reinterpret_cast<CG::UWorld**>(mBaseAddress + gWorldOffset);

	Unreal::FName::ConstructorInternal.assign_address(reinterpret_cast<void*>(mBaseAddress + 0xEDD150));
	Unreal::FName::ToStringInternal.assign_address(reinterpret_cast<void*>(mBaseAddress + 0xEEAE00));

	return true;
}

bool InitSdkAuto()
{
	const char* moduleName = "EnderLiliesSteam-Win64-Shipping.exe";
	auto base = reinterpret_cast<uintptr_t>(GetModuleHandleA(moduleName));
	if (!base)
		base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
	if (!base)
		return false;

	// Steam v1.1.6 verified fallback RVAs
	uintptr_t gObjectsAddr = base + 0x451C068;
	uintptr_t gNamesAddr   = base + 0x4503AC0;
	uintptr_t gWorldAddr   = base + 0x46555D0;
	uintptr_t fnCtorAddr   = base + 0xEDD150;
	uintptr_t fnToStrAddr  = base + 0xEEAE00;

	if (uintptr_t hit = PatternScan::FindPattern(moduleName, "48 8B 1D ?? ?? ?? ?? 48 85 DB 74 3B"))
		gWorldAddr = PatternScan::ResolveRipRelative(hit, 3, 7);

	if (uintptr_t hit = PatternScan::FindPattern(moduleName, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? C6 05 ?? ?? ?? ?? 01 0F 10 03"))
		gNamesAddr = PatternScan::ResolveRipRelative(hit, 3, 7);

	if (uintptr_t hit = PatternScan::FindPattern(moduleName, "48 8B 05 ?? ?? ?? ?? 48 8B 0C C8 48 8D 04 D1"))
		gObjectsAddr = PatternScan::ResolveRipRelative(hit, 3, 7);

	if (uintptr_t hit = PatternScan::FindPattern(moduleName, "48 89 5C 24 08 57 48 83 EC 30 48 8B D9 48 89 54 24 20 33 C9 41 8B F8"))
		fnCtorAddr = hit;

	if (uintptr_t hit = PatternScan::FindPattern(moduleName, "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 48 83 EC 20 8B 01 48 8B"))
		fnToStrAddr = hit;

	UObject::GObjects = reinterpret_cast<CG::TUObjectArray*>(gObjectsAddr);
	FName::GNames     = reinterpret_cast<CG::GNAME_TYPE*>(gNamesAddr);
	UWorld::GWorld    = reinterpret_cast<CG::UWorld**>(gWorldAddr);

	Unreal::FName::ConstructorInternal.assign_address(reinterpret_cast<void*>(fnCtorAddr));
	Unreal::FName::ToStringInternal.assign_address(reinterpret_cast<void*>(fnToStrAddr));
	return true;
}

bool InitSdk116()
{
	return InitSdkAuto();
}
#endif

#ifdef UE4
bool FWeakObjectPtr::IsValid() const
{
	if (ObjectSerialNumber == 0 || ObjectIndex < 0)
		return false;
	auto ObjectItem = UObject::GetGlobalObjects().GetItemByIndex(ObjectIndex);
	if (!ObjectItem || !SerialNumbersMatch(ObjectItem))
		return false;
	return !(ObjectItem->IsUnreachable() || ObjectItem->IsPendingKill());
}

UObject* FWeakObjectPtr::Get() const
{
	if (IsValid())
	{
		auto ObjectItem = UObject::GetGlobalObjects().GetItemByIndex(ObjectIndex);
		if (ObjectItem)
			return ObjectItem->Object;
	}
	return nullptr;
}
#endif

}

#ifdef _MSC_VER
	#pragma pack(pop)
#endif
