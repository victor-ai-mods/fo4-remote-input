#include "Version.h"

#include "Pipe.h"

// RemoteInput: key presses, typed text and console commands for the game through a local named pipe, so a test
// driver (tools\fo4drive.py) works while the game window is in the background (with [General] bAlwaysActive=1 the
// game keeps running there). Windows sends raw keyboard input only to the foreground window (the game registers no
// RIDEV_INPUTSINK), so outside keys can not reach it; this plugin feeds the engine's own keyboard state instead.
//
// How the engine reads the keyboard (disassembly 2026-11-07; OG 1.10.163 with PDB names, the same code in NG
// 1.10.984 and AE 1.11.191):
// - WinProc, WM_INPUT -> BSPCKeyboardDevice::ProcessWinPCRawInput(RAWINPUT*) (OG rva 1B2F180, NG 155AB00,
//   AE 1674D20) writes 1 (down) / 0 (up) to the device's current state, a byte per virtual key at +0x170 (Shift,
//   Ctrl and Alt as their left/right codes 0xA0..0xA5). No foreground or focus check.
// - BSPCKeyboardDevice::Poll (vtable slot 1; every frame from BSInputDeviceManager::PollInputDevices) compares
//   +0x170 with the previous frame's copy at +0x70 and makes a ButtonEvent for every key that is down or changed
//   (MCM hotkeys, menus, controls all read those), then copies +0x170 to +0x70. ClearInputState zeroes both.
// - WinProc, WM_CHAR -> BSPCKeyboardDevice::ProcessWinPCCharInput(wParam, lParam) = BSInputEventQueue::AddCharEvent
//   (text fields: console line, search boxes).
// So a key press here is a byte write (as WinProc's), held for a few frames so that a Poll sees it.
namespace
{
	// Address Library ids. NG and AE share the id of a matching function, but not the device manager's global.
	constexpr std::uint64_t kDeviceManagerOG = 1284221;  // BSInputDeviceManager* (WinProc: rcx for QKeyboard)
	constexpr std::uint64_t kDeviceManagerNG = 2694300;  // NG rva 2FF1298 (WinProc sub_BB48C0 + 0x387)
	constexpr std::uint64_t kDeviceManagerAE = 4807767;  // libxse ID::BSInputDeviceManager::Singleton
	constexpr std::uint64_t kCharInputOG = 1293291;      // BSPCKeyboardDevice::ProcessWinPCCharInput
	constexpr std::uint64_t kCharInputNGAE = 2268458;    // NG rva 155ACF0, AE 1674F10

	constexpr std::size_t   kKeyboardDevice = 0x08;      // BSInputDeviceManager::devices[kKeyboard]
	constexpr std::size_t   kDeviceType = 0x08;          // BSInputDevice::deviceType (0 = keyboard)
	constexpr std::size_t   kKeyState = 0x170;           // BSPCKeyboardDevice: current state by virtual key

	constexpr std::uint32_t kDefaultHoldMs = 80;         // several frames even at a low frame rate
	constexpr auto          kTaskTimeout = 5s;

	[[nodiscard]] std::uintptr_t GameAddress([[maybe_unused]] std::uint64_t a_og, [[maybe_unused]] std::uint64_t a_ng,
		[[maybe_unused]] std::uint64_t a_ae)
	{
#ifdef RI_AE
		return REL::ID(a_ae).address();
#else
		return REL::RelocationID(a_og, a_ng).address();
#endif
	}

	// The engine's current key state array, or null while the keyboard device does not exist yet.
	[[nodiscard]] volatile std::uint8_t* KeyState()
	{
		const auto global = reinterpret_cast<std::byte**>(GameAddress(kDeviceManagerOG, kDeviceManagerNG, kDeviceManagerAE));
		const auto manager = global ? *global : nullptr;
		const auto keyboard = manager ? *reinterpret_cast<std::byte**>(manager + kKeyboardDevice) : nullptr;
		if (!keyboard || *reinterpret_cast<const std::int32_t*>(keyboard + kDeviceType) != 0) {
			return nullptr;
		}
		return reinterpret_cast<volatile std::uint8_t*>(keyboard + kKeyState);
	}

	// Keys the current client holds down: released when it disconnects.
	std::mutex              g_heldLock;
	std::set<std::uint8_t>  g_held;

	bool SetKey(std::uint8_t a_vk, bool a_down)
	{
		const auto state = KeyState();
		if (!state) {
			return false;
		}
		state[a_vk] = a_down ? 1 : 0;
		std::lock_guard guard{ g_heldLock };
		if (a_down) {
			g_held.insert(a_vk);
		} else {
			g_held.erase(a_vk);
		}
		return true;
	}

	void ReleaseAll()
	{
		std::set<std::uint8_t> held;
		{
			std::lock_guard guard{ g_heldLock };
			held.swap(g_held);
		}
		if (const auto state = KeyState()) {
			for (const auto vk : held) {
				state[vk] = 0;
			}
		}
		if (!held.empty()) {
			logger::info("released {} held key(s)"sv, held.size());
		}
	}

	// Runs a_fn as an F4SE UI task (main thread, also while menus pause the game) and waits for it.
	template <class F>
	bool OnUI(F a_fn)
	{
		struct Shared
		{
			std::mutex              lock;
			std::condition_variable done;
			bool                    finished{ false };
		};
		const auto shared = std::make_shared<Shared>();
		const auto tasks = F4SE::GetTaskInterface();
		if (!tasks) {
			return false;
		}
		tasks->AddUITask([shared, a_fn]() {
			a_fn();
			{
				std::lock_guard guard{ shared->lock };
				shared->finished = true;
			}
			shared->done.notify_one();
		});
		std::unique_lock guard{ shared->lock };
		return shared->done.wait_for(guard, kTaskTimeout, [&] { return shared->finished; });
	}

	void AddChar(char16_t a_char)
	{
		using func_t = void(void*, std::uint64_t, std::int64_t);
		const auto func = reinterpret_cast<func_t*>(GameAddress(kCharInputOG, kCharInputNGAE, kCharInputNGAE));
		func(nullptr, a_char, 0);  // the device argument is not used: it goes straight to the event queue
	}

	[[nodiscard]] std::optional<std::uint32_t> ParseNumber(std::string_view a_text)
	{
		int base = 10;
		if (a_text.starts_with("0x") || a_text.starts_with("0X")) {
			a_text.remove_prefix(2);
			base = 16;
		}
		std::uint32_t value = 0;
		const auto [end, error] = std::from_chars(a_text.data(), a_text.data() + a_text.size(), value, base);
		if (error != std::errc{} || end != a_text.data() + a_text.size() || a_text.empty()) {
			return std::nullopt;
		}
		return value;
	}

	[[nodiscard]] std::optional<std::uint8_t> ParseKey(std::string_view a_text)
	{
		const auto value = ParseNumber(a_text);
		if (!value || *value == 0 || *value > 0xFF) {
			return std::nullopt;
		}
		return static_cast<std::uint8_t>(*value);
	}

	// Request line: "<verb> <argument>". Replies "ok ..." or "err ...".
	std::string Handle(const std::string& a_line)
	{
		const auto space = a_line.find(' ');
		const auto verb = std::string_view{ a_line }.substr(0, space);
		const auto arg = space == std::string::npos ? std::string{} : a_line.substr(space + 1);

		if (verb == "ping") {
			return std::format("ok {} {}.{}.{} keyboard {}"sv, Version::NAME, Version::MAJOR, Version::MINOR,
				Version::PATCH, KeyState() ? "ready" : "none");
		}
		if (verb == "down" || verb == "up") {
			const auto vk = ParseKey(arg);
			if (!vk) {
				return "err bad virtual key: " + arg;
			}
			return SetKey(*vk, verb == "down") ? "ok" : "err no keyboard device yet";
		}
		if (verb == "key") {
			// key <vk> [hold ms]
			const auto split = arg.find(' ');
			const auto vk = ParseKey(std::string_view{ arg }.substr(0, split));
			const auto hold = split == std::string::npos ? std::optional<std::uint32_t>{ kDefaultHoldMs } :
			                                                ParseNumber(std::string_view{ arg }.substr(split + 1));
			if (!vk || !hold) {
				return "err usage: key <vk> [hold ms]";
			}
			if (!SetKey(*vk, true)) {
				return "err no keyboard device yet";
			}
			RemoteInput::Pipe::Sleep(*hold);
			SetKey(*vk, false);
			return "ok";
		}
		if (verb == "release") {
			ReleaseAll();
			return "ok";
		}
		if (verb == "text") {
			const auto chars = RemoteInput::Pipe::Utf8ToUtf16(arg);
			if (chars.empty()) {
				return "err empty or invalid UTF-8 text";
			}
			const bool done = OnUI([chars] {
				for (const auto ch : chars) {
					AddChar(ch);
				}
			});
			return done ? std::format("ok {} char(s)"sv, chars.size()) : "err the game did not run the UI task (5 s)"s;
		}
		if (verb == "cmd") {
			if (arg.empty()) {
				return "err usage: cmd <console command>";
			}
			logger::info("cmd: {}"sv, arg);
			const bool done = OnUI([arg] { RE::Console::ExecuteCommand(arg.c_str()); });
			return done ? "ok"s : "err the game did not run the UI task (5 s)"s;
		}
		return "err unknown request (ping, down, up, key, release, text, cmd): " + std::string{ verb };
	}
}

extern "C" DLLEXPORT constinit auto F4SEPlugin_Version = []() noexcept {
	F4SE::PluginVersionData data{};
	data.PluginName(Version::NAME);
	data.PluginVersion({ Version::MAJOR, Version::MINOR, Version::PATCH, 0 });
	data.AuthorName("victor-ai-mods"sv);
	data.UsesAddressLibrary(true);
	data.UsesSigScanning(false);
	data.IsLayoutDependent(true);
	data.HasNoStructUse(false);
#ifdef RI_AE
	data.CompatibleVersions({ F4SE::RUNTIME_LATEST });
#else
	data.CompatibleVersions({ F4SE::RUNTIME_1_10_984 });
#endif
	return data;
}();

#ifndef RI_AE
// Old-gen F4SE (0.6.x, game 1.10.163) calls Query; next-gen F4SE reads F4SEPlugin_Version.
extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Query(const F4SE::QueryInterface* a_f4se, F4SE::PluginInfo* a_info)
{
	a_info->infoVersion = F4SE::PluginInfo::kVersion;
	a_info->name = Version::NAME.data();
	a_info->version = Version::MAJOR;
	return !a_f4se->IsEditor() && a_f4se->RuntimeVersion() == F4SE::RUNTIME_1_10_163;
}
#endif

extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se)
{
	F4SE::Init(a_f4se);
	const auto runtime = a_f4se->RuntimeVersion();
	logger::info("{} {}.{}.{}: game runtime {}, F4SE {}"sv, Version::NAME, Version::MAJOR, Version::MINOR, Version::PATCH,
		runtime.string(), a_f4se->F4SEVersion().string());
#ifndef RI_AE
	if (runtime != F4SE::RUNTIME_1_10_163 && runtime != F4SE::RUNTIME_1_10_984) {
		logger::info("this DLL is for 1.10.163 and 1.10.984 only, not started"sv);
		return true;
	}
#endif
	RemoteInput::Pipe::Start(Handle, ReleaseAll);
	logger::info("listening on {}"sv, RemoteInput::Pipe::Name());
	return true;
}
