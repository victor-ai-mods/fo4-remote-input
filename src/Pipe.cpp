#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <atomic>
#include <format>
#include <string>
#include <thread>

#include "Pipe.h"

namespace RemoteInput::Pipe
{
	namespace
	{
		constexpr DWORD       kBufferSize = 4096;
		constexpr std::size_t kMaxLine = 64 * 1024;

		std::atomic<std::uint64_t> g_nextClient{ 1 };
		std::atomic<ULONGLONG>     g_backgroundUntil{ ~0ull };  // tick count; ~0 = until the max

		bool WriteAll(HANDLE a_pipe, const std::string& a_text)
		{
			std::size_t done = 0;
			while (done < a_text.size()) {
				DWORD written = 0;
				if (!::WriteFile(a_pipe, a_text.data() + done, static_cast<DWORD>(a_text.size() - done), &written, nullptr)) {
					return false;
				}
				done += written;
			}
			return true;
		}

		// Reads lines until the client closes its end; every line gets one reply line.
		void Session(HANDLE a_pipe, std::uint64_t a_client, const Handler& a_handler)
		{
			std::string pending;
			char        buffer[kBufferSize];
			for (;;) {
				DWORD read = 0;
				if (!::ReadFile(a_pipe, buffer, sizeof(buffer), &read, nullptr) || read == 0) {
					return;
				}
				pending.append(buffer, read);
				for (auto end = pending.find('\n'); end != std::string::npos; end = pending.find('\n')) {
					auto line = pending.substr(0, end);
					pending.erase(0, end + 1);
					if (!line.empty() && line.back() == '\r') {
						line.pop_back();
					}
					if (!WriteAll(a_pipe, a_handler(a_client, line) + "\n")) {
						return;
					}
				}
				if (pending.size() > kMaxLine) {
					WriteAll(a_pipe, "err line too long\n");
					return;
				}
			}
		}

		// One pipe instance waits for the next client; a connected one is served on a thread of its own.
		void Serve(Handler a_handler, Disconnect a_disconnect)
		{
			const auto name = Name();
			for (;;) {
				const auto pipe = ::CreateNamedPipeA(name.c_str(), PIPE_ACCESS_DUPLEX,
					PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, PIPE_UNLIMITED_INSTANCES,
					kBufferSize, kBufferSize, 0, nullptr);
				if (pipe == INVALID_HANDLE_VALUE) {
					::Sleep(1000);
					continue;
				}
				if (!::ConnectNamedPipe(pipe, nullptr) && ::GetLastError() != ERROR_PIPE_CONNECTED) {
					::CloseHandle(pipe);
					continue;
				}
				const auto client = g_nextClient.fetch_add(1);
				std::thread([pipe, client, a_handler, a_disconnect] {
					Session(pipe, client, a_handler);
					a_disconnect(client);
					::FlushFileBuffers(pipe);
					::DisconnectNamedPipe(pipe);
					::CloseHandle(pipe);
				}).detach();
			}
		}

		// The game's main window: a visible top-level window of this process without an owner.
		HWND OwnMainWindow()
		{
			struct Search
			{
				DWORD pid;
				HWND  found;
			} search{ ::GetCurrentProcessId(), nullptr };
			::EnumWindows(
				[](HWND a_window, LPARAM a_param) -> BOOL {
					auto& s = *reinterpret_cast<Search*>(a_param);
					DWORD pid = 0;
					::GetWindowThreadProcessId(a_window, &pid);
					if (pid == s.pid && ::IsWindowVisible(a_window) && !::GetWindow(a_window, GW_OWNER)) {
						s.found = a_window;
						return FALSE;
					}
					return TRUE;
				},
				reinterpret_cast<LPARAM>(&search));
			return search.found;
		}
	}

	std::string Name()
	{
		return std::format("\\\\.\\pipe\\fo4ri-{}", ::GetCurrentProcessId());
	}

	void Start(Handler a_handler, Disconnect a_disconnect)
	{
		std::thread(Serve, std::move(a_handler), std::move(a_disconnect)).detach();
	}

	void Sleep(std::uint32_t a_milliseconds)
	{
		::Sleep(a_milliseconds);
	}

	int IniInt(const char* a_key, int a_default)
	{
		HMODULE self = nullptr;
		::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCSTR>(&IniInt), &self);
		char path[MAX_PATH]{};
		if (!self || !::GetModuleFileNameA(self, path, MAX_PATH)) {
			return a_default;
		}
		std::string ini = path;
		const auto  dot = ini.find_last_of('.');
		ini = (dot == std::string::npos ? ini : ini.substr(0, dot)) + ".ini";
		return static_cast<int>(::GetPrivateProfileIntA("General", a_key, a_default, ini.c_str()));
	}

	bool EnvFlag(const char* a_name)
	{
		char value[8]{};
		const auto size = ::GetEnvironmentVariableA(a_name, value, sizeof(value));
		return size == 1 && value[0] == '1';
	}

	void KeepInBackground(std::uint32_t a_maxSeconds, std::function<void(const std::string&)> a_log)
	{
		const auto previous = ::GetForegroundWindow();
		DWORD      previousPid = 0;
		::GetWindowThreadProcessId(previous, &previousPid);
		if (!previous || previousPid == ::GetCurrentProcessId()) {
			a_log("start in background: no other window in front at start, nothing to give the focus back to");
			return;
		}
		std::thread([previous, a_maxSeconds, log = std::move(a_log)] {
			HWND game = nullptr;
			for (int i = 0; i < 2400 && !game; ++i) {  // the window comes a few seconds after the plugins load
				game = OwnMainWindow();
				if (!game) {
					::Sleep(50);
				}
			}
			if (!game) {
				log("start in background: the game window did not appear in 120 s");
				return;
			}
			const auto start = ::GetTickCount64();
			const auto max = start + a_maxSeconds * 1000ull;
			int        returned = 0;
			for (;;) {
				const auto now = ::GetTickCount64();
				if (now >= max || now >= g_backgroundUntil.load() || !::IsWindow(previous)) {
					break;
				}
				if (::GetForegroundWindow() == game) {
					// The game is the foreground process now, so it may hand the foreground on.
					if (::SetForegroundWindow(previous)) {
						++returned;
					}
				}
				::Sleep(10);
			}
			log(std::format("start in background: ended after {:.0f} s, the focus given back {} time(s)",
				(::GetTickCount64() - start) / 1000.0, returned));
		}).detach();
	}

	void StopKeepingInBackground(std::uint32_t a_seconds)
	{
		auto       current = g_backgroundUntil.load();
		const auto until = ::GetTickCount64() + a_seconds * 1000ull;
		while (until < current && !g_backgroundUntil.compare_exchange_weak(current, until)) {
		}
	}

	std::u16string Utf8ToUtf16(const std::string& a_text)
	{
		if (a_text.empty()) {
			return {};
		}
		const auto size = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, a_text.data(), static_cast<int>(a_text.size()), nullptr, 0);
		if (size <= 0) {
			return {};
		}
		std::u16string result(static_cast<std::size_t>(size), u'\0');
		::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, a_text.data(), static_cast<int>(a_text.size()),
			reinterpret_cast<wchar_t*>(result.data()), size);
		return result;
	}
}
