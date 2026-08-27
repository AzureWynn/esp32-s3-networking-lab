// Package mqtt MQTT 领域契约（DDD：领域层）
// 定义 ESP32 设备端与 Server 端通过 MQTT Broker 通信的消息结构、主题与接口。
// 主题、字段名、指令格式均对齐固件定义（arduino/src/mqtt/MqttController.cpp、
// arduino/src/core/app_config.h），服务端只做解析与展示，不改变协议。
package mqtt

import (
	"context"
)

// Message MQTT 消息结构
type Message struct {
	Topic   string
	Payload []byte
	QoS     byte // 0, 1, 2
	Retain  bool // 是否保留消息
}

// Config MQTT 连接配置
type Config struct {
	BrokerURL    string // tcp://:1883
	ClientID     string // 客户端唯一标识
	Username     string
	Password     string
	KeepAlive    int  // 心跳间隔（秒），默认 60
	CleanSession bool // 是否清除会话，默认 true
}

// Handler MQTT 消息处理函数
type Handler func(topic string, payload []byte)

// Service MQTT 服务接口（基础设施层实现）
type Service interface {
	// Connect 连接到 MQTT Broker
	Connect(ctx context.Context) error
	// Disconnect 断开连接
	Disconnect()
	// Publish 发布消息
	Publish(ctx context.Context, topic string, payload []byte, qos byte) error
	// Subscribe 订阅主题（可多个 handler，按主题区分）
	Subscribe(ctx context.Context, topic string, qos byte, handler Handler) error
	// Unsubscribe 取消订阅
	Unsubscribe(ctx context.Context, topic string) error
	// IsConnected 是否已连接
	IsConnected() bool
}

// DeviceID 固件固定的设备 ID（写死在主题中，见固件 app_config.h）
const DeviceID = "device"

// Topic 主题常量（对齐固件 app_config.h / MqttController 定义）
const (
	// 【设备端 → Server 端】状态上报（固件 publishStatus 载荷）
	TopicDeviceStatus = "esp32/" + DeviceID + "/status"
	// 【设备端 → Server 端】日志上报
	TopicDeviceLog = "esp32/" + DeviceID + "/log"
	// 【Server 端 → 设备端】指令下发（纯文本，见固件 handleMessage）
	TopicDeviceCmd = "esp32/" + DeviceID + "/cmd"
)

// DeviceStatus ESP32 状态上报（status topic 载荷）
// 字段与固件 MqttController::publishStatus 输出的 JSON 保持一致：
//
//	{"wifi":"connected","ssid":"...","ip":"...","rssi":-50,"uptime":10,"heap":123456}
type DeviceStatus struct {
	DeviceID  string `json:"device_id,omitempty"`  // 服务端从主题补全
	Timestamp int64  `json:"timestamp_ms,omitempty"` // 服务端接收时间补全

	// 固件上报字段
	Wifi   string `json:"wifi,omitempty"`   // connected | down
	SSID   string `json:"ssid,omitempty"`   // 所连 WiFi SSID
	IP     string `json:"ip,omitempty"`     // 设备 IP
	RSSI   int    `json:"rssi,omitempty"`   // WiFi 信号强度 (dBm)
	Uptime uint64 `json:"uptime,omitempty"` // 运行时长 (s)
	Heap   uint64 `json:"heap,omitempty"`   // 剩余堆内存 (B)

	// LED 状态（固件在 LED 变化时即时上报，并随心跳周期上报）
	LedMode   string `json:"led_mode,omitempty"`   // breath | solid | off
	LedColor  string `json:"led_color,omitempty"`  // RRGGBB
	LedBright uint8  `json:"led_bright,omitempty"` // 0-100
	LedSpeed  uint8  `json:"led_speed,omitempty"`  // 1-10

	// 温湿度（DHT11，固件每 2s 更新一次缓存，变化时即时上报）
	TempCelsius float64 `json:"temp_celsius,omitempty"` // 温度 (°C)
	Humidity    float64 `json:"humidity,omitempty"`     // 相对湿度 (%)
}

// DeviceLog ESP32 日志上报（log topic 载荷）
// 支持两种格式：
//   - JSON：{"level":"info","module":"wifi","message":"connected"}
//   - 纯文本：整体作为 message 内容，level/module 留空
type DeviceLog struct {
	DeviceID  string `json:"device_id,omitempty"` // 服务端从主题补全
	Timestamp int64  `json:"timestamp_ms,omitempty"`
	Level     string `json:"level,omitempty"`  // debug | info | warn | error
	Module    string `json:"module,omitempty"` // 来源模块，如 wifi / led
	Message   string `json:"message"`
}

// Command Server 下发的指令（cmd topic 载荷）
// 固件端为纯文本协议（见固件 MqttController::handleMessage），Cmd 即完整载荷，例如：
//
//	ping / restart / wifi:status
//	led:on / led:off
//	led:color:RRGGBB / led:bright:N / led:breath:on|off / led:speed:N
type Command struct {
	Cmd string `json:"cmd"` // 指令文本
}
