// ge - ReXGlue Recompiled Project
//
// The menu's screenshot row. See ge_screenshot.h.

#include "ge_screenshot.h"

#include <atomic>
#include <cstdio>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <rex/logging.h>
#include <rex/ui/presenter.h>

#include "ge_android_shell.h"
#include "ge_clock.h"
#include "ge_notice.h"
#include "ge_png.h"

namespace ge::screenshot {
namespace {

std::atomic<bool> g_busy{false};

bool WriteFile(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
#ifdef _WIN32
  FILE* file = _wfopen(path.c_str(), L"wb");
#else
  FILE* file = std::fopen(path.c_str(), "wb");
#endif
  if (file == nullptr) {
    return false;
  }
  const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
  const bool closed = std::fclose(file) == 0;
  return written && closed;
}

void Save(std::shared_ptr<rex::ui::RawImage> image, std::filesystem::path folder) {
  const std::vector<uint8_t> file =
      ge::png::Encode(image->data.data(), image->width, image->height, image->stride);
  const ge::clock::Moment now = ge::clock::LocalMoment();
  const std::filesystem::path path =
      folder / ge::png::ScreenshotName(now.year, now.month, now.day, now.hour, now.minute,
                                       now.second);
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);
  if (file.empty() || !WriteFile(path, file)) {
    REXKRNL_WARN("GESHOT not saved: {} bytes for {}x{}, to {}", file.size(), image->width,
                 image->height, path.string());
    std::filesystem::remove(path, ec);
    ge::notice::Show("SCREENSHOT NOT SAVED", "THE PICTURE COULD NOT BE WRITTEN");
    return;
  }
#if defined(__ANDROID__)
  // Into the device's Pictures, where the gallery finds it. If that fails the
  // file stays where it was written.
  if (ge::shell::PublishScreenshot(path.string())) {
    std::filesystem::remove(folder, ec);  // the folder it passed through, if nothing else is in it
    REXKRNL_INFO("GESHOT saved {}x{}, {} bytes, to Pictures as {}", image->width, image->height,
                 file.size(), path.filename().string());
    ge::notice::Show("SCREENSHOT SAVED", "IN YOUR PICTURES UNDER GOLDENEYE 007");
    return;
  }
  REXKRNL_INFO("GESHOT saved {}x{}, {} bytes, to {}", image->width, image->height, file.size(),
               path.string());
  ge::notice::Show("SCREENSHOT SAVED", "IN THE APP FOLDER UNDER USER SCREENSHOTS");
#else
  REXKRNL_INFO("GESHOT saved {}x{}, {} bytes, to {}", image->width, image->height, file.size(),
               path.string());
  ge::notice::Show("SCREENSHOT SAVED", "IN THE SCREENSHOTS FOLDER");
#endif
}

}  // namespace

void Take(rex::ui::Presenter* presenter, std::filesystem::path folder) {
  if (g_busy.exchange(true)) {
    return;
  }
  auto image = std::make_shared<rex::ui::RawImage>();
  if (presenter == nullptr || !presenter->CaptureGuestOutput(*image) || image->width == 0 ||
      image->height == 0 || image->data.empty()) {
    REXKRNL_WARN("GESHOT not saved: the game has no picture to take");
    ge::notice::Show("SCREENSHOT NOT SAVED", "THE GAME HAS NO PICTURE YET");
    g_busy.store(false);
    return;
  }
  std::thread([image = std::move(image), folder = std::move(folder)]() mutable {
    Save(std::move(image), std::move(folder));
    g_busy.store(false);
  }).detach();
}

}  // namespace ge::screenshot
