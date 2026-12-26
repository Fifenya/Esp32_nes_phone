#include "web.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "board.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_spiffs.h"
#include "esp_wifi.h"
#include "input.h"
#include "rom.h"

atomic_bool web_files_changed = true;

extern const char index_start[] asm("_binary_index_html_start");

static httpd_handle_t server;
static atomic_int audio_fd = -1;

#define AUDIO_SLOTS 4
#define AUDIO_MAX 1200
static struct audio_slot {
    atomic_bool busy;
    size_t len;
    uint8_t data[AUDIO_MAX];
} slots[AUDIO_SLOTS];

bool web_audio_wanted(void) { return atomic_load(&audio_fd) >= 0; }

// выполняется в задаче HTTP-сервера
static void audio_work(void *arg)
{
    struct audio_slot *s = arg;
    int fd = atomic_load(&audio_fd);
    if (fd >= 0) {
        httpd_ws_frame_t f = {.type = HTTPD_WS_TYPE_BINARY, .payload = s->data, .len = s->len};
        if (httpd_ws_get_fd_info(server, fd) != HTTPD_WS_CLIENT_WEBSOCKET ||
            httpd_ws_send_frame_async(server, fd, &f) != ESP_OK)
            atomic_compare_exchange_strong(&audio_fd, &fd, -1);
    }
    atomic_store(&s->busy, false);
}

void web_audio_send(const uint8_t *pcm, size_t len)
{
    static int next;
    struct audio_slot *s = &slots[next];
    if (len > AUDIO_MAX || atomic_load(&s->busy)) return;
    memcpy(s->data, pcm, len);
    s->len = len;
    atomic_store(&s->busy, true);
    if (httpd_queue_work(server, audio_work, s) != ESP_OK) atomic_store(&s->busy, false);
    else next = (next + 1) % AUDIO_SLOTS;
}

static esp_err_t index_get(httpd_req_t *r)
{
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    return httpd_resp_sendstr(r, index_start);
}

static esp_err_t ws_handler(httpd_req_t *r)
{
    if (r->method == HTTP_GET) return ESP_OK;   // рукопожатие
    // 1 байт — кнопки; 2 байта {0xC0, команда} — управление
    uint8_t b[2] = {0};
    httpd_ws_frame_t f = {.payload = b};
    esp_err_t err = httpd_ws_recv_frame(r, &f, sizeof(b));
    if (err != ESP_OK) return err;
    if (f.type != HTTPD_WS_TYPE_BINARY) return ESP_OK;
    if (f.len == 1) input_set(b[0]);
    else if (f.len == 2 && b[0] == 0xC0) {
        int fd = httpd_req_to_sockfd(r);
        if (b[1] == 1) input_send_command(CMD_RESET);
        else if (b[1] == 2) input_send_command(CMD_MENU);
        else if (b[1] == 3) atomic_store(&audio_fd, fd);
        else if (b[1] == 4) atomic_compare_exchange_strong(&audio_fd, &fd, -1);
    }
    return ESP_OK;
}

// ?name=... с декодированием %XX и проверкой имени
static bool query_name(httpd_req_t *r, char out[ROM_NAME_MAX])
{
    char query[600], enc[580], dec[580];
    if (httpd_req_get_url_query_str(r, query, sizeof(query)) != ESP_OK) return false;
    if (httpd_query_key_value(query, "name", enc, sizeof(enc)) != ESP_OK) return false;
    size_t n = 0;
    for (const char *p = enc; *p; p++) {
        if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
            char hex[3] = {p[1], p[2], 0};
            dec[n++] = (char)strtol(hex, NULL, 16);
            p += 2;
        } else dec[n++] = *p;
    }
    dec[n] = 0;
    return rom_clean_name(dec, out);
}

static esp_err_t fail(httpd_req_t *r, const char *status, const char *msg)
{
    httpd_resp_set_status(r, status);
    httpd_resp_sendstr(r, msg);
    return ESP_FAIL;   // закрыть соединение: тело могло остаться непрочитанным
}

static esp_err_t upload_post(httpd_req_t *r)
{
    char name[ROM_NAME_MAX], path[80];
    if (!query_name(r, name)) return fail(r, "400 Bad Request", "Нужен файл .nes .unf .fds .sms .gg .sg .gen .md");
    size_t total = 0, used = 0;
    esp_spiffs_info("storage", &total, &used);
    // SPIFFS замедляется и ломается при заполнении под 100 %
    if (!r->content_len || used + r->content_len > total * 3 / 4)
        return fail(r, "413 Payload Too Large", "Не хватает места");

    FILE *f = fopen(STORAGE "/upload.tmp", "wb");
    if (!f) return fail(r, "500 Internal Server Error", "Ошибка записи");
    static char buf[1024];
    size_t left = r->content_len;
    int timeouts = 0;
    while (left) {
        int n = httpd_req_recv(r, buf, left < sizeof(buf) ? left : sizeof(buf));
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 5) continue;
        if (n <= 0 || fwrite(buf, 1, n, f) != (size_t)n) break;
        left -= n;
    }
    bool ok = fclose(f) == 0 && !left;
    if (ok) {
        snprintf(path, sizeof(path), STORAGE "/%s", name);
        unlink(path);
        ok = rename(STORAGE "/upload.tmp", path) == 0;
    }
    if (!ok) {
        unlink(STORAGE "/upload.tmp");
        return fail(r, "500 Internal Server Error", "Загрузка прервана");
    }
    web_files_changed = true;
    return httpd_resp_sendstr(r, "OK");
}

static esp_err_t delete_post(httpd_req_t *r)
{
    char name[ROM_NAME_MAX], path[80];
    if (!query_name(r, name)) return fail(r, "400 Bad Request", "Неверное имя");
    snprintf(path, sizeof(path), STORAGE "/%s", name);
    if (unlink(path)) return fail(r, "404 Not Found", "Нет такого файла");
    web_files_changed = true;
    return httpd_resp_sendstr(r, "OK");
}

// Список файлов, по одному имени в строке
static esp_err_t list_get(httpd_req_t *r)
{
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    DIR *d = opendir(STORAGE);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (!rom_supported_name(e->d_name)) continue;
            httpd_resp_sendstr_chunk(r, e->d_name);
            httpd_resp_sendstr_chunk(r, "\n");
        }
        closedir(d);
    }
    return httpd_resp_sendstr_chunk(r, NULL);
}

static void wifi_ap_start(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    wifi_config_t cfg = {.ap = {
        .ssid = WIFI_SSID, .password = WIFI_PASS, .channel = 6,
        .max_connection = 2, .authmode = WIFI_AUTH_WPA2_PSK,
    }};
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));   // меньше задержка кнопок
}

void web_start(void)
{
    wifi_ap_start();
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.core_id = 0;             // ядро 1 остаётся эмулятору
    cfg.lru_purge_enable = true;
    cfg.send_wait_timeout = 2;
    ESP_ERROR_CHECK(httpd_start(&server, &cfg));
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = index_get},
        {.uri = "/ws", .method = HTTP_GET, .handler = ws_handler, .is_websocket = true},
        {.uri = "/list", .method = HTTP_GET, .handler = list_get},
        {.uri = "/upload", .method = HTTP_POST, .handler = upload_post},
        {.uri = "/delete", .method = HTTP_POST, .handler = delete_post},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++)
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &routes[i]));
}
