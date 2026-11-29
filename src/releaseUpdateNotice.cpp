#include "cmake_config.h"

#include <windows.h>
#include <winhttp.h>
#include <nlohmann/json.hpp>

#include <array>
#include <charconv>
#include <cstdio>
#include <string>
#include <string_view>

namespace {
struct HttpHandle {
	HINTERNET value;
	~HttpHandle() { if (value) WinHttpCloseHandle(value); }
};

bool ParseVersion(std::string_view tag, std::array<unsigned long long, 3>& version) {
	if (tag.starts_with("v")) tag.remove_prefix(1);
	if (const auto metadata = tag.find('+'); metadata != std::string_view::npos) tag = tag.substr(0, metadata);
	for (std::size_t i = 0; i < version.size(); ++i) {
		const auto dot = tag.find('.');
		if ((i < version.size() - 1) != (dot != std::string_view::npos)) return false;
		const auto part = tag.substr(0, dot);
		if (part.empty()) return false;
		const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), version[i]);
		if (error != std::errc{} || end != part.data() + part.size()) return false;
		if (dot != std::string_view::npos) tag.remove_prefix(dot + 1);
	}
	return true;
}
}

void CheckForReleaseUpdate() {
#if defined(NDEBUG) && defined(KYTY_OFFICIAL_BUILD)
	std::array<unsigned long long, 3> current{};
	if (!ParseVersion(KYTY_RELEASE_TAG, current)) return;

	HttpHandle session{WinHttpOpen(L"sillicene-update-check/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
	                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
	if (!session.value || !WinHttpSetTimeouts(session.value, 3000, 3000, 3000, 3000)) return;
	HttpHandle connection{WinHttpConnect(session.value, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0)};
	if (!connection.value) return;
	HttpHandle request{WinHttpOpenRequest(connection.value, L"GET", L"/repos/linoreal/sillicene/releases/latest",
	                                     nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
	if (!request.value) return;
	DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
	if (!WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects))) return;
	if (!WinHttpSendRequest(request.value, L"Accept: application/vnd.github+json\r\n", DWORD(-1),
	                        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
	    !WinHttpReceiveResponse(request.value, nullptr)) return;
	DWORD status = 0, size = sizeof(status);
	if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
	                         WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) || status != 200) return;
	std::string body;
	char buffer[8192];
	for (;;) {
		DWORD read = 0;
		if (!WinHttpReadData(request.value, buffer, sizeof(buffer), &read)) return;
		if (!read) break;
		if (body.size() + read > 2 * 1024 * 1024) return;
		body.append(buffer, read);
	}
	const auto json = nlohmann::json::parse(body, nullptr, false);
	if (!json.is_object() || !json.contains("tag_name") || !json["tag_name"].is_string()) return;
	const auto tag = json["tag_name"].get<std::string>();
	std::array<unsigned long long, 3> latest{};
	if (ParseVersion(tag, latest) && latest > current) {
		std::printf("Update available: %s (current: %s)\nDownload manually: https://github.com/linoreal/sillicene/releases/latest\n",
		            tag.c_str(), KYTY_RELEASE_TAG);
	}
#endif
}
