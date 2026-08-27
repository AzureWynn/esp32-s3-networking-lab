#include "EventBus.h"

#define EVENT_QUEUE_LEN 8

EventBus& EventBus::instance()
{
    static EventBus bus;
    return bus;
}

void EventBus::subscribe(IEventObserver* o)
{
    if (!o) {
        return;
    }
    xSemaphoreTake(mux_, portMAX_DELAY);
    for (int i = 0; i < count_; i++) {
        if (subs_[i].observer == o) {
            xSemaphoreGive(mux_);
            return;
        }
    }
    if (count_ >= MAX_OBSERVERS) {
        xSemaphoreGive(mux_);
        return;
    }
    subs_[count_].observer = o;
    subs_[count_].ledQ = xQueueCreate(EVENT_QUEUE_LEN, sizeof(LedEvent));
    subs_[count_].wifiQ = xQueueCreate(EVENT_QUEUE_LEN, sizeof(WifiEvent));
    count_++;
    xSemaphoreGive(mux_);
}

void EventBus::publish(const LedEvent& e)
{
    xSemaphoreTake(mux_, portMAX_DELAY);
    for (int i = 0; i < count_; i++) {
        if (subs_[i].ledQ) {
            xQueueSend(subs_[i].ledQ, &e, 0);
        }
    }
    xSemaphoreGive(mux_);
}

void EventBus::publish(const WifiEvent& e)
{
    xSemaphoreTake(mux_, portMAX_DELAY);
    for (int i = 0; i < count_; i++) {
        if (subs_[i].wifiQ) {
            xQueueSend(subs_[i].wifiQ, &e, 0);
        }
    }
    xSemaphoreGive(mux_);
}

// 订阅关系在任务启动前固定，此处在无锁下线性查找（无并发修改）
bool EventBus::receiveLed(IEventObserver* o, LedEvent& e, uint32_t timeoutMs)
{
    QueueHandle_t q = NULL;
    for (int i = 0; i < count_; i++) {
        if (subs_[i].observer == o) {
            q = subs_[i].ledQ;
            break;
        }
    }
    if (!q) {
        return false;
    }
    return xQueueReceive(q, &e, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

bool EventBus::receiveWifi(IEventObserver* o, WifiEvent& e, uint32_t timeoutMs)
{
    QueueHandle_t q = NULL;
    for (int i = 0; i < count_; i++) {
        if (subs_[i].observer == o) {
            q = subs_[i].wifiQ;
            break;
        }
    }
    if (!q) {
        return false;
    }
    return xQueueReceive(q, &e, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}
