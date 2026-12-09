// Wine probe: loads client.dll (not running it) and the plugin, calls the real
// plugin callbacks, and checks the patched bytes and trampoline. Exit 0 = pass.
#include "../src/plugin_abi.h"

#include <stdio.h>
#include <string.h>

static int g_logs = 0;

class FakeSys : public ISys
{
public:
	void Log(int64_t, LogLevel level, char* msg) override
	{
		printf("  [plugin log %d] %s\n", (int)level, msg);
		g_logs++;
	}
	void Unload(int64_t) override {}
	void Reload(int64_t) override {}
};
static FakeSys g_sys;

extern "C" __declspec(dllexport) void* CreateInterface(const char* name, int* status)
{
	if (status)
		*status = 0;
	return strcmp(name, SYS_VERSION) == 0 ? &g_sys : nullptr;
}

#define CHECK(cond)                                                       \
	do {                                                                  \
		if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); return 1; } \
	} while (0)

int main(int argc, char** argv)
{
	if (argc < 3) { printf("usage: probe plugin.dll client.dll\n"); return 2; }

	HMODULE client = LoadLibraryExA(argv[2], nullptr, DONT_RESOLVE_DLL_REFERENCES);
	CHECK(client);
	uint8_t* site = (uint8_t*)client + 0x4B6CBA;
	uint8_t* ret = (uint8_t*)client + 0x4B6D1A;
	const uint8_t orig[9] = { 0x41, 0x8B, 0x9E, 0xD3, 0x02, 0x00, 0x00, 0xEB, 0x57 };
	CHECK(memcmp(site, orig, 9) == 0);

	HMODULE plugin = LoadLibraryA(argv[1]);
	CHECK(plugin);
	CreateInterfaceFn create = (CreateInterfaceFn)(void*)GetProcAddress(plugin, "CreateInterface");
	CHECK(create);
	int status = -1;
	IPluginId* id = (IPluginId*)create(PLUGIN_ID_VERSION, &status);
	CHECK(id && status == 0);
	IPluginCallbacks* cb = (IPluginCallbacks*)create(PLUGIN_CALLBACKS_VERSION, &status);
	CHECK(cb && status == 0);
	CHECK(create("bogus", &status) == nullptr && status != 0);

	CHECK(strcmp(id->GetString(PluginString::NAME), "paws.isinmatch") == 0);
	CHECK(strcmp(id->GetString(PluginString::LOG_NAME), "ISINMATCH") == 0);
	CHECK(strcmp(id->GetString(PluginString::DEPENDENCY_NAME), "PAWS_ISINMATCH") == 0);
	CHECK(id->GetField(PluginField::CONTEXT) == PluginContext::CLIENT);

	PluginNorthstarData data = { plugin, sizeof(data) };
	// The client module is "loaded" under another name first: nothing may happen.
	cb->Init(GetModuleHandleA(nullptr), &data, false);
	cb->Finalize();
	cb->OnLibraryLoaded(plugin, "something_else.dll");
	CHECK(memcmp(site, orig, 9) == 0);

	// Our client copy has a different file name, so Init() did not patch it.
	cb->OnLibraryLoaded(client, "CLIENT.DLL");

	CHECK(site[0] == 0xE9);
	for (int i = 5; i < 9; i++)
		CHECK(site[i] == 0x90);
	int32_t rel;
	memcpy(&rel, site + 1, 4);
	uint8_t* t = site + 5 + rel;

	const uint8_t cmp[] = { 0x41, 0x83, 0x7F, 0x08, 0x01, 0x75, 0x0A, 0xBB, 0x5B, 0xFF, 0x1F, 0xFF, 0xE9 };
	CHECK(memcmp(t, cmp, sizeof(cmp)) == 0);
	memcpy(&rel, t + 13, 4);
	CHECK(t + 17 + rel == ret);
	const uint8_t blue[] = { 0x41, 0x8B, 0x9E, 0xD3, 0x02, 0x00, 0x00, 0xE9 };
	CHECK(memcmp(t + 17, blue, sizeof(blue)) == 0);
	memcpy(&rel, t + 25, 4);
	CHECK(t + 29 + rel == ret);
	CHECK(g_logs >= 1);
	printf("patched: site -> trampoline -> client.dll+0x4B6D1A OK\n");

	// A second callback must not patch twice.
	cb->OnLibraryLoaded(client, "client.dll");
	memcpy(&rel, site + 1, 4);
	CHECK(site + 5 + rel == t);

	CHECK(cb->Unload());
	CHECK(memcmp(site, orig, 9) == 0);
	printf("unpatched: original bytes restored OK\n");
	printf("PASS\n");
	return 0;
}
