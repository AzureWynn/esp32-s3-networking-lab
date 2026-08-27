#include "NaptBridge.h"
#include "../core/ConsoleUtil.h"
#include <WiFi.h>

#ifdef CONFIG_LWIP_IPV4_NAPT
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/netif.h>
#include <lwip/lwip_napt.h>
#endif

bool NaptBridge::apEnabled_ = false;

bool NaptBridge::begin()
{
#ifdef CONFIG_LWIP_IPV4_NAPT
    esp_netif_t* ap = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (!ap) {
        Serial.println("[napt] begin failed: AP netif handle missing");
        return false;
    }
    struct netif* ap_nif = (struct netif*)esp_netif_get_netif_impl(ap);
    ip_napt_enable(ip_2_ip4(&ap_nif->ip_addr)->addr, 1);
    apEnabled_ = true;
    Serial.println("[napt] enabled on AP");
    return true;
#else
    Serial.println("[napt] not built: SDK missing CONFIG_LWIP_IPV4_NAPT");
    return false;
#endif
}

void NaptBridge::tick()
{
    if (apEnabled_) return;
    if (WiFi.getMode() & WIFI_AP) {
        wl_status_t st = WiFi.status();
        if (st == WL_CONNECTED) {
            begin();
        }
    }
}

bool NaptBridge::enabled()
{
    return apEnabled_;
}
