// The memory-health line in the log: what is read out of the system's own
// account of the process, and when the count of memory mappings is close
// enough to the system's limit to warn about.

#include <catch2/catch_test_macros.hpp>

#include "ge_mem_stats.h"

using namespace ge::mem;

namespace {

// As /proc/self/status gives it (cut down).
constexpr char kStatus[] =
    "Name:\tjaycy.goldeneye\n"
    "Umask:\t0077\n"
    "VmPeak:\t17506136 kB\n"
    "VmSize:\t16979732 kB\n"
    "VmLck:\t       0 kB\n"
    "VmHWM:\t  812340 kB\n"
    "VmRSS:\t  139040 kB\n"
    "RssAnon:\t   61234 kB\n"
    "Threads:\t21\n"
    "SigQ:\t0/55071\n";

}  // namespace

TEST_CASE("mem stats: the sizes and the thread count are read from the status text") {
  const Stats stats = FromStatus(kStatus);

  CHECK(stats.vm_kb == 16979732u);
  CHECK(stats.rss_kb == 139040u);
  CHECK(stats.threads == 21u);
}

TEST_CASE("mem stats: a field that is not there reads as nothing") {
  const Stats stats = FromStatus("Name:\tx\nVmRSS:\t  12 kB\n");

  CHECK(stats.vm_kb == 0u);
  CHECK(stats.rss_kb == 12u);
  CHECK(stats.threads == 0u);
  CHECK(FromStatus("").rss_kb == 0u);
}

// VmPeak must not be taken for VmSize, nor RssAnon for VmRSS.
TEST_CASE("mem stats: a field is matched by its whole name at the start of a line") {
  const Stats stats = FromStatus("VmPeak:\t5 kB\nRssAnon:\t6 kB\nXThreads:\t7\n");

  CHECK(stats.vm_kb == 0u);
  CHECK(stats.rss_kb == 0u);
  CHECK(stats.threads == 0u);
}

TEST_CASE("mem stats: mappings are counted one to a line") {
  CHECK(CountLines("") == 0u);
  CHECK(CountLines("70000000-70010000 rw-s 00000000 00:05 12 /memfd:xenia (deleted)\n") == 1u);
  CHECK(CountLines("a\nb\nc\n") == 3u);
  // The system ends every line; a cut-off last line still counts.
  CHECK(CountLines("a\nb") == 2u);
}

// A process at the limit cannot map memory at all: any allocation that needs
// a new mapping ends it on the spot. The line in the log is the only warning.
TEST_CASE("mem stats: the count of mappings is high from four fifths of the limit") {
  CHECK(LevelOf(0, 65530) == Level::kFine);
  CHECK(LevelOf(52423, 65530) == Level::kFine);
  CHECK(LevelOf(52424, 65530) == Level::kHigh);
  CHECK(LevelOf(65530, 65530) == Level::kHigh);
  CHECK(LevelOf(70000, 65530) == Level::kHigh);
}

TEST_CASE("mem stats: with no limit known nothing is called high") {
  CHECK(LevelOf(1000000, 0) == Level::kFine);
}

TEST_CASE("mem stats: the limit is read as a plain number") {
  CHECK(LimitFrom("65530\n") == 65530u);
  CHECK(LimitFrom("262144") == 262144u);
  CHECK(LimitFrom("") == 0u);
  CHECK(LimitFrom("no\n") == 0u);
}
