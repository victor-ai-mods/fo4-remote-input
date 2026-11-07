#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <format>
#include <string>
#include <thread>

#include "Pipe.h"

namespace RemoteInput::Pipe
{
	namespace
	{
		constexpr DWORD kBufferSize = 4096;
		constexpr std::size_t kMaxLine = 64 * 1024;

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
		void Session(HANDLE a_pipe, const Handler& a_handler)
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
					if (!WriteAll(a_pipe, a_handler(line) + "\n")) {
						return;
					}
				}
				if (pending.size() > kMaxLine) {
					WriteAll(a_pipe, "err line too long\n");
					return;
				}
			}
		}

		void Serve(Handler a_handler, Disconnect a_disconnect)
		{
			const auto name = Name();
			for (;;) {
				const auto pipe = ::CreateNamedPipeA(name.c_str(), PIPE_ACCESS_DUPLEX,
					PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, kBufferSize,
					kBufferSize, 0, nullptr);
				if (pipe == INVALID_HANDLE_VALUE) {
					::Sleep(1000);
					continue;
				}
				if (::ConnectNamedPipe(pipe, nullptr) || ::GetLastError() == ERROR_PIPE_CONNECTED) {
					Session(pipe, a_handler);
					a_disconnect();
				}
				::FlushFileBuffers(pipe);
				::DisconnectNamedPipe(pipe);
				::CloseHandle(pipe);
			}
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
