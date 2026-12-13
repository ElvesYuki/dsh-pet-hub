#pragma once
#include "device_tcp_wire.h"
#include "desktop_internet.h"

namespace vp8_lan {
enum class SettingOp : uint8_t { weather_info = 1, weather_set, weather_clear, clock_info, clock_set };
enum class SettingStatus : uint8_t { ok = 1, saved, cleared, busy, invalid, storage_failed };

inline bool valid_setting(const Setting &bytes) {
  if (!u32(bytes.data()) || bytes[4] < 1 || bytes[4] > 5 || bytes[5] || bytes[6] || bytes[7]) return false;
  const auto zeros = [&](size_t from) {
    return std::all_of(bytes.begin() + from, bytes.end(), [](uint8_t b) { return b == 0; });
  };
  const auto first = std::bit_cast<int32_t>(u32(bytes.data() + 8));
  switch (SettingOp(bytes[4])) {
    case SettingOp::weather_set:
      return vp8_daily::WeatherLocation{first, std::bit_cast<int32_t>(u32(bytes.data()+12))}.valid() && zeros(16);
    case SettingOp::clock_set: {
      const auto end = std::find(bytes.begin()+16, bytes.end(), 0);
      return first >= -720 && first <= 840 && !u32(bytes.data()+12) && end != bytes.end() &&
          zeros(end - bytes.begin()) && vp8_daily::internet_host({reinterpret_cast<const char *>(bytes.data()+16),
          size_t(end - (bytes.begin()+16))});
    }
    default: return zeros(8);
  }
}

// Called on the maintenance worker with a validated request. Both save callbacks
// publish the referenced settings only after the persistence operation succeeds.
template<class SaveClock, class SaveWeather>
Setting apply_setting(const Setting &request, bool busy, bool clock_ready, bool weather_ready,
    const vp8_daily::InternetSettings &internet, const vp8_daily::WeatherSelection &weather,
    SaveClock save_clock, SaveWeather save_weather) {
  using Mode = vp8_daily::WeatherSelection::Mode;
  Setting reply{};
  std::copy_n(request.begin(), 5, reply.begin());
  const auto op = SettingOp(request[4]);
  const bool clock = op == SettingOp::clock_info || op == SettingOp::clock_set;
  const bool info = op == SettingOp::weather_info || op == SettingOp::clock_info;
  auto status = SettingStatus::ok;
  if (!info && busy) {
    status = SettingStatus::busy;
  } else if (!(clock ? clock_ready : weather_ready)) {
    status = SettingStatus::storage_failed;
  } else if (op == SettingOp::clock_set) {
    const auto offset = std::bit_cast<int32_t>(u32(request.data() + 8));
    const auto host = reinterpret_cast<const char *>(request.data() + 16);
    const bool same = internet.utc_minutes == offset && !std::strcmp(internet.time_host, host);
    status = same || save_clock(host, int16_t(offset)) ? SettingStatus::saved : SettingStatus::storage_failed;
  } else if (!info) {
    const bool clear = op == SettingOp::weather_clear;
    const vp8_daily::WeatherSelection target{clear ? Mode::disabled : Mode::selected,
        {std::bit_cast<int32_t>(u32(request.data() + 8)), std::bit_cast<int32_t>(u32(request.data() + 12))}};
    status = save_weather(target) ? (clear ? SettingStatus::cleared : SettingStatus::saved) : SettingStatus::storage_failed;
  }
  reply[5] = uint8_t(status);
  if (status == SettingStatus::ok || status == SettingStatus::saved || status == SettingStatus::cleared) {
    if (clock && internet.time_host[0]) {
      reply[6] = 1;
      put32(reply.data() + 8, uint32_t(internet.utc_minutes));
      const auto host = internet.time_host;
      std::copy_n(host, std::strlen(host), reply.begin()+16);
    } else if (!clock) {
      if (const auto target = vp8_daily::weather_target(internet, weather)) {
        reply[6] = 1;
        put32(reply.data() + 8, uint32_t(target->location.latitude_e4));
        put32(reply.data() + 12, uint32_t(target->location.longitude_e4));
      }
    }
  }
  return reply;
}
} // namespace vp8_lan
