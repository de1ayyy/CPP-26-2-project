// Feasibility probe: cost of forcing one keystroke record toward the disk.
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

using Clock = std::chrono::steady_clock;

#pragma pack(push, 1)
struct KeyRecord {          // one keystroke in the journal
  uint32_t delta_micros;    // time since the previous key
  uint32_t code_point;      // key or committed character
  uint32_t position;        // cursor position in the document
  uint32_t checksum;        // integrity check for torn writes
};
#pragma pack(pop)
static_assert(sizeof(KeyRecord) == 16, "fixed on-disk layout");

enum class Sync { kNone, kFsync, kFullFsync };

static void Run(const char* name, Sync mode, int count, const char* path) {
  int fd = open(path, O_CREAT | O_TRUNC | O_WRONLY | O_APPEND, 0644);
  if (fd < 0) { perror("open"); return; }
  std::vector<double> us;
  us.reserve(count);
  KeyRecord rec{};
  for (int i = 0; i < count; ++i) {
    rec.delta_micros = 120000;
    rec.code_point = 0xAC00;
    rec.position = static_cast<uint32_t>(i);
    rec.checksum = rec.delta_micros ^ rec.code_point ^ rec.position;
    const auto t0 = Clock::now();
    if (write(fd, &rec, sizeof(rec)) != sizeof(rec)) { perror("write"); break; }
    if (mode == Sync::kFsync) fsync(fd);
    if (mode == Sync::kFullFsync) fcntl(fd, F_FULLFSYNC);
    const auto t1 = Clock::now();
    us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
  }
  close(fd);
  std::sort(us.begin(), us.end());
  std::printf("%-22s n=%-5d median %10.1f us   p99 %10.1f us   max %10.1f us\n",
              name, count, us[us.size() / 2], us[us.size() * 99 / 100], us.back());
}

int main(int, char** argv) {
  Run("write only", Sync::kNone, 5000, argv[1]);
  Run("write + fsync", Sync::kFsync, 2000, argv[1]);
  Run("write + F_FULLFSYNC", Sync::kFullFsync, 500, argv[1]);
  // 3-hour exam at 300 keystrokes per minute.
  const long keys = 3 * 60 * 300;
  std::printf("3h exam at 300 keys/min: %ld keys, %ld KB journal at %zu bytes each\n",
              keys, keys * static_cast<long>(sizeof(KeyRecord)) / 1024, sizeof(KeyRecord));
}
