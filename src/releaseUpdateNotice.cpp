#include "cmake_config.h"

#include <windows.h>
#include <winhttp.h>
#include <nlohmann/json.hpp>

#include <charconv>
#include <cstdio>
#include <string>
#include <string_view>

namespace {
struct HttpHandle {
	HINTERNET value;
	~HttpHandle() { if (value) WinHttpCloseHandle(value); }
};

unsigned long long BuildNumber(std::string_view tag) {
	if (!tag.starts_with("sillicene-") || tag.size() < 20 || tag[18] != '.') return 0;
	for (char c : tag.substr(10, 8)) if (c < '0' || c > '9') return 0;
	tag.remove_prefix(19);
	unsigned long long number = 0;
	const auto [end, error] = std::from_chars(tag.data(), tag.data() + tag.size(), number);
	return error == std::errc{} && end == tag.data() + tag.size() ? number : 0;
}
}

void CheckForReleaseUpdate() {
#if defined(NDEBUG) && defined(KYTY_OFFICIAL_BUILD)
	const auto current = BuildNumber(KYTY_RELEASE_TAG);
	if (!current) return;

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
	if (BuildNumber(tag) > current) {
		std::printf("Update available: %s (current: %s)\nDownload manually: https://github.com/linoreal/sillicene/releases/latest\n",
		            tag.c_str(), KYTY_RELEASE_TAG);
	}
#endif
}
