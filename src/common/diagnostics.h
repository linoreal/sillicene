#ifndef KYTY_COMMON_DIAGNOSTICS_H_
#define KYTY_COMMON_DIAGNOSTICS_H_

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace Common::Diagnostics {

// How a component or stage ended. A failure is reported, not thrown: the report is the point.
enum class Status { Ok, Degraded, Unavailable, Failed };

struct Entry {
	Status      status = Status::Ok;
	std::string component;
	std::string message;
	std::string detail;
	uint64_t    time_ms = 0;
};

struct Stage {
	std::string name;
	Status      status      = Status::Ok;
	double      duration_ms = 0.0;
	std::string message;
};

// Sampled once after startup. Missing values are printed as "unavailable".
struct Memory {
	std::optional<uint64_t> process_working_set;
	std::optional<uint64_t> process_virtual;
	std::optional<uint64_t> system_total;
	std::optional<uint64_t> system_available;
	std::optional<uint64_t> gpu_used;
	std::optional<uint64_t> gpu_budget;
};

// Clears everything, including the context and the JSON path.
void Reset();

// Identifies the run in the report. The title and game may be empty when unknown.
void SetContext(std::string_view version, std::string_view build, std::string_view title_id,
                std::string_view game_name);

// Startup stages go through Common::Subsystems, which times them.
void RecordStage(std::string_view name, Status status, double duration_ms, std::string message = {});

// A component that is missing, degraded, or failed. Non-Ok entries are also written to the log as
// they happen, so the reason survives a crash before the report is printed.
void Record(std::string_view component, Status status, std::string message,
            std::string detail = {});
void RecordException(std::string_view component, std::string_view what);
void RecordGraphicsFailure(std::string_view operation, std::string_view detail = {});
void RecordMemory(const Memory& memory);

// Tests turn the log echo off to keep their output clean.
void SetConsoleEcho(bool enabled);

[[nodiscard]] size_t EntryCount();
[[nodiscard]] size_t FailureCount();
[[nodiscard]] bool   HasFailures();
// Entries dropped after the registry hit its cap.
[[nodiscard]] size_t DroppedCount();

// The report without the log tail, so it stays usable before the log exists.
[[nodiscard]] std::string FormatText();
[[nodiscard]] std::string FormatJson();

void SetJsonPath(const std::filesystem::path& path);
[[nodiscard]] bool HasJsonPath();

// Writes the text report through the log, appends the recent log tail, and writes the JSON file
// when a path was set. Returns whether the JSON file was written.
bool WriteReport();

} // namespace Common::Diagnostics

#endif /* KYTY_COMMON_DIAGNOSTICS_H_ */
