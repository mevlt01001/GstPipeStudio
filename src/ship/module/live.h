// live.h – ship.module's own part: the pipeline once built, the thread that
// listens to it, and how it ended. It listens from the moment it is made, so
// there is no "started already?" to know; after Stop() it is over and the
// handle makes a new one.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_SHIP_MODULE_LIVE_H_
#define GPS_V3_SHIP_MODULE_LIVE_H_

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <variant>

#include "engine/api/api.h"
#include "gst/pipeline/pipeline.h"
#include "ship/module/self.h"

namespace gps::ship {

class Live {
 public:
  using Log = std::function<void(
      int level, const std::string& text)>;  // called on the listening thread
  static std::variant<std::shared_ptr<Live>, std::string> Make(
      const Self& self, Log log);  // why not: what is missing
  Live(const Live&) = delete;
  Live& operator=(const Live&) = delete;
  ~Live();  // Stop()

  std::optional<std::string> Play();   // why not
  std::optional<std::string> Pause();  // why not
  bool SendEos();                      // false: it was not started
  std::optional<std::string> Wait(
      std::int64_t ms);  // until EOS; why not: it failed, time is up, it was
                         // stopped. < 0: no limit
  void Stop();  // NULL; no callback runs afterwards; wakes who waits. Not from
                // a callback

  double ElapsedMs() const;  // since it was started first, 0 before
  gst::LivePipeline& pipeline() { return *pipe_; }

 private:
  Live(std::unique_ptr<gst::LivePipeline> pipe, Log log);
  std::optional<std::string> Change(bool (gst::LivePipeline::*to)(),
                                    const char* failed);
  void Listen();
  void End(const engine::RunResult& result);

  std::unique_ptr<gst::LivePipeline> pipe_;
  Log log_;
  std::mutex mutex_;  // of end_ and stopped_
  std::condition_variable changed_;
  std::optional<engine::RunResult> end_;  // the first one
  bool stopped_ = false;
  std::atomic<bool> quit_{false}, eosAsked_{false};
  std::atomic<std::int64_t> startedNs_{0};
  std::thread listener_;
};

}  // namespace gps::ship

#endif  // GPS_V3_SHIP_MODULE_LIVE_H_
