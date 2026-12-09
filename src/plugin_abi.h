// Minimal declarations of the Ion/Northstar plugin interfaces
// (IonLauncher src/plugins/interfaces/*.h), written out by hand so the plugin
// has no build dependency on the launcher source.
#pragma once

#include <stdint.h>
#include <windows.h>

#define PLUGIN_ID_VERSION "PluginId001"
#define PLUGIN_CALLBACKS_VERSION "PluginCallbacks001"
#define SYS_VERSION "NSSys001"

enum class PluginString : int
{
	NAME = 0,
	LOG_NAME = 1,
	DEPENDENCY_NAME = 2,
};

enum class PluginField : int
{
	CONTEXT = 0,
	COLOR = 1,
};

namespace PluginContext
{
	enum : uint64_t
	{
		DEDICATED = 0x1,
		CLIENT = 0x2,
	};
}

enum class LogLevel : int
{
	INFO = 0,
	WARN,
	ERR,
};

struct PluginNorthstarData
{
	HMODULE pluginHandle;
	uint64_t size;
};

// Virtual method order is the ABI. Do not reorder, and do not add a virtual
// destructor (it would shift the vtable).
class IPluginId
{
public:
	virtual const char* GetString(PluginString prop) = 0;
	virtual int64_t GetField(PluginField prop) = 0;
};

class IPluginCallbacks
{
public:
	virtual void Init(HMODULE northstarModule, const PluginNorthstarData* initData, bool reloaded) = 0;
	virtual void Finalize() = 0;
	virtual bool Unload() = 0;
	virtual void OnSqvmCreated(void* sqvm) = 0;
	virtual void OnSqvmDestroying(void* sqvm) = 0;
	virtual void OnLibraryLoaded(HMODULE module, const char* name) = 0;
	virtual void RunFrame() = 0;
};

class ISys
{
public:
	virtual void Log(int64_t unused, LogLevel level, char* msg) = 0;
	virtual void Unload(int64_t unused) = 0;
	virtual void Reload(int64_t unused) = 0;
};

typedef void* (*CreateInterfaceFn)(const char* name, int* status);
