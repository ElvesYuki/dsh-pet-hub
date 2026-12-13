#pragma once

#include "esp_wn_iface.h"
#include "model_path.h"

namespace round_audio {
class WakeModel {
 public:
  ~WakeModel();
  WakeModel() = default;
  WakeModel(const WakeModel &) = delete;
  WakeModel &operator=(const WakeModel &) = delete;

  unsigned open();
  void reset();
  bool detect(int16_t *pcm);

 private:
  const esp_wn_iface_t *iface_{};
  model_iface_data_t *data_{};
  srmodel_list_t *models_{};
};
} // namespace round_audio
