#include "common/logging/log.h"

#include "common/emulatorConfig.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <memory>
#include <spdlog/logger.h>
#include <spdlog/pattern_formatter.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_sinks.h>
#include <vector>

namespace Log {

static bool g_initialized = false;
static bool g_console     = false;
// Null when silent. Only Initialize sets it, before other threads start. Never destroyed, since
// threads keep logging while exit runs static destructors.
static spdlog::logger* g_logger = nullptr;

static void WriteStdout(std::string_view text, fmt::text_style style) {
	if (style == fmt::text_style {}) {
		std::fwrite(text.data(), 1, text.size(), stdout);
	} else {
		fmt::print(stdout, style, "{}", text);
	}
	std::fflush(stdout);
}

void Initialize() {
	g_initialized        = true;
	const auto direction = Config::GetPrintfDirection();
	const auto path = std::filesystem::temp_directory_path() / "sillicene" / "logs" / "sillicene.log";
	g_console      = direction == Config::LogDirection::Console;
	delete g_logger;
	g_logger = nullptr;

	std::filesystem::create_directories(path.parent_path());
	const bool truncate = std::getenv(RelaunchedVariable) == nullptr;
	std::vector<spdlog::sink_ptr> sinks;
	sinks.push_back(std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.native(), truncate));
	if (g_console) sinks.push_back(std::make_shared<spdlog::sinks::stdout_sink_mt>());
	for (const auto& sink: sinks) {
		sink->set_formatter(std::make_unique<spdlog::pattern_formatter>(
		    "%v", spdlog::pattern_time_type::local, ""));
	}
	g_logger = new spdlog::logger("sillicene", sinks.begin(), sinks.end());
}

void Flush() {
	if (g_logger != nullptr) {
		g_logger->flush();
	}
}

bool IsSilent() {
	// Before Initialize the text goes to stdout.
	return g_initialized && g_logger == nullptr;
}

namespace {

constexpr size_t RECENT_LINE_COUNT = 64;
std::mutex       g_recent_mutex;
std::string      g_recent_lines[RECENT_LINE_COUNT];
size_t           g_recent_next  = 0;
size_t           g_recent_total = 0;

// Keeps the tail the overlay shows, even while the log itself goes to a file or nowhere.
void RememberLine(std::string_view text) {
	while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
		text.remove_suffix(1);
	}
	if (text.empty()) {
		return;
	}
	std::scoped_lock lock(g_recent_mutex);
	g_recent_lines[g_recent_next].assign(text);
	g_recent_next = (g_recent_next + 1) % RECENT_LINE_COUNT;
	g_recent_total++;
}

} // namespace

std::vector<std::string> RecentLines(size_t max_count) {
	std::scoped_lock         lock(g_recent_mutex);
	const auto               count = std::min({max_count, g_recent_total, RECENT_LINE_COUNT});
	std::vector<std::string> lines;
	lines.reserve(count);
	for (size_t i = count; i > 0; i--) {
		lines.push_back(g_recent_lines[(g_recent_next + RECENT_LINE_COUNT - i) % RECENT_LINE_COUNT]);
	}
	return lines;
}

void Write(fmt::text_style style, std::string_view text) {
	RememberLine(text);
	if (!g_initialized) {
		WriteStdout(text, style);
		return;
	}
	if (g_logger == nullptr) {
		return;
	}
	if (g_console && style != fmt::text_style {}) {
		fmt::memory_buffer styled;
		fmt::format_to(std::back_inserter(styled), style, "{}", text);
		g_logger->log(spdlog::level::info, spdlog::string_view_t(styled.data(), styled.size()));
	} else {
		g_logger->log(spdlog::level::info, spdlog::string_view_t(text.data(), text.size()));
	}
}

void WriteToConsoleAndLog(std::string_view text) {
	if (g_initialized && !g_console) {
		WriteStdout(text, {});
	}
	Write({}, text);
	Flush();
}

} // namespace Log
