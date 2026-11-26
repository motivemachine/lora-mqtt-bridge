#include "bridge_ota.h"

#include <atomic>
#include <stdio.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "sdkconfig.h"

#ifndef CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error "Bridge OTA requires a rollback enabled bootloader and app"
#endif

namespace bridge_ota {
namespace {
constexpr char tag[] = "bridge_ota";
constexpr char signature_context[] = "bridge-ota-v1";
constexpr uint32_t trial_timeout_ms = 120000;
constexpr uint32_t healthy_window_ms = 15000;
constexpr int64_t upload_timeout_us = 90000000;
constexpr uint32_t response_grace_ms = 1000;
constexpr unsigned port = 8080;
constexpr uint8_t max_signature_size = 72;  // ASN.1 DER for a P-256 ECDSA signature.
constexpr size_t hash_size = 32;

std::atomic<bool> trial{false};
std::atomic<bool> reboot_requested{false};
uint32_t trial_started, healthy_since, reboot_seen_at;
esp_timer_handle_t trial_watchdog;
bool health_window_active = false, reboot_seen = false;
// The single HTTP server task owns this key and challenge after startup.
mbedtls_pk_context public_key;
char challenge[2 * hash_size + 1];
httpd_handle_t server;

uint32_t nowMs() { return uint32_t(esp_timer_get_time() / 1000); }

void encodeHex(const uint8_t* bytes, size_t size, char* out) {
  constexpr char digits[] = "0123456789abcdef";
  for (size_t i = 0; i < size; ++i) {
    out[2 * i] = digits[bytes[i] >> 4];
    out[2 * i + 1] = digits[bytes[i] & 0xf];
  }
  out[2 * size] = '\0';
}

int nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

bool decodeHex(const char* text, size_t size, uint8_t* out) {
  for (size_t i = 0; i < size; ++i) {
    const int high = nibble(text[2 * i]), low = nibble(text[2 * i + 1]);
    if (high < 0 || low < 0) return false;
    out[i] = uint8_t((high << 4) | low);
  }
  return true;
}

void restartUnconfirmedTrial(void*) { esp_restart(); }

void rotateChallenge() {
  uint8_t bytes[hash_size];
  esp_fill_random(bytes, sizeof(bytes));
  encodeHex(bytes, sizeof(bytes), challenge);
}

esp_err_t reject(httpd_req_t* request, const char* status, const char* reason) {
  httpd_resp_set_status(request, status);
  httpd_resp_set_hdr(request, "Connection", "close");
  httpd_resp_sendstr(request, reason);
  // Close the socket. An unauthorized or interrupted body can still be unread.
  return ESP_FAIL;
}

bool authorize(httpd_req_t* request, uint8_t (&expected_hash)[hash_size]) {
  char claimed_challenge[sizeof(challenge)], hash_hex[2 * hash_size + 1];
  char signature_hex[2 * max_signature_size + 1];
  const size_t signature_len = httpd_req_get_hdr_value_len(request, "X-OTA-Signature");
  if (signature_len < 16 || signature_len > 2 * max_signature_size || signature_len % 2 ||
      httpd_req_get_hdr_value_str(request, "X-OTA-Signature", signature_hex, sizeof(signature_hex)) != ESP_OK ||
      httpd_req_get_hdr_value_str(request, "X-OTA-Challenge", claimed_challenge, sizeof(claimed_challenge)) != ESP_OK ||
      strcmp(claimed_challenge, challenge) ||
      httpd_req_get_hdr_value_str(request, "X-OTA-SHA256", hash_hex, sizeof(hash_hex)) != ESP_OK ||
      strlen(hash_hex) != 2 * hash_size || !decodeHex(hash_hex, hash_size, expected_hash)) {
    return false;
  }
  uint8_t signature[max_signature_size];
  if (!decodeHex(signature_hex, signature_len / 2, signature)) return false;

  char signed_text[sizeof(signature_context) + 4 * hash_size + 2];
  const int len = snprintf(signed_text, sizeof(signed_text), "%s:%s:%s", signature_context, challenge, hash_hex);
  uint8_t auth_hash[hash_size];
  return mbedtls_sha256(reinterpret_cast<const uint8_t*>(signed_text), len, auth_hash, 0) == 0 &&
      mbedtls_pk_verify(&public_key, MBEDTLS_MD_SHA256, auth_hash, sizeof(auth_hash),
                        signature, signature_len / 2) == 0;
}

esp_err_t status(httpd_req_t* request) {
  const auto* running = esp_ota_get_running_partition();
  const auto* boot = esp_ota_get_boot_partition();
  char sha[2 * hash_size + 1], json[256];
  encodeHex(esp_app_get_description()->app_elf_sha256, hash_size, sha);
  snprintf(json, sizeof(json),
           "{\"running\":\"%s\",\"boot\":\"%s\",\"elf_sha256\":\"%s\",\"state\":\"%s\",\"challenge\":\"%s\"}\n",
           running->label, boot ? boot->label : "none", sha,
           reboot_requested.load() ? "reboot_pending" : trial.load() ? "trial" : "running", challenge);
  httpd_resp_set_type(request, "application/json");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  return httpd_resp_sendstr(request, json);
}

bool receiveImage(httpd_req_t* request, esp_ota_handle_t handle, const uint8_t* expected_hash) {
  uint8_t buffer[2048], hash[hash_size];
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  bool ok = mbedtls_sha256_starts(&sha, 0) == 0;
  size_t remaining = request->content_len;
  const int64_t deadline = esp_timer_get_time() + upload_timeout_us;
  while (ok && remaining && esp_timer_get_time() < deadline) {
    const int read = httpd_req_recv(request, reinterpret_cast<char*>(buffer),
                                   remaining < sizeof(buffer) ? remaining : sizeof(buffer));
    if (read == HTTPD_SOCK_ERR_TIMEOUT) continue;
    ok = read > 0 && mbedtls_sha256_update(&sha, buffer, read) == 0 &&
        esp_ota_write(handle, buffer, read) == ESP_OK;
    if (ok) remaining -= read;
  }
  ok = ok && !remaining && mbedtls_sha256_finish(&sha, hash) == 0 &&
      memcmp(hash, expected_hash, sizeof(hash)) == 0;
  mbedtls_sha256_free(&sha);
  return ok;
}

esp_err_t upload(httpd_req_t* request) {
  if (trial.load() || reboot_requested.load()) {
    return reject(request, "409 Conflict", "Bridge is confirming or restarting an update\n");
  }
  const auto* running = esp_ota_get_running_partition();
  const auto* target = esp_ota_get_next_update_partition(nullptr);
  esp_ota_img_states_t state;
  if (!target || target == running || esp_ota_get_boot_partition() != running ||
      esp_ota_get_state_partition(running, &state) != ESP_OK || state != ESP_OTA_IMG_VALID) {
    return reject(request, "409 Conflict", "No confirmed running slot and inactive update slot; use USB recovery\n");
  }
  if (!request->content_len || request->content_len > target->size) {
    return reject(request, "413 Content Too Large", "Image must fit in the update slot\n");
  }
  uint8_t expected_hash[hash_size];
  if (!authorize(request, expected_hash)) {
    return reject(request, "403 Forbidden", "Invalid OTA signature or challenge\n");
  }
  rotateChallenge();

  esp_ota_handle_t handle;
  esp_err_t err = esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle);
  if (err != ESP_OK) {
    ESP_LOGE(tag, "Starting upload failed: %s", esp_err_to_name(err));
    return reject(request, "500 Internal Server Error", "Could not start upload\n");
  }
  if (!receiveImage(request, handle, expected_hash)) {
    esp_ota_abort(handle);
    ESP_LOGW(tag, "Upload interrupted, write failed, or SHA-256 mismatch");
    return reject(request, "400 Bad Request", "Incomplete, invalid, or corrupted image\n");
  }
  err = esp_ota_end(handle);  // Validates the ESP image and releases the handle.
  esp_app_desc_t descriptor;
  if (err != ESP_OK || esp_ota_get_partition_description(target, &descriptor) != ESP_OK ||
      strncmp(descriptor.project_name, esp_app_get_description()->project_name,
              sizeof(descriptor.project_name))) {
    return reject(request, "400 Bad Request", "Image is invalid or belongs to a different project\n");
  }
  err = esp_ota_set_boot_partition(target);
  if (err != ESP_OK) {
    ESP_LOGE(tag, "Selecting boot slot failed: %s", esp_err_to_name(err));
    return reject(request, "500 Internal Server Error", "Could not select the update slot\n");
  }
  reboot_requested = true;
  ESP_LOGI(tag, "Image staged in %s; waiting for radio and command cooldown", target->label);
  httpd_resp_set_status(request, "202 Accepted");
  return httpd_resp_sendstr(request, "Update staged; check /ota/status after restart\n");
}
}

void beginTrial() {
  const auto* running = esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
    trial_started = nowMs();
    trial = true;
    // Give the normal health check time to log and request rollback first.
    esp_timer_create_args_t watchdog{};
    watchdog.callback = restartUnconfirmedTrial;
    watchdog.name = "ota_trial";
    ESP_ERROR_CHECK(esp_timer_create(&watchdog, &trial_watchdog));
    ESP_ERROR_CHECK(esp_timer_start_once(trial_watchdog, (trial_timeout_ms + 5000) * 1000ULL));
    ESP_LOGI(tag, "Testing OTA slot %s", running->label);
  }
}

bool startServer(const uint8_t* key, size_t key_size) {
  if (!key_size) {
    ESP_LOGI(tag, "OTA disabled until a public key is provisioned over USB");
    return false;
  }
  mbedtls_pk_init(&public_key);
  if (mbedtls_pk_parse_public_key(&public_key, key, key_size) != 0 ||
      !mbedtls_pk_can_do(&public_key, MBEDTLS_PK_ECDSA) || mbedtls_ecp_keypair_get_group_id(mbedtls_pk_ec(public_key)) != MBEDTLS_ECP_DP_SECP256R1) {
    ESP_LOGE(tag, "Invalid OTA public key; upload server disabled");
    mbedtls_pk_free(&public_key);
    return false;
  }
  rotateChallenge();
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = port;
  config.stack_size = 8192;
  config.recv_wait_timeout = 3;
  config.send_wait_timeout = 3;
  config.max_open_sockets = 2;
  config.lru_purge_enable = true;
  const httpd_uri_t status_route = {"/ota/status", HTTP_GET, status, nullptr};
  const httpd_uri_t upload_route = {"/ota/upload", HTTP_POST, upload, nullptr};
  if (httpd_start(&server, &config) != ESP_OK ||
      httpd_register_uri_handler(server, &status_route) != ESP_OK ||
      httpd_register_uri_handler(server, &upload_route) != ESP_OK) {
    if (server) httpd_stop(server);
    mbedtls_pk_free(&public_key);
    ESP_LOGE(tag, "Could not start OTA server");
    return false;
  }
  ESP_LOGI(tag, "OTA server listening on port %u", port);
  return true;
}

void observeHealth(bool ready) {
  if (!trial.load()) return;
  const uint32_t now = nowMs();
  if (!ready) {
    health_window_active = false;
  } else if (!health_window_active) {
    healthy_since = now;
    health_window_active = true;
  }
  if (health_window_active && now - healthy_since >= healthy_window_ms) {
    const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err == ESP_OK) {
      ESP_LOGI(tag, "OTA confirmed after healthy radio and MQTT connection");
      esp_timer_stop(trial_watchdog);
      esp_timer_delete(trial_watchdog);
      trial = false;
      return;
    }
    ESP_LOGE(tag, "OTA confirmation failed: %s", esp_err_to_name(err));
  } else if (now - trial_started < trial_timeout_ms) {
    return;
  }

  ESP_LOGE(tag, "OTA trial failed; restarting into previous slot");
  const esp_err_t err = esp_ota_mark_app_invalid_rollback_and_reboot();
  // A reset also causes the bootloader to abort a still-pending image.
  ESP_LOGE(tag, "Explicit rollback returned: %s", esp_err_to_name(err));
  esp_restart();
}

bool commandsPaused() { return trial.load() || reboot_requested.load(); }

void rebootWhenIdle(bool idle) {
  if (!reboot_requested.load()) return;
  const uint32_t now = nowMs();
  if (!reboot_seen) {
    reboot_seen_at = now;
    reboot_seen = true;
  }
  if (idle && now - reboot_seen_at >= response_grace_ms) esp_restart();
}
}
