#include "wake_model.h"

#include <cstdio>
#include <cstring>
#include "esp_partition.h"
#include "model_path.h"
#include "pet_sha256.h"
#include "wake_model_digest.h"

// ESP-SR 2.4.6 exports this WakeNet9 interface. The name dispatcher links
// WakeNet9l and WakeNet9s as well, which this single-model image cannot use.
extern "C" const esp_wn_iface_t esp_sr_wakenet9_quantized;

namespace round_audio {
namespace {
constexpr char model_name[] = "wn9_nihaoxiaozhi_tts";

bool verified_model() {
  const auto *partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
      ESP_PARTITION_SUBTYPE_ANY, "model");
  if (!partition || partition->size < wake_model_size) return false;
  const void *bytes{};
  esp_partition_mmap_handle_t mapping{};
  if (esp_partition_mmap(partition, 0, wake_model_size, ESP_PARTITION_MMAP_DATA,
                         &bytes, &mapping) != ESP_OK) return false;
  pet::Sha256 sha;
  uint8_t digest[sizeof(wake_model_digest)]{};
  sha.update(static_cast<const uint8_t *>(bytes), wake_model_size);
  sha.finish(digest);
  esp_partition_munmap(mapping);
  return std::memcmp(digest, wake_model_digest, sizeof(digest)) == 0;
}
} // namespace

WakeModel::~WakeModel() {
  if (data_) iface_->destroy(data_);
  if (models_) esp_srmodel_deinit(models_);
}

unsigned WakeModel::open() {
  if (!verified_model()) { puts("@AUDIO WAKE MODEL_MISMATCH"); return 0; }
  // This pack is pinned to the image digest before the SDK parses its tables.
  models_ = esp_srmodel_init("model");
  if (!models_ || models_->num != 1 || std::strcmp(models_->model_name[0], model_name)) return 0;
  iface_ = &esp_sr_wakenet9_quantized;
  data_ = iface_->create(model_name, DET_MODE_90);
  if (!data_ || iface_->get_samp_rate(data_) != 16000 || iface_->get_channel_num(data_) != 1) return 0;
  const int frames = iface_->get_samp_chunksize(data_);
  return frames > 0 ? unsigned(frames) : 0;
}

void WakeModel::reset() { iface_->clean(data_); }

bool WakeModel::detect(int16_t *pcm) {
  return iface_->detect(data_, pcm) == WAKENET_DETECTED;
}
} // namespace round_audio
