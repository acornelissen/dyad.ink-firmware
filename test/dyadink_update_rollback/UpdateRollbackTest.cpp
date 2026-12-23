#include <Logging.h>
#include <esp_ota_ops.h>
#include <gtest/gtest.h>

#include "dyadink/UpdateRollback.h"

namespace {
int queries = 0;
int writes = 0;
}  // namespace

const esp_partition_t* esp_ota_get_running_partition() {
  static const esp_partition_t slot{"app1"};
  return &slot;
}

esp_err_t esp_ota_get_state_partition(const esp_partition_t*, esp_ota_img_states_t* state) {
  *state = ESP_OTA_IMG_PENDING_VERIFY;
  return ++queries == 1 ? -1 : ESP_OK;
}

esp_err_t esp_ota_mark_app_valid_cancel_rollback() { return ++writes == 1 ? -1 : ESP_OK; }

TEST(UpdateRollback, RetriesQueryAndWriteFailuresUntilOneSuccessfulConfirmation) {
  update_rollback::confirm();
  EXPECT_EQ(writes, 0);
  update_rollback::confirm();
  EXPECT_EQ(writes, 1);
  EXPECT_EQ(confirmations, 0);
  update_rollback::confirm();
  EXPECT_EQ(writes, 2);
  EXPECT_EQ(confirmations, 1);
  update_rollback::confirm();
  EXPECT_EQ(queries, 3);
  EXPECT_EQ(writes, 2);
  EXPECT_EQ(confirmations, 1);
}
