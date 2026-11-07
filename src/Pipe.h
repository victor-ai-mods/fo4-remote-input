#pragma once

#include <cstdint>
#include <functional>
#include <string>

// Windows side of the plugin, in its own translation unit (no PCH): <Windows.h> stays away from CommonLibF4.
namespace RemoteInput::Pipe
{
	// One request line (no line end) of connection a_client -> one reply line. Called on that connection's thread.
	using Handler = std::function<std::string(std::uint64_t a_client, const std::string& a_line)>;
	// Called on the connection's thread when that client disconnects (release what it still holds).
	using Disconnect = std::function<void(std::uint64_t a_client)>;

	// \\.\pipe\fo4ri-<process id>: local clients only, any number at a time (a thread each); a client may send
	// many lines.
	[[nodiscard]] std::string Name();

	// Serves the pipe for the rest of the game session.
	void Start(Handler a_handler, Disconnect a_disconnect);

	void Sleep(std::uint32_t a_milliseconds);

	// UTF-8 -> UTF-16 code units (what WM_CHAR carries); empty on invalid input.
	[[nodiscard]] std::u16string Utf8ToUtf16(const std::string& a_text);

	// An int from RemoteInput.ini next to the DLL ([General] a_key), a_default without the file or the key.
	[[nodiscard]] int IniInt(const char* a_key, int a_default);

	// True if the environment of the game has a_name=1 (set by tools\launch.py; MO2 passes it on to the game).
	[[nodiscard]] bool EnvFlag(const char* a_name);

	// Start in the background: the window that is in front now (the one the game was started from) gets the focus
	// back whenever the game's window takes it, from the moment that window appears until StopKeepingInBackground's
	// deadline or a_maxSeconds. The game window stays open behind it (not minimized: a minimized game draws nothing).
	void KeepInBackground(std::uint32_t a_maxSeconds, std::function<void(const std::string&)> a_log);

	// Ends KeepInBackground a_seconds from now (called after the first save load).
	void StopKeepingInBackground(std::uint32_t a_seconds);
}
