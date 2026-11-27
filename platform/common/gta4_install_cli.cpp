// Console front-end for gta4-recomp's installer (the same code its ImGui install
// dialog runs): validates the disc + title update, applies TU8 and lays out
// <install_root>/game for the runtime.
//
// Usage: gta4_install_cli <game.iso|game folder> <title update (STFS or default.xexp)> <install_root>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#include <exception>
#include <rex/logging/api.h>

#include "install/gta4_installer.h"

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr,
                 "usage: gta4_install_cli <game iso|folder> <title update> <install root>\n");
    return 2;
  }
  rex::InitLogging("gta4_install_cli.log");
  gta4::install::Selection selection;
  selection.game_source = std::filesystem::u8path(argv[1]);
  selection.update_source = std::filesystem::u8path(argv[2]);
  const auto install_root = std::filesystem::u8path(argv[3]);

  gta4::install::Progress progress;
  gta4::install::Result result;
  std::atomic<bool> finished{false};
  std::thread worker([&] {
    try {
      result = gta4::install::Install(selection, install_root, progress);
    } catch (const std::exception& e) {
      result.success = false;
      result.error = std::string("exception: ") + e.what();
    }
    finished.store(true);
  });
  uint64_t last = ~0ull;
  while (!finished.load()) {
    std::this_thread::sleep_for(std::chrono::seconds(5));
    const uint64_t done = progress.copied_bytes.load();
    const uint64_t total = progress.total_bytes.load();
    if (done != last && total) {
      std::printf("progress %llu / %llu MB\n", (unsigned long long)(done >> 20),
                  (unsigned long long)(total >> 20));
      std::fflush(stdout);
      last = done;
    }
  }
  worker.join();
  if (!result.success) {
    std::fprintf(stderr, "install failed: %s\n", result.error.c_str());
    return 1;
  }
  std::string reason;
  const bool ready = gta4::install::IsInstallReady(install_root / "game", &reason);
  std::printf("install finished; launch-ready: %s %s\n", ready ? "yes" : "no", reason.c_str());
  return ready ? 0 : 1;
}
