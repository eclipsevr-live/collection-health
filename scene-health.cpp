// SPDX-License-Identifier: GPL-2.0-or-later
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPointer>
#include <QStatusBar>
#include <QTimer>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

OBS_DECLARE_MODULE()
OBS_MODULE_AUTHOR("Eclipse")

namespace {
class GpuUsage {
  std::atomic<int> last{-1};
  std::mutex mutex;
  std::condition_variable event;
  bool stopping = false;
  std::thread worker;

  bool wait() {
    std::unique_lock lock(mutex);
    return event.wait_for(lock, std::chrono::seconds(2), [this]{ return stopping; });
  }

  static int sample(PDH_HCOUNTER counter) {
    DWORD size = 0, count = 0;
    if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &size, &count, nullptr) != PDH_MORE_DATA)
      return -1;
    std::vector<PDH_FMT_COUNTERVALUE_ITEM_W> buffer((size + sizeof(PDH_FMT_COUNTERVALUE_ITEM_W) - 1) /
                                                    sizeof(PDH_FMT_COUNTERVALUE_ITEM_W));
    if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &size, &count, buffer.data()) != ERROR_SUCCESS)
      return -1;
    std::unordered_map<std::wstring, double> totals;
    for (DWORD i = 0; i < count; ++i) {
      const auto &value = buffer[i].FmtValue;
      if (!buffer[i].szName || (value.CStatus != PDH_CSTATUS_VALID_DATA &&
          value.CStatus != PDH_CSTATUS_NEW_DATA) || !std::isfinite(value.doubleValue))
        continue;
      std::wstring name = buffer[i].szName;
      // Windows instances describe a PID on an adapter/engine; combine PIDs on that engine.
      const auto engine = name.find(L"_luid_");
      if (engine == std::wstring::npos || name.find(L"_eng_", engine) == std::wstring::npos)
        continue;
      auto key = name.substr(engine + 1);
      const auto duplicate = key.rfind(L'#');
      if (duplicate != std::wstring::npos)
        key.resize(duplicate);
      totals[key] += std::clamp(value.doubleValue, 0.0, 100.0);
    }
    if (totals.empty())
      return -1;
    double highest = 0.0;
    for (const auto &entry : totals)
      highest = std::max(highest, entry.second);
    return static_cast<int>(std::lround(std::min(highest, 100.0)));
  }

  void run() {
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER counter = nullptr;
    if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS)
      return;
    if (PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &counter) == ERROR_SUCCESS) {
      PdhCollectQueryData(query);
      while (!wait())
        last = PdhCollectQueryData(query) == ERROR_SUCCESS ? sample(counter) : -1;
    }
    PdhCloseQuery(query);
  }

public:
  GpuUsage() : worker([this] { run(); }) {}
  ~GpuUsage() {
    { std::lock_guard lock(mutex); stopping = true; }
    event.notify_one();
    worker.join();
  }
  int value() const { return last.load(); }
};

struct Counts {
  std::unordered_set<std::string> seen;
  std::vector<obs_source_t *> retained;
  size_t sources = 0;
  size_t filters = 0;
  Counts() = default;
  Counts(const Counts &) = delete;
  Counts &operator=(const Counts &) = delete;
  ~Counts() { for (auto *source : retained) obs_source_release(source); }
};

bool collectSource(void *data, obs_source_t *source) {
  auto &counts = *static_cast<Counts *>(data);
  const char *uuid = obs_source_get_uuid(source);
  if (!uuid || obs_source_removed(source) || !counts.seen.insert(uuid).second)
    return true;
  if (auto *ref = obs_source_get_ref(source))
    counts.retained.push_back(ref);
  return true;
}

bool collectCanvas(void *data, obs_canvas_t *canvas) {
  obs_canvas_enum_scenes(canvas, collectSource, data);
  return true;
}

QPointer<QLabel> label;
QPointer<QTimer> timer;
std::unique_ptr<GpuUsage> gpu;

void refresh() {
  if (!label)
    return;
  Counts counts;
  obs_enum_sources(collectSource, &counts);
  obs_enum_scenes(collectSource, &counts);
  obs_enum_canvases(collectCanvas, &counts);
  // Enumerate filters after releasing libobs's source enumeration locks.
  for (auto *source : counts.retained) {
    if (obs_source_get_type(source) == OBS_SOURCE_TYPE_INPUT && !obs_source_is_group(source))
      ++counts.sources;
    counts.filters += obs_source_filter_count(source);
  }
  const int percent = gpu->value();
  const auto utilization = percent < 0 ? QStringLiteral("n/a") : QString::number(percent) + QLatin1Char('%');
  const auto text = QStringLiteral("GPU %1  |  Sources %2  |  Filters %3")
                       .arg(utilization)
                       .arg(static_cast<qulonglong>(counts.sources))
                       .arg(static_cast<qulonglong>(counts.filters));
  if (label->text() != text) {
    label->setText(text);
#ifdef COLLECTION_HEALTH_SMOKE_TEST
    blog(LOG_INFO, "[collection-health smoke] %s", label->text().toUtf8().constData());
#endif
  }
}

void attach() {
  if (label)
    return;
  auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
  if (!main || !main->statusBar())
    return;
  auto *bar = main->statusBar();
  auto *cpu = bar->findChild<QLabel *>(QStringLiteral("cpuUsage"));
  auto *layout = cpu && cpu->parentWidget() ? qobject_cast<QBoxLayout *>(cpu->parentWidget()->layout()) : nullptr;
  const int cpuIndex = layout ? layout->indexOf(cpu) : -1;
  label = new QLabel(cpuIndex >= 0 ? cpu->parentWidget() : bar);
  label->setObjectName(QStringLiteral("eclipseSceneHealth"));
  label->setContentsMargins(6, 0, 6, 0);
  label->setToolTip(QStringLiteral(
      "GPU: busiest Windows GPU engine across all apps (not OBS-only).\n"
      "Sources: unique input objects, including global audio; reused sources count once.\n"
      "Scenes/groups are containers, not inputs. Filters include enabled and disabled filters on inputs and containers."));
  if (cpuIndex >= 0)
    layout->insertWidget(cpuIndex + 1, label);
  else
    bar->addPermanentWidget(label);
  gpu = std::make_unique<GpuUsage>();
  timer = new QTimer(label);
  QObject::connect(timer, &QTimer::timeout, label, refresh);
  refresh();
  timer->start(2000);
}

void detach() {
  if (timer)
    timer->stop();
  delete label.data();
  gpu.reset();
}

void frontendEvent(enum obs_frontend_event event, void *) {
  if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING)
    attach();
  else if (event == OBS_FRONTEND_EVENT_EXIT)
    detach();
}
} // namespace

bool obs_module_load(void) {
  obs_frontend_add_event_callback(frontendEvent, nullptr);
  return true;
}

void obs_module_unload(void) {
  obs_frontend_remove_event_callback(frontendEvent, nullptr);
  detach();
}
