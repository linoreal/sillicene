#pragma once

#include "common/common.h"

#if KYTY_PLATFORM == KYTY_PLATFORM_WINDOWS
#include "cmake_config.h"
#include "kytyBuildNumber.h"
#include <windows.h>
#include <nlohmann/json.hpp>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#endif

namespace Common {

class DiscordPresence {
public:
	explicit DiscordPresence(bool enabled, std::string game_name) {
#if KYTY_PLATFORM == KYTY_PLATFORM_WINDOWS
		if (enabled) worker = std::jthread([name = std::move(game_name)](std::stop_token stop) {
			Run(stop, name);
		});
#else
		(void)enabled;
		(void)game_name;
#endif
	}

private:
#if KYTY_PLATFORM == KYTY_PLATFORM_WINDOWS
	using Json = nlohmann::json;
	struct Header {
		std::uint32_t opcode;
		std::uint32_t size;
	};
	std::jthread worker;

	static bool Send(HANDLE pipe, std::uint32_t opcode, const std::string& payload) {
		const Header header {opcode, static_cast<std::uint32_t>(payload.size())};
		std::string frame(sizeof(header), '\0');
		std::memcpy(frame.data(), &header, sizeof(header));
		frame += payload;
		DWORD written = 0;
		return WriteFile(pipe, frame.data(), static_cast<DWORD>(frame.size()), &written,
		                 nullptr) && written == frame.size();
	}

	static bool Activity(HANDLE pipe, const char* nonce, const Json& activity) {
		return Send(pipe, 1, Json{{"cmd", "SET_ACTIVITY"}, {"nonce", nonce},
		                          {"args", {{"pid", GetCurrentProcessId()},
		                                    {"activity", activity}}}}.dump());
	}

	static void Run(std::stop_token stop, const std::string& game_name) {
		using namespace std::chrono_literals;
		const auto started = std::chrono::duration_cast<std::chrono::seconds>(
		    std::chrono::system_clock::now().time_since_epoch()).count();
		const Json activity = {{"name", game_name.empty() ? "PlayStation 5 game" : game_name},
	                       {"details", "with sillicene"},
	                       {"state", "v" KYTY_VERSION "." KYTY_BUILD_NUMBER},
	                       {"assets", {{"large_image", "gtavi"},
	                                   {"small_image", "2026-11-sillicene"}}},
		                       {"timestamps", {{"start", started}}}};
		for (int index = 0; index < 10 && !stop.stop_requested(); ++index) {
			const auto path = R"(\\.\pipe\discord-ipc-)" + std::to_string(index);
			const auto pipe = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE,
			                              0, nullptr, OPEN_EXISTING, 0, nullptr);
			if (pipe == INVALID_HANDLE_VALUE) continue;
			DWORD mode = PIPE_READMODE_BYTE | PIPE_NOWAIT;
			if (SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr) &&
			    Send(pipe, 0, R"({"v":1,"client_id":"1574587534804263015"})")) {
				const auto deadline = std::chrono::steady_clock::now() + 2s;
				bool published = false;
				while (!stop.stop_requested()) {
					Header header {};
					DWORD peeked = 0, available = 0;
					if (!PeekNamedPipe(pipe, &header, sizeof(header), &peeked, &available, nullptr)) break;
					if (header.size > 64 * 1024) break;
					if (peeked == sizeof(header) && available >= sizeof(header) + header.size) {
						std::string frame(sizeof(header) + header.size, '\0');
						DWORD read = 0;
						if (!ReadFile(pipe, frame.data(), static_cast<DWORD>(frame.size()), &read,
						              nullptr) || read != frame.size()) break;
						const auto payload = frame.substr(sizeof(header));
						if (header.opcode == 2) break;
						if (header.opcode == 3 && !Send(pipe, 4, payload)) break;
						if (!published && header.opcode == 1) {
							const auto message = Json::parse(payload, nullptr, false);
							if (message.contains("evt") && message["evt"] == "READY") {
								published = Activity(pipe, "publish", activity);
							}
						}
					}
					if (!published && std::chrono::steady_clock::now() >= deadline) break;
					std::this_thread::sleep_for(50ms);
				}
				if (published) Activity(pipe, "clear", nullptr);
			}
			CloseHandle(pipe);
			if (stop.stop_requested()) return;
		}
	}
#endif
};

} // namespace Common
