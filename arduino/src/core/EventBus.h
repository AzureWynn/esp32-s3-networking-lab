#pragma once
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

struct LedEvent {
    enum Sub { Query, On, Off, BreathOn, BreathOff, Color, Bright, Speed, Touch } sub;
    uint32_t value;
};

enum WifiState { WifiDisabled, WifiConnecting, WifiConnected };

struct WifiEvent {
    enum Type { Connecting, Connected, Disconnected, Error } type;
};

class IEventObserver {
public:
    virtual ~IEventObserver() {}
    virtual void onLedEvent(const LedEvent& e) { (void)e; }
    virtual void onWifiEvent(const WifiEvent& e) { (void)e; }
};

// EventBus：线程安全的发布/订阅事件总线。
// 每个订阅者拥有独立 FreeRTOS 队列，publish 仅做非阻塞入队（可跨任务调用），
// 订阅者所在任务通过 receiveLed/receiveWifi 轮询自己的队列并调用处理函数。
class EventBus {
public:
    static EventBus& instance();

    // 订阅（须在任务启动前完成注册，内部上锁保护）
    void subscribe(IEventObserver* o);

    // 非阻塞广播（队列满则丢弃，事件是状态提示而非命令）
    void publish(const LedEvent& e);
    void publish(const WifiEvent& e);

    // 订阅者轮询自己的队列；timeoutMs 为等待毫秒（0 表示不等待）
    bool receiveLed(IEventObserver* o, LedEvent& e, uint32_t timeoutMs);
    bool receiveWifi(IEventObserver* o, WifiEvent& e, uint32_t timeoutMs);

private:
    EventBus() : count_(0) { mux_ = xSemaphoreCreateMutex(); }
    EventBus(const EventBus&) = delete;
    EventBus& operator=(const EventBus&) = delete;

    static const int MAX_OBSERVERS = 8;
    struct Sub {
        IEventObserver* observer;
        QueueHandle_t ledQ;
        QueueHandle_t wifiQ;
    };
    Sub subs_[MAX_OBSERVERS];
    int count_;
    SemaphoreHandle_t mux_;
};
