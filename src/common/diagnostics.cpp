#include "common/diagnostics.h"

#include "common/logging/log.h"

#include <algorithm>
#include <chrono>
#include <fmt/format.h>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

namespace Common::Diagnostics {
namespace {

// A broken run can record the same failure once per draw; keep the report readable.
constexpr size_t kMaxEntries = 512;
constexpr size_t kLogTailLines = 40;

using Clock = std::chrono::steady_clock;

Clock::time_point StartTime() {
	static const auto start = Clock::now();
	return start;
}

uint64_t NowMs() {
	return static_cast<uint64_t>(
	    std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - StartTime()).count());
}

struct Registry {
	std::mutex          mutex;
	std::string         version;
	std::string         build;
	std::string         title_id;
	std::string         game_name;
	std::vector<Stage>  stages;
	std::vector<Entry>  entries;
	std::optional<Memory> memory;
	std::filesystem::path json_path;
	bool                  console_echo = true;
	size_t                dropped      = 0;
};

Registry& Get() {
	static Registry registry;
	return registry;
}

const char* StatusName(Status status) {
	switch (status) {
		case Status::Ok: return "ok";
		case Status::Degraded: return "degraded";
		case Status::Unavailable: return "unavailable";
		case Status::Failed: return "failed";
	}
	return "unknown";
}

std::string FormatBytes(std::optional<uint64_t> bytes) {
	if (!bytes.has_value()) {
		return "unavailable";
	}
	const double gib = static_cast<double>(*bytes) / (1024.0 * 1024.0 * 1024.0);
	return fmt::format("{:.2f} GiB", gib);
}

std::string FormatMemoryLine(const Memory& memory) {
	std::string line = fmt::format("process {} (virtual {})", FormatBytes(memory.process_working_set),
	                               FormatBytes(memory.process_virtual));
	line += fmt::format(", system {} of {} free", FormatBytes(memory.system_available),
	                    FormatBytes(memory.system_total));
	if (memory.gpu_used.has_value() || memory.gpu_budget.has_value()) {
		line += fmt::format(", VRAM {} of {}", FormatBytes(memory.gpu_used),
		                    FormatBytes(memory.gpu_budget));
	}
	return line;
}

void AppendJsonString(std::string& out, std::string_view text) {
	out.push_back('"');
	for (const char character: text) {
		const auto byte = static_cast<unsigned char>(character);
		switch (character) {
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\b': out += "\\b"; break;
			case '\f': out += "\\f"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if (byte < 0x20) {
					out += fmt::format("\\u{:04x}", byte);
				} else {
					out.push_back(character);
				}
		}
	}
	out.push_back('"');
}

void AppendJsonOptionalBytes(std::string& out, std::string_view name,
                             std::optional<uint64_t> value) {
	out += fmt::format("\"{}\":", name);
	if (value.has_value()) {
		out += fmt::format("{}", *value);
	} else {
		out += "null";
	}
}

} // namespace

void Reset() {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);
	registry.version.clear();
	registry.build.clear();
	registry.title_id.clear();
	registry.game_name.clear();
	registry.stages.clear();
	registry.entries.clear();
	registry.memory.reset();
	registry.json_path.clear();
	registry.console_echo = true;
	registry.dropped      = 0;
}

void SetContext(std::string_view version, std::string_view build, std::string_view title_id,
                std::string_view game_name) {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);
	registry.version   = version;
	registry.build     = build;
	registry.title_id  = title_id;
	registry.game_name = game_name;
}

void RecordStage(std::string_view name, Status status, double duration_ms, std::string message) {
	bool        echo = false;
	std::string line;
	{
		auto&            registry = Get();
		std::scoped_lock lock(registry.mutex);
		registry.stages.push_back(
		    Stage {.name = std::string(name), .status = status, .duration_ms = duration_ms,
		           .message = std::move(message)});
		if (registry.console_echo && status != Status::Ok) {
			echo = true;
			line = fmt::format("[diagnostics] stage {} {}: {:.1f} ms\n", name, StatusName(status),
			                   duration_ms);
		}
	}
	if (echo) {
		Log::WriteToConsoleAndLog(line);
	}
}

void Record(std::string_view component, Status status, std::string message, std::string detail) {
	bool        echo = false;
	std::string line;
	{
		auto&            registry = Get();
		std::scoped_lock lock(registry.mutex);
		if (registry.entries.size() >= kMaxEntries) {
			registry.dropped++;
		} else {
			registry.entries.push_back(Entry {.status = status,
			                                  .component = std::string(component),
			                                  .message = message,
			                                  .detail = std::move(detail),
			                                  .time_ms = NowMs()});
		}
		if (registry.console_echo && status != Status::Ok) {
			echo = true;
			line = fmt::format("[diagnostics] {} {}: {}\n", StatusName(status), component, message);
		}
	}
	if (echo) {
		Log::WriteToConsoleAndLog(line);
	}
}

void RecordException(std::string_view component, std::string_view what) {
	Record(component, Status::Failed, std::string(what));
}

void RecordGraphicsFailure(std::string_view operation, std::string_view detail) {
	Record("Graphics", Status::Failed, std::string(operation), std::string(detail));
}

void RecordMemory(const Memory& memory) {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);
	registry.memory = memory;
}

void SetConsoleEcho(bool enabled) {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);
	registry.console_echo = enabled;
}

size_t EntryCount() {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);
	return registry.entries.size();
}

size_t FailureCount() {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);
	return static_cast<size_t>(std::ranges::count_if(
	    registry.entries, [](const Entry& entry) { return entry.status == Status::Failed; }));
}

bool HasFailures() {
	return FailureCount() != 0;
}

size_t DroppedCount() {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);
	return registry.dropped;
}

std::string FormatText() {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);

	std::string out = "--- Diagnostics ---\n";
	std::string identity;
	if (!registry.version.empty()) {
		identity = registry.version;
	}
	if (!registry.build.empty()) {
		identity += (identity.empty() ? "" : " ") + registry.build;
	}
	if (!registry.title_id.empty()) {
		identity += (identity.empty() ? "" : ", ") + fmt::format("title {}", registry.title_id);
	}
	if (!registry.game_name.empty()) {
		identity += fmt::format(" \"{}\"", registry.game_name);
	}
	if (identity.empty()) {
		identity = "unknown build";
	}
	out += fmt::format("{}, {} ms since start\n", identity, NowMs());

	if (!registry.stages.empty()) {
		out += "\nStartup stages:\n";
		for (const auto& stage: registry.stages) {
			out += fmt::format("  {:<24} {:<12} {:8.2f} ms", stage.name, StatusName(stage.status),
			                   stage.duration_ms);
			if (!stage.message.empty()) {
				out += "  " + stage.message;
			}
			out += '\n';
		}
	}

	if (!registry.entries.empty()) {
		out += "\nComponents:\n";
		for (const auto& entry: registry.entries) {
			out += fmt::format("  [{:<11}] {}: {}\n", StatusName(entry.status), entry.component,
			                   entry.message);
			if (!entry.detail.empty()) {
				out += "                " + entry.detail + '\n';
			}
		}
	}

	if (registry.dropped != 0) {
		out += fmt::format("\n{} entries dropped after the {} entry cap\n", registry.dropped,
		                   kMaxEntries);
	}

	out += fmt::format("\nFailures: {}\n", static_cast<size_t>(std::ranges::count_if(
	                                           registry.entries, [](const Entry& entry) {
		                                           return entry.status == Status::Failed;
	                                           })));
	if (registry.memory.has_value()) {
		out += "Memory: " + FormatMemoryLine(*registry.memory) + '\n';
	}
	return out;
}

std::string FormatJson() {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);

	std::string out = "{\n";
	out += "  \"version\":";
	AppendJsonString(out, registry.version);
	out += ",\n  \"build\":";
	AppendJsonString(out, registry.build);
	out += ",\n  \"title_id\":";
	AppendJsonString(out, registry.title_id);
	out += ",\n  \"game\":";
	AppendJsonString(out, registry.game_name);
	out += fmt::format(",\n  \"uptime_ms\":{},\n  \"dropped\":{},\n", NowMs(), registry.dropped);

	out += "  \"stages\":[";
	for (size_t i = 0; i < registry.stages.size(); i++) {
		const auto& stage = registry.stages[i];
		out += i == 0 ? "\n" : ",\n";
		out += "    {\"name\":";
		AppendJsonString(out, stage.name);
		out += ",\"status\":";
		AppendJsonString(out, StatusName(stage.status));
		out += fmt::format(",\"duration_ms\":{:.2f},\"message\":", stage.duration_ms);
		AppendJsonString(out, stage.message);
		out += '}';
	}
	out += registry.stages.empty() ? "],\n" : "\n  ],\n";

	out += "  \"entries\":[";
	for (size_t i = 0; i < registry.entries.size(); i++) {
		const auto& entry = registry.entries[i];
		out += i == 0 ? "\n" : ",\n";
		out += fmt::format("    {{\"time_ms\":{},\"status\":", entry.time_ms);
		AppendJsonString(out, StatusName(entry.status));
		out += ",\"component\":";
		AppendJsonString(out, entry.component);
		out += ",\"message\":";
		AppendJsonString(out, entry.message);
		out += ",\"detail\":";
		AppendJsonString(out, entry.detail);
		out += '}';
	}
	out += registry.entries.empty() ? "],\n" : "\n  ],\n";

	out += "  \"memory\":{";
	const auto& memory = registry.memory;
	if (memory.has_value()) {
		AppendJsonOptionalBytes(out, "process_working_set", memory->process_working_set);
		out += ',';
		AppendJsonOptionalBytes(out, "process_virtual", memory->process_virtual);
		out += ',';
		AppendJsonOptionalBytes(out, "system_total", memory->system_total);
		out += ',';
		AppendJsonOptionalBytes(out, "system_available", memory->system_available);
		out += ',';
		AppendJsonOptionalBytes(out, "gpu_used", memory->gpu_used);
		out += ',';
		AppendJsonOptionalBytes(out, "gpu_budget", memory->gpu_budget);
	}
	out += "}\n}\n";
	return out;
}

void SetJsonPath(const std::filesystem::path& path) {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);
	registry.json_path = path;
}

bool HasJsonPath() {
	auto& registry = Get();
	std::scoped_lock lock(registry.mutex);
	return !registry.json_path.empty();
}

bool WriteReport() {
	std::string text = FormatText();
	const auto  lines = Log::RecentLines(kLogTailLines);
	if (!lines.empty()) {
		text += "\n--- Recent log ---\n";
		for (const auto& line: lines) {
			text += line;
			if (line.empty() || line.back() != '\n') {
				text += '\n';
			}
		}
	}
	Log::WriteToConsoleAndLog(text);

	std::filesystem::path path;
	{
		auto&            registry = Get();
		std::scoped_lock lock(registry.mutex);
		path = registry.json_path;
	}
	if (path.empty()) {
		return false;
	}
	std::error_code error;
	if (path.has_parent_path()) {
		std::filesystem::create_directories(path.parent_path(), error);
	}
	std::ofstream file(path, std::ios::binary | std::ios::trunc);
	if (!file) {
		Log::WriteToConsoleAndLog(
		    fmt::format("[diagnostics] cannot write {}: open failed\n", path.string()));
		return false;
	}
	const auto json = FormatJson();
	file.write(json.data(), static_cast<std::streamsize>(json.size()));
	if (!file) {
		Log::WriteToConsoleAndLog(
		    fmt::format("[diagnostics] cannot write {}: write failed\n", path.string()));
		return false;
	}
	return true;
}

} // namespace Common::Diagnostics
