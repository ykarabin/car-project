#include "nvs.h"

#include <string.h>

#define KEYS 16
#define LEN 16

typedef struct {
    char key[LEN];
    uint32_t num;
    char str[LEN];
    int used;
} entry_t;

static entry_t entries[KEYS];
static int fail;

void fake_nvs_reset(void)
{
    memset(entries, 0, sizeof entries);
    fail = 0;
}

void fake_nvs_fail_writes(int f)
{
    fail = f;
}

static entry_t *find(const char *key, int create)
{
    for (int i = 0; i < KEYS; i++) {
        if (entries[i].used && strcmp(entries[i].key, key) == 0) {
            return &entries[i];
        }
    }
    for (int i = 0; create && i < KEYS; i++) {
        if (!entries[i].used) {
            entries[i].used = 1;
            strncpy(entries[i].key, key, LEN - 1);
            return &entries[i];
        }
    }
    return NULL;
}

void fake_nvs_put_u8(const char *key, uint8_t v)
{
    find(key, 1)->num = v;
}

esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *h)
{
    (void)ns;
    (void)mode;
    *h = 1U;
    return ESP_OK;
}

esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *v)
{
    (void)h;
    const entry_t *e = find(key, 0);
    if (e == NULL) {
        return ESP_FAIL;
    }
    *v = (uint8_t)e->num;
    return ESP_OK;
}

esp_err_t nvs_get_u32(nvs_handle_t h, const char *key, uint32_t *v)
{
    (void)h;
    const entry_t *e = find(key, 0);
    if (e == NULL) {
        return ESP_FAIL;
    }
    *v = e->num;
    return ESP_OK;
}

esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *v, size_t *n)
{
    (void)h;
    const entry_t *e = find(key, 0);
    if (e == NULL || strlen(e->str) + 1U > *n) {
        return ESP_FAIL;
    }
    strcpy(v, e->str);
    return ESP_OK;
}

esp_err_t nvs_set_u8(nvs_handle_t h, const char *key, uint8_t v)
{
    return nvs_set_u32(h, key, v);
}

esp_err_t nvs_set_u32(nvs_handle_t h, const char *key, uint32_t v)
{
    (void)h;
    if (fail) {
        return ESP_FAIL;
    }
    find(key, 1)->num = v;
    return ESP_OK;
}

esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *v)
{
    (void)h;
    if (fail) {
        return ESP_FAIL;
    }
    strncpy(find(key, 1)->str, v, LEN - 1);
    return ESP_OK;
}

esp_err_t nvs_commit(nvs_handle_t h)
{
    (void)h;
    return fail ? ESP_FAIL : ESP_OK;
}

void nvs_close(nvs_handle_t h)
{
    (void)h;
}
