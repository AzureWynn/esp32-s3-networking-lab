#include "SystemInfo.h"
#include <Arduino.h>
#include "../core/ConsoleUtil.h"

void SystemInfo::print(IConsole& c)
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    consolePrintf(c, "SDK version : %s\n", ESP.getSdkVersion());
    consolePrintf(c, "Chip        : %s, %d core(s), rev v%d.%d\n",
                  ESP.getChipModel(), ESP.getChipCores(),
                  ESP.getChipRevision() >> 4, ESP.getChipRevision() & 0xf);
    consolePrintf(c, "Flash       : %u MB\n", (unsigned int)(ESP.getFlashChipSize() / (1024 * 1024)));
    if (ESP.getPsramSize() > 0) {
        consolePrintf(c, "PSRAM       : %u MB initialized\n", (unsigned int)(ESP.getPsramSize() / (1024 * 1024)));
    } else {
        c.println("PSRAM       : not initialized");
    }
    consolePrintf(c, "MAC         : %02x:%02x:%02x:%02x:%02x:%02x\n",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    consolePrintf(c, "CPU freq    : %u MHz\n", (unsigned int)ESP.getCpuFreqMHz());
}

void SystemInfo::printMem(IConsole& c)
{
    consolePrintf(c, "Free heap        : %u bytes\n", (unsigned int)ESP.getFreeHeap());
    consolePrintf(c, "Largest block    : %u bytes\n", (unsigned int)ESP.getMaxAllocHeap());
    consolePrintf(c, "Min free ever    : %u bytes\n", (unsigned int)ESP.getMinFreeHeap());
    consolePrintf(c, "Internal heap    : %u / %u bytes\n",
                  (unsigned int)ESP.getFreeHeap(), (unsigned int)ESP.getHeapSize());
    if (ESP.getPsramSize() > 0) {
        consolePrintf(c, "PSRAM heap       : %u / %u bytes\n",
                      (unsigned int)ESP.getFreePsram(), (unsigned int)ESP.getPsramSize());
    }
}

void SystemInfo::printUptime(IConsole& c)
{
    uint32_t sec = millis() / 1000;
    consolePrintf(c, "Uptime: %u days %02u:%02u:%02u\n",
                  (unsigned int)(sec / 86400), (unsigned int)((sec % 86400) / 3600),
                  (unsigned int)((sec % 3600) / 60), (unsigned int)(sec % 60));
}
