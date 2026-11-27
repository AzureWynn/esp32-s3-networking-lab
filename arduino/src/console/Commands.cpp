#include "Commands.h"
#include <Arduino.h>
#include <WiFi.h>
#include <stdlib.h>
#include <string.h>
#include "../core/ConsoleUtil.h"
#include "../core/app_config.h"
#include "../system/SystemInfo.h"
#include "../mqtt/MqttController.h"
#include "../wifi/WifiProvision.h"
#include "../sensor/IDhtSensor.h"

const Command g_commands[] = {
    { "ls",      "  ls                - list files on SPIFFS", cmdLs },
    { "cat",     "  cat <file>        - print file contents", cmdCat },
    { "write",   "  write <f> <text>  - write text to file", cmdWrite },
    { "rm",      "  rm <file>         - delete file", cmdRm },
    { "df",      "  df                - show SPIFFS usage", cmdDf },
    { "info",    "  info              - show chip/system info", cmdInfo },
    { "uptime",  "  uptime            - show time since boot", cmdUptime },
    { "mem",     "  mem               - show memory usage", cmdMem },
    { "free",    "  free              - show free memory", cmdFree },
    { "led",     "  led [on|off|breath on|off|color RRGGBB|bright 0-100|speed 1-10]", cmdLed },
    { "gpio",    "  gpio read <pin> | write <pin> <0|1>", cmdGpio },
    { "echo",    "  echo <text>       - print text", cmdEcho },
    { "cls",     "  cls               - clear terminal", cmdCls },
    { "restart", "  restart           - restart the device", cmdRestart },
    { "touch",   "  touch [info|cal]  - touch sensor status / recalibrate", cmdTouch },
    { "wifi",    "  wifi connect <ssid> <pass> | status | config | scan | smartconfig | reset", cmdWifi },
    { "dht",     "  dht               - read DHT11 temp/humidity (GPIO15)", cmdDht },
    { "mqtt",    "  mqtt status | connect | disconnect | pub <topic> <payload> | sub <topic>", cmdMqtt },
    { "help",    "  help              - show this help", cmdHelp },
};

const int g_commandCount = sizeof(g_commands) / sizeof(g_commands[0]);

static void normPath(char* out, size_t outSize, const char* in)
{
    if (in[0] == '/') {
        snprintf(out, outSize, "%s", in);
    } else {
        snprintf(out, outSize, "/%s", in);
    }
}

void cmdHelp(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    ctx.console.println("Available commands:");
    for (int i = 0; i < g_commandCount; i++) {
        ctx.console.println(g_commands[i].help);
    }
}

void cmdDht(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    if (!ctx.dht) {
        ctx.console.println("DHT sensor not available");
        return;
    }
    consolePrintf(ctx.console, "GPIO%d level: %s\n", APP_DHT_PIN,
                  digitalRead(APP_DHT_PIN) ? "HIGH" : "LOW");

    // GPIO 自检：驱动输出并回读，确认引脚本身可用
    int pin = APP_DHT_PIN;
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
    delay(1);
    int readLow = digitalRead(pin);
    digitalWrite(pin, HIGH);
    delay(1);
    int readHigh = digitalRead(pin);
    pinMode(pin, INPUT_PULLUP);
    consolePrintf(ctx.console, "GPIO self-test: outLOW->%d  outHIGH->%d  %s\n",
                  readLow, readHigh,
                  (readLow == 0 && readHigh == 1) ? "pin OK" : "PIN FAULT");

    // 原始探针：发一次起始信号，采样 3ms，统计低电平采样次数（判断模块是否响应）
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
    delay(20);
    pinMode(pin, INPUT_PULLUP);
    uint32_t lowSamples = 0;
    bool sawLow = false;
    uint32_t firstLowUs = 0;
    {
        static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
        portENTER_CRITICAL(&mux);
        uint32_t t0 = micros();
        while (micros() - t0 < 3000) {
            if (digitalRead(pin) == LOW) {
                lowSamples++;
                if (!sawLow) { sawLow = true; firstLowUs = micros() - t0; }
            }
        }
        portEXIT_CRITICAL(&mux);
    }
    consolePrintf(ctx.console, "DHT probe: sawLow=%s lowSamples=%lu firstLow@%luus\n",
                  sawLow ? "YES" : "NO", (unsigned long)lowSamples,
                  (unsigned long)firstLowUs);

    DhtReading r;
    bool ok = ctx.dht->read(r);
    consolePrintf(ctx.console, "DHT read: %s (%s)  temp=%.1f°C  hum=%.0f%%\n",
                  ok ? "ok" : "fail", ctx.dht->lastFailReason(),
                  r.temperatureC, r.humidity);
}

static void listEntry(const char* name, size_t size, void* user)
{
    AppContext* ctx = (AppContext*)user;
    consolePrintf(ctx->console, "%10u  %s\n", (unsigned int)size, name);
}

void cmdLs(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    if (!ctx.fs.list("/", listEntry, &ctx)) {
        ctx.console.println("Cannot open /");
    }
}

static void contentChar(char c, void* user)
{
    AppContext* ctx = (AppContext*)user;
    ctx->console.printChar(c);
}

void cmdCat(AppContext& ctx, int argc, char** argv)
{
    if (argc != 2) {
        ctx.console.println("Usage: cat <file>");
        return;
    }
    char full[128];
    normPath(full, sizeof(full), argv[1]);
    if (!ctx.fs.readFile(full, contentChar, &ctx)) {
        consolePrintf(ctx.console, "Cannot open %s\n", full);
        return;
    }
    ctx.console.println();
}

void cmdWrite(AppContext& ctx, int argc, char** argv)
{
    if (argc < 3) {
        ctx.console.println("Usage: write <file> <text>");
        return;
    }
    char full[128];
    normPath(full, sizeof(full), argv[1]);
    char text[256];
    int len = 0;
    for (int i = 2; i < argc && len < (int)sizeof(text) - 1; i++) {
        for (const char* p = argv[i]; *p && len < (int)sizeof(text) - 1; p++) {
            text[len++] = *p;
        }
        if (i < argc - 1 && len < (int)sizeof(text) - 1) {
            text[len++] = ' ';
        }
    }
    text[len] = '\0';
    if (!ctx.fs.writeFile(full, text)) {
        consolePrintf(ctx.console, "Cannot write %s\n", full);
        return;
    }
    consolePrintf(ctx.console, "Written to %s\n", full);
}

void cmdRm(AppContext& ctx, int argc, char** argv)
{
    if (argc != 2) {
        ctx.console.println("Usage: rm <file>");
        return;
    }
    char full[128];
    normPath(full, sizeof(full), argv[1]);
    if (ctx.fs.removeFile(full)) {
        consolePrintf(ctx.console, "Deleted %s\n", full);
    } else {
        consolePrintf(ctx.console, "Failed to delete %s\n", full);
    }
}

void cmdDf(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    size_t used = ctx.fs.usedBytes();
    size_t total = ctx.fs.totalBytes();
    consolePrintf(ctx.console, "SPIFFS: used %u / %u bytes (%u%%)\n",
                  (unsigned int)used, (unsigned int)total,
                  (unsigned int)(total ? used * 100 / total : 0));
}

void cmdInfo(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    SystemInfo::print(ctx.console);
}

void cmdUptime(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    SystemInfo::printUptime(ctx.console);
}

void cmdMem(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    SystemInfo::printMem(ctx.console);
}

void cmdFree(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    consolePrintf(ctx.console, "Free heap: %u bytes\n", (unsigned int)ESP.getFreeHeap());
}

void cmdLed(AppContext& ctx, int argc, char** argv)
{
    LedEvent e;
    if (argc == 1) {
        e.sub = LedEvent::Query;
        ctx.bus.publish(e);
        return;
    }
    if (strcmp(argv[1], "on") == 0) {
        e.sub = LedEvent::On;
        ctx.bus.publish(e);
        return;
    }
    if (strcmp(argv[1], "off") == 0) {
        e.sub = LedEvent::Off;
        ctx.bus.publish(e);
        return;
    }
    if (strcmp(argv[1], "breath") == 0 && argc >= 3) {
        if (strcmp(argv[2], "on") == 0) {
            e.sub = LedEvent::BreathOn;
            ctx.bus.publish(e);
        } else if (strcmp(argv[2], "off") == 0) {
            e.sub = LedEvent::BreathOff;
            ctx.bus.publish(e);
        } else {
            ctx.console.println("Usage: led breath on|off");
        }
        return;
    }
    if (strcmp(argv[1], "color") == 0 && argc >= 3) {
        if (strlen(argv[2]) != 6) {
            ctx.console.println("Usage: led color RRGGBB (hex, e.g. ff0000)");
            return;
        }
        e.sub = LedEvent::Color;
        e.value = (uint32_t)strtoul(argv[2], NULL, 16);
        ctx.bus.publish(e);
        return;
    }
    if (strcmp(argv[1], "bright") == 0 && argc >= 3) {
        e.sub = LedEvent::Bright;
        e.value = (uint32_t)atoi(argv[2]);
        ctx.bus.publish(e);
        return;
    }
    if (strcmp(argv[1], "speed") == 0 && argc >= 3) {
        e.sub = LedEvent::Speed;
        e.value = (uint32_t)atoi(argv[2]);
        ctx.bus.publish(e);
        return;
    }
    ctx.console.println("Usage: led on|off|breath on|off|color RRGGBB|bright 0-100|speed 1-10");
}

void cmdGpio(AppContext& ctx, int argc, char** argv)
{
    if (argc < 3) {
        ctx.console.println("Usage: gpio read <pin>");
        ctx.console.println("       gpio write <pin> <0|1>");
        return;
    }
    int pin = atoi(argv[2]);
    if (pin < 0 || pin > 48) {
        consolePrintf(ctx.console, "Invalid pin: %d\n", pin);
        return;
    }
    if (strcmp(argv[1], "read") == 0) {
        pinMode(pin, INPUT_PULLUP);
        consolePrintf(ctx.console, "GPIO%d = %d\n", pin, digitalRead(pin));
        return;
    }
    if (strcmp(argv[1], "write") == 0 && argc >= 4) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, atoi(argv[3]) ? HIGH : LOW);
        consolePrintf(ctx.console, "GPIO%d = %d\n", pin, digitalRead(pin));
        return;
    }
    ctx.console.println("Usage: gpio read <pin> | gpio write <pin> <0|1>");
}

void cmdEcho(AppContext& ctx, int argc, char** argv)
{
    for (int i = 1; i < argc; i++) {
        if (i > 1) ctx.console.printChar(' ');
        ctx.console.print(argv[i]);
    }
    ctx.console.println();
}

void cmdCls(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    ctx.console.print("\033[2J\033[H");
}

void cmdRestart(AppContext& ctx, int argc, char** argv)
{
    (void)argc; (void)argv;
    ctx.console.println("Restarting...");
    ctx.console.flush();
    ESP.restart();
}

void cmdTouch(AppContext& ctx, int argc, char** argv)
{
    if (!ctx.touch) {
        ctx.console.println("Touch driver not available");
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "cal") == 0) {
        ctx.touch->calibrate();
        ctx.console.println("Touch baseline recalibrated");
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "info") == 0) {
        uint16_t raw, baseline, threshold;
        bool touched;
        ctx.touch->getStatus(raw, baseline, threshold, touched);
        consolePrintf(ctx.console,
                      "Touch: baseline=%u threshold=%u raw=%u state=%s\n",
                      (unsigned int)baseline, (unsigned int)threshold, (unsigned int)raw,
                      touched ? "touched" : "idle");
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "raw") == 0) {
        int secs = (argc >= 3) ? atoi(argv[2]) : 10;
        if (secs < 1) secs = 1;
        if (secs > 60) secs = 60;
        consolePrintf(ctx.console, "Streaming raw for %d s...\n", secs);
        unsigned long t0 = millis();
        while (millis() - t0 < (unsigned long)secs * 1000u) {
            uint16_t raw, baseline, threshold;
            bool touched;
            ctx.touch->getStatus(raw, baseline, threshold, touched);
            consolePrintf(ctx.console, "%lu %u %d\n",
                          (unsigned long)(millis() - t0), (unsigned int)raw, touched ? 1 : 0);
            delay(18);
        }
        return;
    }
    ctx.console.println("Sampling touch for ~1s (touch the pad now)...");
    for (int i = 0; i < 10; i++) {
        uint16_t raw, baseline, threshold;
        bool touched;
        ctx.touch->getStatus(raw, baseline, threshold, touched);
        consolePrintf(ctx.console, "  raw=%u %s\n", (unsigned int)raw,
                      touched ? "[TOUCHED]" : "");
        delay(100);
    }
}

void cmdWifi(AppContext& ctx, int argc, char** argv)
{
    if (!ctx.wifi) {
        ctx.console.println("WiFi driver not available");
        return;
    }
    if (argc == 1 || (argc == 2 && strcmp(argv[1], "status") == 0)) {
        switch (ctx.wifi->state()) {
        case WifiDisabled:
            if (ctx.wifi->lastError()[0] != '\0') {
                consolePrintf(ctx.console, "WiFi: disabled (last error: %s)\n", ctx.wifi->lastError());
            } else {
                ctx.console.println("WiFi: disabled");
            }
            break;
        case WifiConnecting:
            consolePrintf(ctx.console, "WiFi: connecting... (status %d)\n", ctx.wifi->rawStatus());
            break;
        case WifiConnected:
            consolePrintf(ctx.console, "WiFi: connected to %s, IP %s, RSSI %d dBm\n",
                          ctx.wifi->ssid(), ctx.wifi->ipString(), ctx.wifi->rssi());
            if (APP_AP_ENABLED) {
                consolePrintf(ctx.console, "  AP: ssid=%s ip=%s stations=%d\n",
                              WiFi.softAPSSID().c_str(), WiFi.softAPIP().toString().c_str(),
                              (int)WiFi.softAPgetStationNum());
            }
            break;
        }
        return;
    }
    if (argc == 2 && strcmp(argv[1], "disconnect") == 0) {
        ctx.wifi->disconnect();
        ctx.console.println("WiFi disconnected");
        return;
    }
    if (argc == 2 && strcmp(argv[1], "config") == 0) {
        if (ctx.provision) {
            consolePrintf(ctx.console, "Stored config : %s\n",
                          ctx.provision->hasConfig() ? ctx.provision->ssid() : "(none)");
            consolePrintf(ctx.console, "SmartConfig   : %s\n",
                          ctx.provision->smartConfigActive() ? "listening"
                          : (ctx.provision->smartConfigDone() ? "done" : "idle"));
        }
        if (APP_AP_ENABLED) {
            consolePrintf(ctx.console, "AP            : %s  http://%s\n",
                          APP_AP_SSID, WiFi.softAPIP().toString().c_str());
        }
        if (ctx.wifi) {
            consolePrintf(ctx.console, "STA state     : %s\n",
                          ctx.wifi->state() == WifiConnected ? "connected"
                          : ctx.wifi->state() == WifiConnecting ? "connecting" : "down");
        }
        return;
    }
    if (argc == 2 && strcmp(argv[1], "smartconfig") == 0) {
        bool ok = ctx.provision ? ctx.provision->smartConfigStart() : false;
        consolePrintf(ctx.console, "SmartConfig %s (use ESP-Touch App)\n", ok ? "started" : "failed");
        return;
    }
    if (argc == 2 && strcmp(argv[1], "reset") == 0) {
        if (ctx.provision) {
            ctx.provision->clear();
        }
        ctx.console.println("WiFi config cleared, back to AP provisioning");
        return;
    }
    if (argc == 2 && strcmp(argv[1], "scan") == 0) {
        ctx.console.println("Scanning networks...");
        int n = ctx.wifi->scanBegin();
        consolePrintf(ctx.console, "Scan done: %d network(s)\n", n);
        for (int i = 0; i < n && i < 20; i++) {
            consolePrintf(ctx.console, "  %2d  %s  (%d dBm) %s\n", i,
                          ctx.wifi->scanSsid(i), ctx.wifi->scanRssi(i),
                          ctx.wifi->scanOpen(i) ? "open" : "encrypted");
        }
        ctx.wifi->scanEnd();
        if (ctx.touch) ctx.touch->suppress(APP_TOUCH_SCAN_SUPPRESS_MS);
        return;
    }
    if (argc >= 4 && strcmp(argv[1], "connect") == 0) {
        ctx.wifi->connect(argv[2], argv[3]);
        consolePrintf(ctx.console, "Connecting to %s...\n", argv[2]);
        return;
    }
    ctx.console.println("Usage: wifi connect <ssid> <pass> | status | config | scan | smartconfig | reset");
}

void cmdMqtt(AppContext& ctx, int argc, char** argv)
{
    if (!ctx.mqttCtrl) {
        ctx.console.println("MQTT controller not available");
        return;
    }
    if (argc == 1 || (argc == 2 && strcmp(argv[1], "status") == 0)) {
        consolePrintf(ctx.console, "MQTT state: %s\n", ctx.mqttCtrl->stateString());
        consolePrintf(ctx.console, "  broker: %s\n", ctx.mqttCtrl->host());
        return;
    }
    if (argc == 2 && strcmp(argv[1], "connect") == 0) {
        if (ctx.mqttCtrl->connectNow()) {
            ctx.console.println("MQTT connected");
        } else {
            consolePrintf(ctx.console, "MQTT connect failed: %s\n", ctx.mqtt->lastError());
        }
        return;
    }
    if (argc == 2 && strcmp(argv[1], "disconnect") == 0) {
        ctx.mqttCtrl->disconnectNow();
        ctx.console.println("MQTT disconnected");
        return;
    }
    if (argc >= 4 && strcmp(argv[1], "pub") == 0) {
        bool ok = ctx.mqttCtrl->publish(argv[2], argv[3]);
        consolePrintf(ctx.console, "pub %s: %s\n", argv[2], ok ? "ok" : "failed");
        return;
    }
    if (argc >= 3 && strcmp(argv[1], "sub") == 0) {
        bool ok = ctx.mqttCtrl->subscribe(argv[2]);
        consolePrintf(ctx.console, "sub %s: %s\n", argv[2], ok ? "ok" : "failed");
        return;
    }
    ctx.console.println("Usage: mqtt status | connect | disconnect | pub <topic> <payload> | sub <topic>");
}
