#include "emulator.h"

#include "common/abi.h"
#include "common/assert.h"
#include "common/diagnostics.h"
#include "common/discordPresence.h"
#include "common/emulatorConfig.h"
#include "common/file.h"
#include "common/hostStats.h"
#include "common/logging/log.h"
#include "common/profiler.h"
#include "common/singleton.h"
#include "common/stringUtils.h"
#include "common/subsystems.h"
#include "common/systemInfo.h"
#include "common/threads.h"
#include "graphics/presentation/systemOverlay.h"
#include "graphics/presentation/performanceOverlay.h"
#include "graphics/presentation/window.h"
#include "kernel/fileSystem.h"
#include "kernel/memory.h"
#include "kernel/pthread.h"
#include "kytyGitVersion.h"
#include "libs/agc.h"
#include "libs/audio.h"
#include "libs/controller.h"
#include "libs/libs.h"
#include "libs/network.h"
#include "loader/additionalContent.h"
#include "loader/runtimeLinker.h"
#include "loader/systemContent.h"
#include "kytyBuildNumber.h"

#include <algorithm>
#include <cstdlib>
#include <array>
#include <filesystem>
#include <string_view>
#include <thread>
#include <vector>

namespace Emulator {

static std::string FormatBytes(uint64_t bytes) {
	return fmt::format("{:.1f} GiB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
}

static void PrintSystemInfo(std::string_view title, std::string_view title_id,
                            const std::filesystem::path& game_path) {
	const Common::SystemInfo info = Common::GetSystemInfo();
	Common::HostStatsSampler sampler;
	const auto host = sampler.Sample();

#if defined(__APPLE__)
	static constexpr auto platform_name = "macOS";
#elif KYTY_PLATFORM == KYTY_PLATFORM_WINDOWS
	static constexpr auto platform_name = "Windows";
#elif KYTY_PLATFORM == KYTY_PLATFORM_LINUX
	static constexpr auto platform_name = "Linux";
#else
	static constexpr auto platform_name = "Unknown";
#endif

	static constexpr std::array<std::string_view, 14> logo {
	    "         ----------------",
	    "  +-----------------------------",
	    "+------++++              ++++------+",
	    "+---++                         ++---",
	    "++++++++++                 +++++++++",
	    "++++   +++                 +++   +++",
	    "++++   +++       + ++      +++   +++",
	    "++++   +++     +     ++    +++   +++",
	    "++++   +++   ++       ++   +++   +++",
	    "++++   +++   #+++    +++   +++   +++",
	    "#++#   +++      +++++#     +++   #++",
	    "#++#   #+#   ##   #    #   ++#   #+#",
	    " #########     #######     #########",
	    "  #######                #######",
	};
	std::string gpu = "unavailable";
	for (const auto& line: Log::RecentLines(64)) {
		for (const auto marker: {std::string_view("Select device: "), std::string_view("Vulkan device: ")}) {
			const auto at = line.find(marker);
			if (at != std::string::npos) {
				gpu = line.substr(at + marker.size());
				if (const auto end = gpu.find_first_of("\r\n"); end != std::string::npos)
					gpu.resize(end);
			}
		}
	}
	std::string free_disk = "unavailable";
	std::error_code space_error;
	const auto disk = std::filesystem::space(game_path, space_error);
	if (!space_error) free_disk = FormatBytes(disk.available);
	const std::string unavailable = "unavailable";
	std::vector<std::pair<std::string, std::string>> fields {
	    {"sillicene", fmt::format("{}.{}", KYTY_VERSION, KYTY_BUILD_NUMBER)},
	    {"KytyPS5 base", KYTY_GIT_VERSION},
	    {"GPU", gpu},
	    {"CPU", info.ProcessorName},
	    {"RAM", host.system_memory_total ? FormatBytes(*host.system_memory_total) : unavailable},
	    {"Free disk", free_disk},
	    {"OS", platform_name},
	    {"Threads", std::to_string(std::thread::hardware_concurrency())},
	    {"Game", title.empty() ? unavailable : std::string(title)},
	    {"Title ID", title_id.empty() ? unavailable : std::string(title_id)},
	};
	std::size_t label_width = 0;
	for (const auto& field: fields) label_width = std::max(label_width, field.first.size());
	const auto field_lines = [&](std::size_t index) {
		return fmt::format("{:<{}}  {}", fields[index].first, label_width, fields[index].second);
	};
	std::string output = "\n";
	const auto first_field = logo.size() > fields.size() ? (logo.size() - fields.size()) / 2 : 0;
	for (std::size_t row = 0; row < logo.size(); ++row) {
		output.append(logo[row]);
		if (row >= first_field && row - first_field < fields.size()) {
			output += "   " + field_lines(row - first_field);
		}
		output += '\n';
	}
	if (fields.size() > logo.size()) {
		for (std::size_t index = logo.size(); index < fields.size(); ++index)
			output += fmt::format("{}{}\n", std::string(logo[0].size() + 3, ' '), field_lines(index));
	}
	output += '\n';
	Log::WriteToConsoleAndLog(output);
}

static void KytyClose() {
	auto* rt = Common::Singleton<Loader::RuntimeLinker>::Instance();

	rt->Clear();

	LOGF("done!\n");

	Common::Subsystems::EmergencyShutdownActive();
}

static void MountOrCreateDir(const std::filesystem::path& dir, const std::string& point) {
	if (!Common::File::IsDirectoryExisting(dir)) {
		Common::File::CreateDirectories(dir);
	}

	EXIT_NOT_IMPLEMENTED(!Common::File::IsDirectoryExisting(dir));

	Libs::LibKernel::FileSystem::Mount(dir, point);
	auto dir_text = Common::PathToString(dir);
	LOGF("Mounted %s -> %s\n", point.c_str(), dir_text.c_str());
}

static void MountSandboxDirs() {
	std::string title_id;
	if (!Loader::SystemContentParamSfoGetString("TITLE_ID", &title_id) || title_id.empty()) {
		title_id = "UNKNOWN";
	}

	MountOrCreateDir("_DownloadData/" + title_id, "/download0");
	MountOrCreateDir("_TempData/" + title_id, "/temp0");
	MountOrCreateDir("_TempData/" + title_id, "/temp");
}

static void Init(const Config::ConfigOptions& cfg, const std::filesystem::path& param_json,
                 Common::Subsystems& subsystems) {
	EXIT_IF(!Common::Thread::IsMainThread());

	subsystems.Initialize<Config::Lifecycle>();
	Config::Load(cfg);
	subsystems.Initialize<Log::Lifecycle>();

	if (Common::File::IsFileExisting(param_json)) {
		Loader::SystemContentLoadParamSfo(param_json);
	} else {
		Common::Diagnostics::Record("Game metadata", Common::Diagnostics::Status::Unavailable,
		                            "param.json not found", Common::PathToString(param_json));
	}
	if (cfg.splash_mode == Config::SplashMode::Game) {
		const auto fallback = param_json.parent_path() / "pic1.dds";
		if (!Common::File::IsFileExisting(fallback)) {
			Common::Diagnostics::Record("Splash screen", Common::Diagnostics::Status::Unavailable,
			                            "game splash images not found",
			                            Common::PathToString(fallback));
		}
	}
	Libs::Graphics::InitializeSplashScreen(param_json.parent_path(), cfg.splash_mode);

	// Initialization order is explicit; destruction is automatic and reversed.
	subsystems.Initialize<Libs::LibKernel::PthreadLifecycle>();
	subsystems.Initialize<Profiler::Lifecycle>();
	subsystems.Initialize<Libs::Network::Lifecycle>();
	subsystems.Initialize<Libs::LibKernel::Memory::Lifecycle>();
	subsystems.Initialize<Libs::LibKernel::FileSystem::Lifecycle>();
	subsystems.Initialize<Libs::Controller::Lifecycle>();
	subsystems.Initialize<Libs::Audio::Lifecycle>();
	subsystems.Initialize<Libs::Graphics::Lifecycle>();
}

static void LoadElf(const std::filesystem::path& elf, bool dbg_print_reloc = false,
                    const std::filesystem::path& save_name = {}) {
	auto* rt = Common::Singleton<Loader::RuntimeLinker>::Instance();

	auto* program = rt->LoadProgram(
	    Libs::LibKernel::FileSystem::GetRealFilename(Common::PathToGenericString(elf)));

	if (dbg_print_reloc) {
		program->dbg_print_reloc = true;
	}

	if (!save_name.empty()) {
		rt->SaveProgram(program, Libs::LibKernel::FileSystem::GetRealFilename(
		                             Common::PathToGenericString(save_name)));
	}
}

static void Execute(const std::filesystem::path& game_patch) {
	std::thread([game_patch] {
		Common::Singleton<Loader::RuntimeLinker>::Instance()->Execute(game_patch);
	}).detach();
	Libs::Graphics::WindowRun();
	std::quick_exit(0);
}

void Run(const RunOptions& options) {
	if (options.app0_dir.empty()) {
		EXIT("app0 directory is required\n");
	}

	if (options.elf.empty()) {
		EXIT("ELF is required\n");
	}

	const auto         param_json = options.app0_dir / "sce_sys" / "param.json";
	Common::Subsystems subsystems(true);
	Init(options.config, param_json, subsystems);

	std::string title_id;
	Loader::SystemContentParamSfoGetString("TITLE_ID", &title_id);
	if (title_id.empty()) {
		std::string content_id;
		if (Loader::SystemContentParamSfoGetString("CONTENT_ID", &content_id) &&
		    content_id.size() == 36 && content_id[6] == '-' && content_id[16] == '_') {
			title_id = content_id.substr(7, 9);
		}
	}
	std::string title_name;
	Loader::SystemContentParamSfoGetString("TITLE", &title_name);
	Common::Diagnostics::SetContext(KYTY_VERSION, KYTY_BUILD_NUMBER, title_id, title_name);
	PrintSystemInfo(title_name, title_id, options.app0_dir);
	Libs::Graphics::SetPerformanceOverlayGameName(title_name);
	Libs::Graphics::SetPerformanceOverlayWatermark(options.watermark);
	if (!options.discord) {
		Common::Diagnostics::Record("Discord presence", Common::Diagnostics::Status::Unavailable,
		                            "disabled by --no-discord");
	}
	Common::DiscordPresence discord(options.discord, title_name);

	if (!options.addcont_dir.empty() &&
	    !Common::File::IsDirectoryExisting(options.addcont_dir)) {
		Common::Diagnostics::Record("Additional content", Common::Diagnostics::Status::Unavailable,
		                            "addcont directory does not exist",
		                            Common::PathToString(options.addcont_dir));
	}

	{
		Common::HostStatsSampler sampler;
		const auto              host = sampler.Sample();
		Common::Diagnostics::Memory memory;
		memory.process_working_set = host.process_memory;
		memory.process_virtual    = host.process_virtual;
		memory.system_total       = host.system_memory_total;
		memory.system_available   = host.system_free;
		memory.gpu_used           = host.gpu_memory_in_use;
		memory.gpu_budget         = host.gpu_memory_allocated;
		Common::Diagnostics::RecordMemory(memory);
	}

	int ok = atexit(KytyClose);
	EXIT_NOT_IMPLEMENTED(ok != 0);

	// Guest threads are still running, so skip KytyClose() and only flush emergency state.
	ok = at_quick_exit(Common::Subsystems::EmergencyShutdownActive);
	EXIT_NOT_IMPLEMENTED(ok != 0);

	// /hostapp mounts the same folder writable.
	Libs::LibKernel::FileSystem::Mount(options.app0_dir, "/app0", true);
	Libs::LibKernel::FileSystem::Mount(options.app0_dir, "/hostapp");

	MountSandboxDirs();

	Loader::AddContentLoad(options.addcont_dir, options.addcont, title_id);
	auto* rt = Common::Singleton<Loader::RuntimeLinker>::Instance();
	Libs::InitAll(rt->Symbols());

	LoadElf(options.elf);

	if (options.diagnostics || !options.diagnostics_file.empty()) {
		if (!options.diagnostics_file.empty()) {
			Common::Diagnostics::SetJsonPath(options.diagnostics_file);
		}
		Common::Diagnostics::WriteReport();
	}

	Execute(options.game_patch);
}

} // namespace Emulator
