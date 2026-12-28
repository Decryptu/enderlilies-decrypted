// dllmain.cpp : Defines the entry point for the xinput1_3.dll proxy & UE4 mod.
#include "pch.h"

#include <Windows.h>
#include <iostream>
#include <Xinput.h>
#ifndef WIN_NOEXCEPT
#define WIN_NOEXCEPT
#endif
#include <fstream>
#include <unordered_map>

#include "SDK.h"
#include "lib/detours.h"
#include "Randomizer.h"
#include "UnrealFunctions.hpp"

void load_original_dll();

bool g_cancel = false;
Randomizer* rando = nullptr;

class ProcessEventCache
{
public:
	int _objComparisonIndex = 0;
	int _fnComparisonIndex = 0;

	const char* _objName;
	const char* _fnName;
	ProcessEventCache(const char* objName, const char* fnName)
		: _objName(objName), _fnName(fnName) {}

	bool Match(CG::UObject* obj, CG::UFunction* fn)
	{
		if (_objComparisonIndex == 0)
		{
			if (obj->Name.GetAnsiName() != _objName)
				return false;
			_objComparisonIndex = obj->Name.ComparisonIndex;
		}
		if (_fnComparisonIndex == 0)
		{
			if (fn->Name.GetAnsiName() != _fnName)
				return false;
			_fnComparisonIndex = fn->Name.ComparisonIndex;
		}
		return obj->Name.ComparisonIndex == _objComparisonIndex && fn->Name.ComparisonIndex == _fnComparisonIndex;
	}
};

struct FFrame
{
public:
	unsigned char buffer[0x10];
	CG::UFunction* Node;
	CG::UObject* Object;
	unsigned char* Code;
	unsigned char* Locals;
	CG::FProperty* MostRecentProperty;
	unsigned char* MostRecentPropertyAddress;
	void* FlowStack;
	FFrame* PreviousFrame;
	void* OutParms;
	CG::FField* PropertyChainForCompiledIn;
	CG::UFunction* CurrentNativeFunction;
	bool bArrayContextFailed;
};

typedef void (*UFunctionPtr)(CG::UObject*, FFrame*, void*);
typedef void (*ProcessEventPtr)(CG::UObject*, CG::UFunction*, void*);

std::unordered_map<PVOID, UFunctionPtr> _detours;
ProcessEventPtr processEvent = nullptr;

__declspec(noinline) void NotifyGameEndingReached(CG::UObject* Context, FFrame* TheStack, void* ret_value)
{
	_detours[NotifyGameEndingReached](Context, TheStack, ret_value);
	if (rando)
		rando->OnEndingReached();
}

__declspec(noinline) void SaveGameAsync(CG::UObject* Context, FFrame* TheStack, void* ret_value)
{
	if (rando)
		rando->OnSave();
	_detours[SaveGameAsync](Context, TheStack, ret_value);
}

__declspec(noinline) void OnDeath(CG::UObject* Context, FFrame* TheStack, void* ret_value)
{
	if (rando)
		rando->OnDie();
	_detours[OnDeath](Context, TheStack, ret_value);
}

// Prevent the game from auto-adding missing items to the player inventory inside HasItem
__declspec(noinline) void HasItem(CG::UObject* Context, FFrame* TheStack, void* ret_value)
{
	static bool done = false;
	if (!done)
	{
		auto ptr = reinterpret_cast<uintptr_t>(_detours[HasItem]);
		auto* src = reinterpret_cast<uint8_t*>(ptr + 0x88);
		// Verify this is a 5-byte relative CALL (0xE8) before NOP-patching
		if (src[0] == 0xE8)
		{
			DWORD curProtection = 0;
			if (VirtualProtect(src, 5, PAGE_EXECUTE_READWRITE, &curProtection))
			{
				memset(src, 0x90, 5);
				DWORD temp = 0;
				VirtualProtect(src, 5, curProtection, &temp);
			}
		}
		done = true;
	}
	_detours[HasItem](Context, TheStack, ret_value);
}

UFunctionPtr DoDetourFunction(const char* str, PVOID target)
{
	if (!rando || rando->World() == nullptr || rando->World()->Name.ComparisonIndex <= 0)
		return nullptr;
	CG::UFunction* fn = CG::UObject::FindObject<CG::UFunction>(str);
	if (fn == nullptr || fn->Func == nullptr)
		return nullptr;
	UFunctionPtr og = reinterpret_cast<UFunctionPtr>(fn->Func);
	fn->Func = target;
	_detours[target] = og;
	return og;
}

__declspec(noinline) void ProcessEventHook(CG::UObject* obj, CG::UFunction* fn, void* parms)
{
	static ProcessEventCache controllerTick("PC_Base_C", "ReceiveTick");
	static ProcessEventCache onEquipSpirit("SpiritCompanionComponent", "OnEquipSpirit");

	if (rando && (fn->FunctionFlags & 0x00000400) == 0)
	{
		if (rando->IsReady() && controllerTick.Match(obj, fn))
			rando->Update();
	}
	if (rando && onEquipSpirit.Match(obj, fn))
		rando->EquipSpirit(static_cast<CG::USummonerComponent_OnEquipSpirit_Params*>(parms));

	processEvent(obj, fn, parms);
}

bool DoDetour()
{
	if (!rando || rando->World() == nullptr || rando->World()->Name.ComparisonIndex <= 0)
		return false;

	if (!processEvent)
	{
		processEvent = CG::GetVFunction<ProcessEventPtr>(rando->World(), 67);
		DetourRestoreAfterWith();
		DetourTransactionBegin();
		DetourUpdateThread(GetCurrentThread());
		DetourAttach(&(PVOID&)processEvent, ProcessEventHook);
		if (DetourTransactionCommit() != NO_ERROR)
		{
			processEvent = nullptr;
			return false;
		}
	}

	if (!_detours[SaveGameAsync] && DoDetourFunction("Function Zenith.SaveSubsystem.SaveGameAsync", SaveGameAsync) == nullptr)
		return false;

	if (!_detours[HasItem] && DoDetourFunction("Function Zenith.InventoryComponent.HasItem", HasItem) == nullptr)
		return false;

	if (!_detours[NotifyGameEndingReached] && DoDetourFunction("Function Zenith.GameModeZenithBase.NotifyGameEndingReached", NotifyGameEndingReached) == nullptr)
		return false;

	if (!_detours[OnDeath] && DoDetourFunction("Function Zenith.ZenithPlayerController.OnPawnDeathEvent", OnDeath) == nullptr)
		return false;

	return true;
}

DWORD WINAPI HackMain(LPVOID lpParam)
{
	HMODULE hModule = static_cast<HMODULE>(lpParam);
#ifdef _DEBUG
	AllocConsole();
	FILE* fDummy = nullptr;
	freopen_s(&fDummy, "CONIN$", "r", stdin);
	freopen_s(&fDummy, "CONOUT$", "w", stdout);
	freopen_s(&fDummy, "CONOUT$", "w", stderr);
#endif
	Sleep(1000);

	if (!CG::InitSdk116())
		return 1;

	char dllName[MAX_PATH]{};
	GetModuleFileNameA(hModule, dllName, MAX_PATH);
	std::string path(dllName);
	size_t slash = path.find_last_of("\\/");
	if (slash != std::string::npos)
		path = path.substr(0, slash);

	rando = new Randomizer(path);
	while (!g_cancel)
	{
		if (DoDetour())
			break;
		Sleep(100);
	}
	// Do NOT call FreeLibraryAndExitThread: hooks remain active for the process lifetime.
	return 0;
}

void CleanUp()
{
	g_cancel = true;
	if (rando)
	{
		delete rando;
		rando = nullptr;
	}
}

namespace
{
	HMODULE xinput = nullptr;
}

BOOL WINAPI DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	(void)lpReserved;
	if (DetourIsHelperProcess())
		return TRUE;

	switch (ul_reason_for_call)
	{
	case DLL_PROCESS_ATTACH:
	{
		DisableThreadLibraryCalls(hModule);
		char dllName[MAX_PATH]{};
		GetModuleFileNameA(hModule, dllName, MAX_PATH);
		if (strstr(dllName, "xinput") != nullptr || strstr(dllName, "XINPUT") != nullptr)
			load_original_dll();
		HANDLE hThread = CreateThread(nullptr, 0, HackMain, hModule, 0, nullptr);
		if (hThread)
			CloseHandle(hThread);
		break;
	}
	case DLL_PROCESS_DETACH:
		CleanUp();
		break;
	}
	return TRUE;
}

template<class T>
T set_call(T& ptr, const char* name) {
	if (ptr == nullptr)
		ptr = reinterpret_cast<T>(GetProcAddress(xinput, name));
	return ptr;
}

template<class T>
T set_call(T& ptr, int ord) {
	if (ptr == nullptr)
		ptr = reinterpret_cast<T>(GetProcAddress(xinput, MAKEINTRESOURCEA(ord)));
	return ptr;
}

#pragma warning(push)
#pragma warning(disable : 4995)
void WINAPI XInputEnable(BOOL state) WIN_NOEXCEPT
{
	static void (WINAPI* orig)(BOOL state);
	return set_call(orig, __FUNCTION__)(state);
}
#pragma warning(pop)

DWORD WINAPI XInputGetBatteryInformation(DWORD dwUserIndex, BYTE devType, XINPUT_BATTERY_INFORMATION* pBatteryInformation) WIN_NOEXCEPT
{
	static DWORD(WINAPI* orig)(DWORD, BYTE, XINPUT_BATTERY_INFORMATION*);
	return set_call(orig, __FUNCTION__)(dwUserIndex, devType, pBatteryInformation);
}

DWORD WINAPI XInputGetCapabilities(DWORD dwUserIndex, DWORD dwFlags, XINPUT_CAPABILITIES* pCapabilities) WIN_NOEXCEPT
{
	static DWORD(WINAPI* orig)(DWORD, DWORD, XINPUT_CAPABILITIES*);
	return set_call(orig, __FUNCTION__)(dwUserIndex, dwFlags, pCapabilities);
}

DWORD WINAPI XInputGetDSoundAudioDeviceGuids(DWORD dwUserIndex, GUID* pDSoundRenderGuid, GUID* pDSoundCaptureGuid)
{
	static DWORD(WINAPI* orig)(DWORD, GUID*, GUID*);
	return set_call(orig, __FUNCTION__)(dwUserIndex, pDSoundRenderGuid, pDSoundCaptureGuid);
}

DWORD WINAPI XInputGetKeystroke(DWORD dwUserIndex, DWORD dwReserved, PXINPUT_KEYSTROKE pKeystroke) WIN_NOEXCEPT
{
	static DWORD(WINAPI* orig)(DWORD, DWORD, PXINPUT_KEYSTROKE);
	return set_call(orig, __FUNCTION__)(dwUserIndex, dwReserved, pKeystroke);
}

DWORD WINAPI XInputGetState(DWORD dwUserIndex, XINPUT_STATE* pState) WIN_NOEXCEPT
{
	static DWORD(WINAPI* orig)(DWORD, XINPUT_STATE*);
	return set_call(orig, __FUNCTION__)(dwUserIndex, pState);
}

DWORD WINAPI XInputSetState(DWORD dwUserIndex, XINPUT_VIBRATION* pVibration) WIN_NOEXCEPT
{
	static DWORD(WINAPI* orig)(DWORD, XINPUT_VIBRATION*);
	return set_call(orig, __FUNCTION__)(dwUserIndex, pVibration);
}

DWORD WINAPI XInputOrd100(DWORD dwUserIndex, XINPUT_STATE* pState)
{
	static DWORD(WINAPI* orig)(DWORD, XINPUT_STATE*);
	return set_call(orig, "XInputGetState")(dwUserIndex, pState);
}

DWORD WINAPI XInputOrd101(DWORD dwUserIndex, DWORD unk, void* ptr)
{
	static DWORD(WINAPI* orig)(DWORD, DWORD, void*);
	return set_call(orig, 101)(dwUserIndex, unk, ptr);
}

DWORD WINAPI XInputOrd102(DWORD dwUserIndex)
{
	static DWORD(WINAPI* orig)(DWORD);
	return set_call(orig, 102)(dwUserIndex);
}

DWORD WINAPI XInputOrd103(DWORD dwUserIndex)
{
	static DWORD(WINAPI* orig)(DWORD);
	return set_call(orig, 103)(dwUserIndex);
}

void load_original_dll() {
	char buffer[MAX_PATH]{};
	GetSystemDirectoryA(buffer, MAX_PATH);
	strcat_s(buffer, "\\xinput1_3.dll");

	if (!xinput)
		xinput = LoadLibraryA(buffer);
	if (!xinput) {
		GetSystemDirectoryA(buffer, MAX_PATH);
		strcat_s(buffer, "\\xinput1_3-orig.dll");
		xinput = LoadLibraryA(buffer);
	}
	if (!xinput) {
		OutputDebugStringA("PROXYDLL: Original xinput1_3.dll not loaded ERROR ****\r\n");
		ExitProcess(0);
	}
}
