#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <dirent.h>
#include <sys/unistd.h>
#include <sys/stat.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_timer.h"
#include "esp_mac.h"
#include "esp_psram.h"
#include "esp_log.h"
#include "esp_console.h"
#include "esp_spiffs.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "led_strip_encoder.h"

static const char *TAG = "console";

#define RMT_RESOLUTION_HZ 10000000
#define LED_GPIO_NUM GPIO_NUM_48
#define SPIFFS_MOUNT "/spiffs"

typedef enum { LED_MODE_BREATH, LED_MODE_FIXED } led_mode_t;
static volatile led_mode_t g_led_mode = LED_MODE_BREATH;
static volatile bool g_led_enabled = true;
static volatile uint8_t g_r = 255, g_g = 0, g_b = 0;
static volatile uint8_t g_bright = 100;
static volatile uint8_t g_speed = 3;

static void hsv2rgb(uint32_t h, uint32_t s, uint32_t v, uint8_t *r, uint8_t *g, uint8_t *b)
{
    h %= 360;
    uint32_t rgb_max = v * 2.55f;
    uint32_t rgb_min = rgb_max * (100 - s) / 100.0f;
    uint32_t i = h / 60;
    uint32_t diff = h % 60;
    uint32_t adj = (rgb_max - rgb_min) * diff / 60;
    switch (i) {
    case 0: *r = rgb_max; *g = rgb_min + adj; *b = rgb_min; break;
    case 1: *r = rgb_max - adj; *g = rgb_max; *b = rgb_min; break;
    case 2: *r = rgb_min; *g = rgb_max; *b = rgb_min + adj; break;
    case 3: *r = rgb_min; *g = rgb_max - adj; *b = rgb_max; break;
    case 4: *r = rgb_min + adj; *g = rgb_min; *b = rgb_max; break;
    default: *r = rgb_max; *g = rgb_min; *b = rgb_max - adj; break;
    }
}

static void led_task(void *arg)
{
    rmt_channel_handle_t chan = NULL;
    rmt_tx_channel_config_t chan_cfg = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = (int)LED_GPIO_NUM,
        .mem_block_symbols = 64,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .trans_queue_depth = 4,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&chan_cfg, &chan));

    rmt_encoder_handle_t encoder = NULL;
    led_strip_encoder_config_t enc_cfg = { .resolution = RMT_RESOLUTION_HZ };
    ESP_ERROR_CHECK(rmt_new_led_strip_encoder(&enc_cfg, &encoder));
    ESP_ERROR_CHECK(rmt_enable(chan));

    rmt_transmit_config_t tx_cfg = { .loop_count = 0 };
    uint8_t pixel[3] = { 0, 0, 0 };
    uint16_t hue = 0;
    uint32_t step = 0;

    for (;;) {
        if (!g_led_enabled) {
            pixel[0] = 0; pixel[1] = 0; pixel[2] = 0;
            ESP_ERROR_CHECK(rmt_transmit(chan, encoder, pixel, sizeof(pixel), &tx_cfg));
            ESP_ERROR_CHECK(rmt_tx_wait_all_done(chan, portMAX_DELAY));
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        uint8_t r, g, b;
        if (g_led_mode == LED_MODE_FIXED) {
            r = (uint8_t)(g_r * g_bright / 100);
            g = (uint8_t)(g_g * g_bright / 100);
            b = (uint8_t)(g_b * g_bright / 100);
        } else {
            float breath = (1.0f + sinf(step * 0.06f)) / 2.0f;
            uint32_t v = 5 + (uint32_t)(breath * 95.0f * g_bright / 100.0f);
            hsv2rgb(hue, 100, v, &r, &g, &b);
        }
        pixel[0] = g; // GRB order
        pixel[1] = r;
        pixel[2] = b;
        ESP_ERROR_CHECK(rmt_transmit(chan, encoder, pixel, sizeof(pixel), &tx_cfg));
        ESP_ERROR_CHECK(rmt_tx_wait_all_done(chan, portMAX_DELAY));
        vTaskDelay(pdMS_TO_TICKS(20));
        step++;
        if (step % 3 == 0) {
            hue = (hue + g_speed) % 360;
        }
    }
}

static void init_spiffs(void)
{
    esp_vfs_spiffs_conf_t conf = {
        .base_path = SPIFFS_MOUNT,
        .partition_label = "storage",
        .max_files = 8,
        .format_if_mount_failed = true,
    };
    esp_err_t ret = esp_vfs_spiffs_register(&conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPIFFS mount failed: %s", esp_err_to_name(ret));
        return;
    }
    size_t total = 0, used = 0;
    esp_spiffs_info("storage", &total, &used);
    ESP_LOGI(TAG, "SPIFFS mounted at %s (used %u/%u bytes)", SPIFFS_MOUNT,
             (unsigned int)used, (unsigned int)total);
}

/* ---------------- filesystem commands ---------------- */

static int cmd_ls(int argc, char **argv)
{
    DIR *dir = opendir(SPIFFS_MOUNT);
    if (!dir) {
        printf("Cannot open %s\n", SPIFFS_MOUNT);
        return 1;
    }
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        struct stat st;
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", SPIFFS_MOUNT, ent->d_name);
        if (stat(path, &st) == 0) {
            printf("%10d  %s\n", (int)st.st_size, ent->d_name);
        } else {
            printf("%10s  %s\n", "?", ent->d_name);
        }
    }
    closedir(dir);
    return 0;
}

static int cmd_cat(int argc, char **argv)
{
    if (argc != 2) {
        printf("Usage: cat <file>\n");
        return 1;
    }
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", SPIFFS_MOUNT, argv[1]);
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("Cannot open %s\n", argv[1]);
        return 1;
    }
    char buf[256];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        fwrite(buf, 1, n, stdout);
    }
    if (n == 0) {
        printf("\n");
    }
    fclose(f);
    return 0;
}

static int cmd_write(int argc, char **argv)
{
    if (argc < 3) {
        printf("Usage: write <file> <content>\n");
        return 1;
    }
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", SPIFFS_MOUNT, argv[1]);
    FILE *f = fopen(path, "w");
    if (!f) {
        printf("Cannot write %s\n", argv[1]);
        return 1;
    }
    for (int i = 2; i < argc; i++) {
        if (i > 2) fputc(' ', f);
        fputs(argv[i], f);
    }
    fclose(f);
    printf("Written to %s\n", argv[1]);
    return 0;
}

static int cmd_rm(int argc, char **argv)
{
    if (argc != 2) {
        printf("Usage: rm <file>\n");
        return 1;
    }
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", SPIFFS_MOUNT, argv[1]);
    if (unlink(path) == 0) {
        printf("Deleted %s\n", argv[1]);
        return 0;
    }
    printf("Failed to delete %s\n", argv[1]);
    return 1;
}

static int cmd_df(int argc, char **argv)
{
    size_t total = 0, used = 0;
    if (esp_spiffs_info("storage", &total, &used) == ESP_OK) {
        printf("SPIFFS: used %u / %u bytes (%u%%)\n",
               (unsigned int)used, (unsigned int)total,
               (unsigned int)(total ? used * 100 / total : 0));
    } else {
        printf("SPIFFS not mounted\n");
    }
    return 0;
}

/* ---------------- system commands ---------------- */

static int cmd_info(int argc, char **argv)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    uint32_t flash_size = 0;
    esp_flash_get_size(NULL, &flash_size);

    printf("SDK version : %s\n", esp_get_idf_version());
    printf("Chip        : %s, %d core(s), rev v%d.%d\n",
           CONFIG_IDF_TARGET, chip.cores, chip.revision >> 4, chip.revision & 0xf);
    printf("Features    :%s%s%s%s\n",
           (chip.features & CHIP_FEATURE_WIFI_BGN) ? " WiFi" : "",
           (chip.features & CHIP_FEATURE_BT) ? " BT" : "",
           (chip.features & CHIP_FEATURE_BLE) ? " BLE" : "",
           (chip.features & CHIP_FEATURE_EMB_PSRAM) ? " PSRAM(emb)" : "");
    printf("Flash       : %u MB\n", (unsigned int)(flash_size / (1024 * 1024)));
    if (esp_psram_is_initialized()) {
        printf("PSRAM       : %u MB initialized\n",
               (unsigned int)(esp_psram_get_size() / (1024 * 1024)));
    } else {
        printf("PSRAM       : not initialized\n");
    }
    printf("MAC         : %02x:%02x:%02x:%02x:%02x:%02x\n",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    printf("CPU freq    : %u MHz\n", CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ);
    return 0;
}

static int cmd_uptime(int argc, char **argv)
{
    uint32_t sec = (uint32_t)(esp_timer_get_time() / 1000000);
    printf("Uptime: %u days %02u:%02u:%02u\n",
           (unsigned int)(sec / 86400), (unsigned int)((sec % 86400) / 3600),
           (unsigned int)((sec % 3600) / 60), (unsigned int)(sec % 60));
    return 0;
}

static int cmd_tasks(int argc, char **argv)
{
    char buf[1024];
    vTaskList(buf);
    printf("%s", buf);
    return 0;
}

static int cmd_mem(int argc, char **argv)
{
    printf("Free heap        : %u bytes\n", (unsigned int)heap_caps_get_free_size(MALLOC_CAP_8BIT));
    printf("Largest block    : %u bytes\n", (unsigned int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    printf("Min free ever    : %u bytes\n", (unsigned int)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
    printf("Internal heap    : %u / %u bytes\n",
           (unsigned int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           (unsigned int)heap_caps_get_total_size(MALLOC_CAP_INTERNAL));
    if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0) {
        printf("PSRAM heap       : %u / %u bytes\n",
               (unsigned int)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
               (unsigned int)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
    }
    return 0;
}

static int cmd_free(int argc, char **argv)
{
    printf("Free heap: %u bytes\n", (unsigned int)esp_get_free_heap_size());
    printf("Free internal: %u bytes\n", (unsigned int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    return 0;
}

static int cmd_restart(int argc, char **argv)
{
    printf("Restarting...\n");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
    return 0;
}

static int cmd_echo(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (i > 1) printf(" ");
        printf("%s", argv[i]);
    }
    printf("\n");
    return 0;
}

static int cmd_cls(int argc, char **argv)
{
    printf("\033[2J\033[H");
    return 0;
}

/* ---------------- GPIO commands ---------------- */

static int cmd_gpio(int argc, char **argv)
{
    if (argc < 3) {
        printf("Usage: gpio read <pin>\n");
        printf("       gpio write <pin> <0|1>\n");
        return 1;
    }
    int pin = atoi(argv[2]);
    if (pin < 0 || pin > 48) {
        printf("Invalid pin: %d\n", pin);
        return 1;
    }

    if (strcmp(argv[1], "read") == 0) {
        gpio_config_t cfg = {
            .pin_bit_mask = (1ULL << pin),
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        if (gpio_config(&cfg) != ESP_OK) {
            printf("Cannot configure GPIO%d\n", pin);
            return 1;
        }
        printf("GPIO%d = %d\n", pin, gpio_get_level((gpio_num_t)pin));
        return 0;
    }

    if (strcmp(argv[1], "write") == 0 && argc >= 4) {
        int level = atoi(argv[3]) ? 1 : 0;
        gpio_config_t cfg = {
            .pin_bit_mask = (1ULL << pin),
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        if (gpio_config(&cfg) != ESP_OK) {
            printf("Cannot configure GPIO%d\n", pin);
            return 1;
        }
        gpio_set_level((gpio_num_t)pin, level);
        printf("GPIO%d = %d\n", pin, level);
        return 0;
    }

    printf("Usage: gpio read <pin> | gpio write <pin> <0|1>\n");
    return 1;
}

/* ---------------- LED commands ---------------- */

static int cmd_led(int argc, char **argv)
{
    if (argc == 1) {
        printf("LED: %s, mode=%s, bright=%u%%, speed=%u\n",
               g_led_enabled ? "on" : "off",
               g_led_mode == LED_MODE_BREATH ? "breath" : "fixed",
               (unsigned int)g_bright, (unsigned int)g_speed);
        return 0;
    }

    if (strcmp(argv[1], "on") == 0) {
        g_led_enabled = true;
        return 0;
    }
    if (strcmp(argv[1], "off") == 0) {
        g_led_enabled = false;
        return 0;
    }
    if (strcmp(argv[1], "breath") == 0 && argc >= 3) {
        if (strcmp(argv[2], "on") == 0) g_led_mode = LED_MODE_BREATH;
        else if (strcmp(argv[2], "off") == 0) g_led_mode = LED_MODE_FIXED;
        else { printf("Usage: led breath on|off\n"); return 1; }
        return 0;
    }
    if (strcmp(argv[1], "color") == 0 && argc >= 3) {
        char *end;
        uint32_t rgb = strtoul(argv[2], &end, 16);
        if (*end != '\0' || strlen(argv[2]) != 6) {
            printf("Usage: led color RRGGBB (hex, e.g. ff0000)\n");
            return 1;
        }
        g_r = (rgb >> 16) & 0xff;
        g_g = (rgb >> 8) & 0xff;
        g_b = rgb & 0xff;
        g_led_mode = LED_MODE_FIXED;
        printf("Color set to #%02x%02x%02x\n",
               (unsigned int)g_r, (unsigned int)g_g, (unsigned int)g_b);
        return 0;
    }
    if (strcmp(argv[1], "bright") == 0 && argc >= 3) {
        int v = atoi(argv[2]);
        if (v < 0 || v > 100) { printf("bright: 0-100\n"); return 1; }
        g_bright = v;
        return 0;
    }
    if (strcmp(argv[1], "speed") == 0 && argc >= 3) {
        int v = atoi(argv[2]);
        if (v < 1 || v > 10) { printf("speed: 1-10\n"); return 1; }
        g_speed = v;
        return 0;
    }

    printf("Usage:\n");
    printf("  led                - show status\n");
    printf("  led on|off         - enable/disable\n");
    printf("  led breath on|off  - breathing / fixed mode\n");
    printf("  led color RRGGBB   - set fixed color (hex)\n");
    printf("  led bright 0-100   - brightness\n");
    printf("  led speed 1-10     - color cycle speed\n");
    return 1;
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    init_spiffs();

    xTaskCreate(led_task, "led", 4096, NULL, 5, NULL);

    esp_console_register_help_command();

    const esp_console_cmd_t cmds[] = {
        { .command = "ls", .help = "List files on SPIFFS", .func = cmd_ls },
        { .command = "cat", .help = "Print file contents: cat <file>", .func = cmd_cat },
        { .command = "write", .help = "Write text to file: write <file> <text>", .func = cmd_write },
        { .command = "rm", .help = "Delete file: rm <file>", .func = cmd_rm },
        { .command = "df", .help = "Show SPIFFS usage", .func = cmd_df },
        { .command = "info", .help = "Show chip/system info", .func = cmd_info },
        { .command = "uptime", .help = "Show time since boot", .func = cmd_uptime },
        { .command = "tasks", .help = "List FreeRTOS tasks", .func = cmd_tasks },
        { .command = "mem", .help = "Show detailed memory usage", .func = cmd_mem },
        { .command = "free", .help = "Show free memory", .func = cmd_free },
        { .command = "gpio", .help = "Read/write GPIO: gpio read <pin> | gpio write <pin> <0|1>", .func = cmd_gpio },
        { .command = "led", .help = "Control LED: on|off|breath|color RRGGBB|bright 0-100|speed 1-10", .func = cmd_led },
        { .command = "echo", .help = "Print text", .func = cmd_echo },
        { .command = "cls", .help = "Clear the terminal", .func = cmd_cls },
        { .command = "restart", .help = "Restart the device", .func = cmd_restart },
    };
    for (size_t i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++) {
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmds[i]));
    }

    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "esp32>";
    repl_config.max_cmdline_length = 256;

    esp_console_dev_uart_config_t hw_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&hw_config, &repl_config, &repl));
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}
