#include "common/diagnostics.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

namespace {

using namespace Common::Diagnostics;

class DiagnosticsTest : public ::testing::Test {
protected:
	void SetUp() override { Reset(); SetConsoleEcho(false); }
	void TearDown() override { Reset(); }
};

TEST_F(DiagnosticsTest, RecordsStagesAndEntries) {
	RecordStage("Config", Status::Ok, 0.5);
	RecordStage("Graphics", Status::Failed, 1.2, "device lost");
	Record("Audio", Status::Unavailable, "no device", "SDL error");
	RecordException("Network", "connect failed");
	RecordGraphicsFailure("create compute pipeline", "VK_ERROR_DEVICE_LOST");

	EXPECT_EQ(EntryCount(), 3u);
	EXPECT_EQ(FailureCount(), 2u);
	EXPECT_TRUE(HasFailures());

	const auto text = FormatText();
	EXPECT_NE(text.find("Config"), std::string::npos);
	EXPECT_NE(text.find("device lost"), std::string::npos);
	EXPECT_NE(text.find("no device"), std::string::npos);
	EXPECT_NE(text.find("create compute pipeline"), std::string::npos);
}

TEST_F(DiagnosticsTest, MemorySnapshotFormatsBytes) {
	Memory memory;
	memory.process_working_set = 1ULL * 1024 * 1024 * 1024;
	memory.system_total       = 16ULL * 1024 * 1024 * 1024;
	memory.system_available   = 8ULL * 1024 * 1024 * 1024;
	memory.gpu_used           = 2ULL * 1024 * 1024 * 1024;
	memory.gpu_budget         = 4ULL * 1024 * 1024 * 1024;
	RecordMemory(memory);

	const auto text = FormatText();
	EXPECT_NE(text.find("process 1.00 GiB"), std::string::npos);
	EXPECT_NE(text.find("VRAM 2.00 GiB of 4.00 GiB"), std::string::npos);
}

TEST_F(DiagnosticsTest, JsonEscapesSpecialCharacters) {
	Record("Comp\"onent", Status::Failed, "line1\nline2\twith\\slash", "detail\x01");
	const auto json = FormatJson();
	EXPECT_NE(json.find("Comp\\\"onent"), std::string::npos);
	EXPECT_NE(json.find("line1\\nline2\\twith\\\\slash"), std::string::npos);
	EXPECT_NE(json.find("detail\\u0001"), std::string::npos);
	// The report is one JSON document.
	EXPECT_EQ(json.front(), '{');
	EXPECT_EQ(json.back(), '\n');
}

TEST_F(DiagnosticsTest, DroppedEntriesAreCounted) {
	for (size_t i = 0; i < 600; i++) {
		Record("C", Status::Ok, "m");
	}
	EXPECT_GE(DroppedCount(), 88u);
	EXPECT_EQ(EntryCount(), 512u);
}

TEST_F(DiagnosticsTest, ResetClearsEverything) {
	Record("X", Status::Failed, "bad");
	Reset();
	SetConsoleEcho(false);
	EXPECT_EQ(EntryCount(), 0u);
	EXPECT_FALSE(HasFailures());
	EXPECT_EQ(DroppedCount(), 0u);
}

TEST_F(DiagnosticsTest, ContextAppearsInReport) {
	SetContext("0.2.0", "0007", "PPSA38500", "Grand Theft Auto VI");
	Record("Stage", Status::Ok, "fine");
	const auto text = FormatText();
	EXPECT_NE(text.find("0.2.0 0007"), std::string::npos);
	EXPECT_NE(text.find("PPSA38500"), std::string::npos);
	EXPECT_NE(text.find("Grand Theft Auto VI"), std::string::npos);
}

} // namespace

int main(int argc, char **argv) {
	testing::InitGoogleTest(&argc, argv);
	return RUN_ALL_TESTS();
}