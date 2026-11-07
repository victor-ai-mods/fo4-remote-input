#pragma once

#include <cstdint>
#include <functional>
#include <string>

// Windows side of the plugin, in its own translation unit (no PCH): <Windows.h> stays away from CommonLibF4.
namespace RemoteInput::Pipe
{
	// One request line (no line end) -> one reply line. Called on the pipe thread.
	using Handler = std::function<std::string(const std::string& a_line)>;
	// Called on the pipe thread when a client disconnects (release what it still holds).
	using Disconnect = std::function<void()>;

	// \\.\pipe\fo4ri-<process id>: local clients only, one at a time; a client may send many lines.
	[[nodiscard]] std::string Name();

	// Serves the pipe on a thread of its own for the rest of the game session.
	void Start(Handler a_handler, Disconnect a_disconnect);

	void Sleep(std::uint32_t a_milliseconds);

	// UTF-8 -> UTF-16 code units (what WM_CHAR carries); empty on invalid input.
	[[nodiscard]] std::u16string Utf8ToUtf16(const std::string& a_text);
}
