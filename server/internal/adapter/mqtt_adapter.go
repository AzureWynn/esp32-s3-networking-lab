// Package adapter 适配器层：将外部 MQTT Broker 的消息接入领域层
// 主题与协议对齐固件定义（见 domain/mqtt），服务端只解析与展示。
package adapter

import (
	"context"
	"encoding/json"
	"fmt"
	"log"
	"strings"
	"time"

	"go-server/internal/domain/mqtt"
)

// MessageSink 遥测事件接收接口（由应用层实现，如 TelemetryHub）
type MessageSink interface {
	OnDeviceStatus(st mqtt.DeviceStatus)
	OnDeviceLog(l mqtt.DeviceLog)
	OnCommandSent(deviceID string, cmd mqtt.Command)
}

// MQTTAdapter 负责连接 MQTT Broker，
// 订阅 ESP32 设备的上报（status/log），并向设备下发指令（cmd）。
type MQTTAdapter struct {
	client mqtt.Service
	sink   MessageSink
}

// NewMQTTAdapter 构造函数
func NewMQTTAdapter(client mqtt.Service) *MQTTAdapter {
	return &MQTTAdapter{client: client}
}

// SetSink 设置遥测事件接收者（Web 控制台数据源）
func (a *MQTTAdapter) SetSink(sink MessageSink) {
	a.sink = sink
}

// Start 连接 Broker 并订阅设备端相关主题
func (a *MQTTAdapter) Start(ctx context.Context) error {
	if err := a.client.Connect(ctx); err != nil {
		return fmt.Errorf("mqtt connect failed: %w", err)
	}

	// 设备端 → Server 端（主题见固件 app_config.h）
	if err := a.client.Subscribe(ctx, mqtt.TopicDeviceStatus, 0, a.handleDeviceStatus); err != nil {
		return err
	}
	if err := a.client.Subscribe(ctx, mqtt.TopicDeviceLog, 0, a.handleDeviceLog); err != nil {
		return err
	}

	log.Printf("[MQTT] subscribed: %s, %s", mqtt.TopicDeviceStatus, mqtt.TopicDeviceLog)
	return nil
}

// Stop 断开 Broker 连接
func (a *MQTTAdapter) Stop() {
	a.client.Disconnect()
}

// IsConnected 是否已连接 Broker
func (a *MQTTAdapter) IsConnected() bool {
	return a.client.IsConnected()
}

// SendCommand 向设备下发控制指令（纯文本协议，见固件 MqttController::handleMessage）
func (a *MQTTAdapter) SendCommand(ctx context.Context, deviceID string, cmd mqtt.Command) error {
	if cmd.Cmd == "" {
		return fmt.Errorf("cmd is required")
	}
	topic := mqtt.TopicDeviceCmd
	log.Printf("[MQTT] -> %s: %s", topic, cmd.Cmd)
	if a.sink != nil {
		a.sink.OnCommandSent(deviceID, cmd)
	}
	return a.client.Publish(ctx, topic, []byte(cmd.Cmd), 1)
}

// handleDeviceStatus 处理设备状态上报（固件 publishStatus 载荷）
func (a *MQTTAdapter) handleDeviceStatus(topic string, payload []byte) {
	var st mqtt.DeviceStatus
	if err := json.Unmarshal(payload, &st); err != nil {
		log.Printf("[MQTT] status parse failed (topic=%s): %v", topic, err)
		return
	}
	st.DeviceID = mqtt.DeviceID
	st.Timestamp = time.Now().UnixMilli()
	log.Printf("[MQTT] status  device=%s wifi=%s ssid=%s ip=%s rssi=%ddBm heap=%dKB uptime=%ds led=%s#%s temp=%.1f°C hum=%.0f%%",
		st.DeviceID, st.Wifi, st.SSID, st.IP, st.RSSI, st.Heap/1024, st.Uptime,
		st.LedMode, st.LedColor, st.TempCelsius, st.Humidity)
	if a.sink != nil {
		a.sink.OnDeviceStatus(st)
	}
}

// handleDeviceLog 处理设备日志上报
// 载荷可为 JSON（level/module/message）或纯文本
func (a *MQTTAdapter) handleDeviceLog(topic string, payload []byte) {
	var l mqtt.DeviceLog
	if err := json.Unmarshal(payload, &l); err != nil || l.Message == "" {
		l = mqtt.DeviceLog{Message: strings.TrimSpace(string(payload))}
	}
	l.DeviceID = mqtt.DeviceID
	log.Printf("[MQTT] log     device=%s level=%s module=%s msg=%q", l.DeviceID, l.Level, l.Module, l.Message)
	if a.sink != nil {
		a.sink.OnDeviceLog(l)
	}
}
