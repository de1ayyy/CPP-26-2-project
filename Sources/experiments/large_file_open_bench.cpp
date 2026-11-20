// Feasibility probe: open a large log file, read one region, compare memory use.
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using Clock = std::chrono::steady_clock;
static double Ms(Clock::time_point a, Clock::time_point b) {
  return std::chrono::duration<double, std::milli>(b - a).count();
}
static double PeakMb() {
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  return u.ru_maxrss / (1024.0 * 1024.0);  // bytes on macOS
}

int main(int argc, char** argv) {
  if (argc != 3) return 1;
  const std::string mode = argv[1];
  const char* path = argv[2];
  const auto t0 = Clock::now();
  unsigned long count = 0;
  size_t size = 0;
  if (mode == "mmap") {
    int fd = open(path, O_RDONLY);
    struct stat st {};
    fstat(fd, &st);
    size = static_cast<size_t>(st.st_size);
    auto* data = static_cast<const char*>(mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0));
    if (data == MAP_FAILED) { perror("mmap"); return 1; }
    const auto t1 = Clock::now();
    // Read one screenful from the middle of the file.
    const char* mid = data + size / 2;
    for (size_t i = 0; i < 4096; ++i) count += (mid[i] == '\n');
    const auto t2 = Clock::now();
    std::printf("mmap   size=%zu MB  open %.3f ms  read middle %.3f ms  newlines=%lu  peak RSS %.1f MB\n",
                size / 1000000, Ms(t0, t1), Ms(t1, t2), count, PeakMb());
    munmap(const_cast<char*>(data), size);
    close(fd);
  } else {
    std::ifstream in(path, std::ios::binary);
    std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto t1 = Clock::now();
    size = all.size();
    const char* mid = all.data() + size / 2;
    for (size_t i = 0; i < 4096; ++i) count += (mid[i] == '\n');
    const auto t2 = Clock::now();
    std::printf("string size=%zu MB  open %.3f ms  read middle %.3f ms  newlines=%lu  peak RSS %.1f MB\n",
                size / 1000000, Ms(t0, t1), Ms(t1, t2), count, PeakMb());
  }
}
