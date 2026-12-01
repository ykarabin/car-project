#ifndef DISPLAY_TEST_FAKE_NVS_H
#define DISPLAY_TEST_FAKE_NVS_H

/* In-memory NVS for the state tests: a few keys of one namespace, and a switch that makes the
 * next writes fail. */
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef uint32_t nvs_handle_t;
#define NVS_READONLY 0
#define NVS_READWRITE 1

void fake_nvs_reset(void);
void fake_nvs_fail_writes(int fail);
void fake_nvs_put_u8(const char *key, uint8_t v); /* a stored value, as an older firmware left it */

esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *h);
esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *v);
esp_err_t nvs_get_u32(nvs_handle_t h, const char *key, uint32_t *v);
esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *v, size_t *n);
esp_err_t nvs_set_u8(nvs_handle_t h, const char *key, uint8_t v);
esp_err_t nvs_set_u32(nvs_handle_t h, const char *key, uint32_t v);
esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *v);
esp_err_t nvs_commit(nvs_handle_t h);
void nvs_close(nvs_handle_t h);

#endif
