// paws.isinmatch: in the lobby party list, a friend who is in a match is drawn
// green (91,255,31, the in-match scoreboard party color) instead of friend blue.
//
// client.dll picks a name color in the paint function of
// CHorizontalCommunityChatRoomList. For a friend (and playerListUseFriendColor
// set) it loads friendColor and skips the "in match" check:
//
//   41 8B 9E D3 02 00 00   mov ebx,[r14+0x2d3]      ; friendColor   <- patched
//   EB 57                  jmp done
//   41 83 7F 08 01         cmp dword [r15+8],1      ; in match -> awayColor
//
// The 9 bytes at the patch site (mov + jmp) are replaced by a jump to a small
// trampoline that checks the same in-match flag and picks green or friendColor.

#include "plugin_abi.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace
{
	const uint32_t GREEN_RGBA = 0xFF1FFF5B; // bytes R,G,B,A = 91,255,31,255

	// isFriend check, friend-color convar check, friendColor load, jmp done, in-match check.
	const uint8_t SIG[] = {
		0x41, 0x80, 0xBF, 0x95, 0x00, 0x00, 0x00, 0x00, // cmp byte [r15+0x95],0
		0x74, 0x00,                                     // je   awayCheck
		0x48, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00,       // mov  rax,[convar]
		0x83, 0x78, 0x5C, 0x00,                         // cmp  dword [rax+0x5c],0
		0x74, 0x00,                                     // je   awayCheck
		0x41, 0x8B, 0x9E, 0xD3, 0x02, 0x00, 0x00,       // mov  ebx,[r14+0x2d3]
		0xEB, 0x00,                                     // jmp  done
		0x41, 0x83, 0x7F, 0x08, 0x01,                   // cmp  dword [r15+8],1
	};
	const uint8_t MASK[sizeof(SIG)] = {
		1, 1, 1, 1, 1, 1, 1, 1,
		1, 0,
		1, 1, 1, 0, 0, 0, 0,
		1, 1, 1, 1,
		1, 0,
		1, 1, 1, 1, 1, 1, 1,
		1, 0,
		1, 1, 1, 1, 1,
	};
	const size_t SITE_OFFSET = 23; // the mov ebx,[r14+0x2d3]
	const size_t PATCH_LEN = 9;    // mov (7) + jmp short (2)

	ISys* g_sys = nullptr;
	uint8_t* g_site = nullptr;
	uint8_t* g_tramp = nullptr;
	uint8_t g_orig[PATCH_LEN];
	bool g_patched = false;

	void Log(LogLevel level, const char* fmt, ...)
	{
		char buf[256];
		va_list ap;
		va_start(ap, fmt);
		vsnprintf(buf, sizeof(buf), fmt, ap);
		va_end(ap);
		if (g_sys)
			g_sys->Log(0, level, buf);
	}

	bool FindSite(HMODULE module, uint8_t** site)
	{
		uint8_t* base = (uint8_t*)module;
		IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
		if (dos->e_magic != IMAGE_DOS_SIGNATURE)
			return false;
		IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
		if (nt->Signature != IMAGE_NT_SIGNATURE)
			return false;

		IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
		int matches = 0;
		for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++)
		{
			if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE))
				continue;
			uint8_t* start = base + sec[i].VirtualAddress;
			size_t size = sec[i].Misc.VirtualSize;
			if (size < sizeof(SIG))
				continue;
			for (size_t p = 0; p + sizeof(SIG) <= size; p++)
			{
				if (start[p] != SIG[0])
					continue;
				size_t k = 0;
				for (; k < sizeof(SIG); k++)
					if (MASK[k] && start[p + k] != SIG[k])
						break;
				if (k == sizeof(SIG))
				{
					*site = start + p + SITE_OFFSET;
					matches++;
				}
			}
		}
		return matches == 1;
	}

	// Allocate executable memory within +-2 GB of 'near' so rel32 jumps reach it.
	uint8_t* AllocNear(uint8_t* near_, size_t size)
	{
		SYSTEM_INFO si;
		GetSystemInfo(&si);
		const uintptr_t gran = si.dwAllocationGranularity;
		const uintptr_t center = (uintptr_t)near_;
		const uintptr_t limit = 0x70000000;
		for (uintptr_t d = gran; d < limit; d += gran)
		{
			for (int dir = 0; dir < 2; dir++)
			{
				uintptr_t addr = dir ? center + d : (center > d ? center - d : 0);
				if (!addr)
					continue;
				addr &= ~(gran - 1);
				void* p = VirtualAlloc((void*)addr, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
				if (p)
					return (uint8_t*)p;
			}
		}
		return nullptr;
	}

	void PutRel32(uint8_t* at, uint8_t* target)
	{
		int32_t rel = (int32_t)(target - (at + 4));
		memcpy(at, &rel, 4);
	}

	void Patch(HMODULE client)
	{
		if (g_patched)
			return;

		uint8_t* site = nullptr;
		if (!FindSite(client, &site))
		{
			Log(LogLevel::WARN, "party list color code not found (client.dll changed?), not patching");
			return;
		}

		uint8_t* ret = site + 9 + (int8_t)site[8]; // target of the original short jmp
		uint8_t* tramp = AllocNear(site, 64);
		if (!tramp)
		{
			Log(LogLevel::ERR, "could not allocate trampoline near client.dll, not patching");
			return;
		}

		uint8_t* p = tramp;
		const uint8_t cmp[] = { 0x41, 0x83, 0x7F, 0x08, 0x01 }; // cmp dword [r15+8],1
		memcpy(p, cmp, sizeof(cmp));
		p += sizeof(cmp);
		*p++ = 0x75; // jne blue
		*p++ = 0x0A;
		*p++ = 0xBB; // mov ebx,GREEN
		memcpy(p, &GREEN_RGBA, 4);
		p += 4;
		*p++ = 0xE9; // jmp ret
		PutRel32(p, ret);
		p += 4;
		const uint8_t blue[] = { 0x41, 0x8B, 0x9E, 0xD3, 0x02, 0x00, 0x00 }; // mov ebx,[r14+0x2d3]
		memcpy(p, blue, sizeof(blue));
		p += sizeof(blue);
		*p++ = 0xE9; // jmp ret
		PutRel32(p, ret);
		p += 4;
		FlushInstructionCache(GetCurrentProcess(), tramp, (size_t)(p - tramp));

		DWORD old;
		if (!VirtualProtect(site, PATCH_LEN, PAGE_EXECUTE_READWRITE, &old))
		{
			VirtualFree(tramp, 0, MEM_RELEASE);
			Log(LogLevel::ERR, "VirtualProtect failed, not patching");
			return;
		}
		memcpy(g_orig, site, PATCH_LEN);
		site[0] = 0xE9;
		PutRel32(site + 1, tramp);
		memset(site + 5, 0x90, PATCH_LEN - 5);
		VirtualProtect(site, PATCH_LEN, old, &old);
		FlushInstructionCache(GetCurrentProcess(), site, PATCH_LEN);

		g_site = site;
		g_tramp = tramp;
		g_patched = true;
		Log(LogLevel::INFO, "patched party list: friends in a match are green (client.dll+0x%llX)",
			(unsigned long long)(site - (uint8_t*)client));
	}

	void Unpatch()
	{
		if (!g_patched)
			return;
		DWORD old;
		if (VirtualProtect(g_site, PATCH_LEN, PAGE_EXECUTE_READWRITE, &old))
		{
			memcpy(g_site, g_orig, PATCH_LEN);
			VirtualProtect(g_site, PATCH_LEN, old, &old);
			FlushInstructionCache(GetCurrentProcess(), g_site, PATCH_LEN);
		}
		VirtualFree(g_tramp, 0, MEM_RELEASE);
		g_site = nullptr;
		g_tramp = nullptr;
		g_patched = false;
	}

	bool IsClientDll(const char* name)
	{
		return name && _stricmp(name, "client.dll") == 0;
	}

	class PluginId : public IPluginId
	{
	public:
		const char* GetString(PluginString prop) override
		{
			switch (prop)
			{
			case PluginString::NAME:
				return "paws.isinmatch";
			case PluginString::LOG_NAME:
				return "ISINMATCH";
			case PluginString::DEPENDENCY_NAME:
				return "PAWS_ISINMATCH";
			}
			return "";
		}
		int64_t GetField(PluginField prop) override
		{
			switch (prop)
			{
			case PluginField::CONTEXT:
				return PluginContext::CLIENT;
			case PluginField::COLOR:
				return 0x5BFF1FFF; // log color, not important
			}
			return 0;
		}
	};

	class PluginCallbacks : public IPluginCallbacks
	{
	public:
		void Init(HMODULE northstarModule, const PluginNorthstarData*, bool) override
		{
			CreateInterfaceFn create = (CreateInterfaceFn)(void*)GetProcAddress(northstarModule, "CreateInterface");
			if (create)
			{
				int status = 0;
				g_sys = (ISys*)create(SYS_VERSION, &status);
			}
			// Reloaded while the game is running: client.dll is already there.
			HMODULE client = GetModuleHandleA("client.dll");
			if (client)
				Patch(client);
		}
		void Finalize() override {}
		bool Unload() override
		{
			Unpatch();
			return true;
		}
		void OnSqvmCreated(void*) override {}
		void OnSqvmDestroying(void*) override {}
		void OnLibraryLoaded(HMODULE module, const char* name) override
		{
			if (IsClientDll(name))
				Patch(module);
		}
		void RunFrame() override {}
	};

	PluginId g_id;
	PluginCallbacks g_callbacks;
}

extern "C" __declspec(dllexport) void* CreateInterface(const char* name, int* status)
{
	void* result = nullptr;
	if (name && strcmp(name, PLUGIN_ID_VERSION) == 0)
		result = &g_id;
	else if (name && strcmp(name, PLUGIN_CALLBACKS_VERSION) == 0)
		result = &g_callbacks;
	if (status)
		*status = result ? 0 : 1;
	return result;
}
