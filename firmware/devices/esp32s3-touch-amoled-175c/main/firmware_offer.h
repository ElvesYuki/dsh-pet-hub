#pragma once
#include "device_tcp_wire.h"
#include "ota_transfer.h"

namespace vp8_lan {
using FirmwareJob = std::array<uint8_t, 16>;
enum class FirmwareState : uint8_t { running = 1, network_failed, rejected, busy, low_power, no_job, selected, storage_failed };
inline FirmwareJob firmware_job(const Setting &payload) {
  FirmwareJob id{};
  std::copy_n(payload.begin() + 8, id.size(), id.begin());
  return id;
}
inline bool valid_firmware_offer(const Setting &p) {
  const auto zero = [&](size_t at, size_t end) {
    return std::all_of(p.begin() + at, p.begin() + end, [](auto b) { return !b; });
  };
  if (!u32(p.data()) || !zero(5, 8) || firmware_job(p) == FirmwareJob{}) return false;
  if (p[4] == 7) return zero(24, p.size());
  const auto size = u32(p.data() + 32);
  return p[4] == 6 && u16(p.data() + 28) && zero(30, 32) && size >= 8192 &&
         size <= vp8_ota::app_bytes && size % 4096 == 0 && !zero(36, 68) && zero(68, p.size());
}
inline Setting firmware_receipt(const Setting &request, FirmwareState status) {
  Setting reply{};
  std::copy_n(request.begin(), 24, reply.begin());
  reply[5] = uint8_t(status);
  return reply;
}
} // namespace vp8_lan
