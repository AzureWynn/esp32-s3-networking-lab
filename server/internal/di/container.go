// Package di 依赖注入容器（组合根）
package di

import (
	"encoding/json"
	"fmt"
	"log"

	"go-server/internal/adapter"
	"go-server/internal/application"
	"go-server/internal/domain/mqtt"
	"go-server/internal/infrastructure/config"
	"go-server/internal/infrastructure/filelog"
	"go-server/internal/infrastructure/mqttclient"
)

// Container 服务容器，聚合所有组件
type Container struct {
	Config  *config.Config
	MQTT    *mqttclient.Client
	Adapter *adapter.MQTTAdapter
	Hub     *application.TelemetryHub
	LogFile *filelog.Writer
}

// InitContainer 组装依赖
func InitContainer(cfg *config.Config) (*Container, error) {
	client := mqttclient.New(mqtt.Config{
		BrokerURL:    cfg.MQTT.BrokerURL,
		ClientID:     cfg.MQTT.ClientID,
		Username:     cfg.MQTT.Username,
		Password:     cfg.MQTT.Password,
		KeepAlive:    cfg.MQTT.KeepAlive,
		CleanSession: cfg.MQTT.CleanSession,
	})

	hub := application.NewTelemetryHub()

	// 本地滚动文件日志：写入 + 启动时回放历史
	writer, err := filelog.New(cfg.LogFile.Path, cfg.LogFile.MaxLines)
	if err != nil {
		return nil, fmt.Errorf("init file log failed: %w", err)
	}
	hub.SetPersister(func(ev application.Event) {
		b, err := json.Marshal(ev)
		if err != nil {
			log.Printf("[LOG] marshal event failed: %v", err)
			return
		}
		if err := writer.AppendLine(b); err != nil {
			log.Printf("[LOG] append event failed: %v", err)
		}
	})
	hub.LoadHistory(replayHistory(writer))

	adapter := adapter.NewMQTTAdapter(client)
	adapter.SetSink(hub)

	return &Container{
		Config:  cfg,
		MQTT:    client,
		Adapter: adapter,
		Hub:     hub,
		LogFile: writer,
	}, nil
}

// replayHistory 从滚动文件读取历史事件并反序列化
func replayHistory(w *filelog.Writer) []application.Event {
	lines := w.Lines()
	events := make([]application.Event, 0, len(lines))
	for _, line := range lines {
		var ev application.Event
		if err := json.Unmarshal(line, &ev); err != nil {
			continue
		}
		events = append(events, ev)
	}
	return events
}

// Close 释放资源
func (c *Container) Close() {
	if c.LogFile != nil {
		if err := c.LogFile.Close(); err != nil {
			log.Printf("file log close failed: %v", err)
		}
	}
	if c.Adapter != nil {
		c.Adapter.Stop()
	}
	log.Println("Container closed")
}
