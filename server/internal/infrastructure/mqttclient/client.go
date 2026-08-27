// Package mqttclient MQTT 客户端实现（DDD：基础设施层）
// 使用 eclipse/paho.mqtt.golang 库封装，纯 Go 实现。
package mqttclient

import (
	"context"
	"fmt"
	"log"
	"sync"
	"time"

	pahomqtt "github.com/eclipse/paho.mqtt.golang"

	"go-server/internal/domain/mqtt"
)

// subscription 记录已订阅的主题、QoS 与处理函数，用于断线重连后恢复订阅
type subscription struct {
	qos     byte
	handler mqtt.Handler
}

// Client MQTT 客户端实现
type Client struct {
	cfg    mqtt.Config
	client pahomqtt.Client
	mu     sync.RWMutex
	subs   map[string]subscription
}

// New 创建 MQTT 客户端
func New(cfg mqtt.Config) *Client {
	return &Client{
		cfg:  cfg,
		subs: make(map[string]subscription),
	}
}

// Connect 连接到 MQTT Broker
func (c *Client) Connect(ctx context.Context) error {
	opts := pahomqtt.NewClientOptions()
	opts.AddBroker(c.cfg.BrokerURL)
	opts.SetClientID(c.cfg.ClientID)
	opts.SetKeepAlive(time.Duration(c.cfg.KeepAlive) * time.Second)
	opts.SetCleanSession(c.cfg.CleanSession)
	opts.SetAutoReconnect(true)
	opts.SetConnectRetry(true)

	if c.cfg.Username != "" {
		opts.SetUsername(c.cfg.Username)
	}
	if c.cfg.Password != "" {
		opts.SetPassword(c.cfg.Password)
	}

	// 连接成功（含断线重连）后恢复所有订阅
	opts.SetOnConnectHandler(func(client pahomqtt.Client) {
		log.Printf("[MQTT] connected to %s (client_id=%s)", c.cfg.BrokerURL, c.cfg.ClientID)
		c.mu.RLock()
		for topic, sub := range c.subs {
			client.Subscribe(topic, sub.qos, func(_ pahomqtt.Client, msg pahomqtt.Message) {
				sub.handler(msg.Topic(), msg.Payload())
			})
		}
		c.mu.RUnlock()
	})

	// 连接断开回调（paho 会自动重连）
	opts.SetConnectionLostHandler(func(_ pahomqtt.Client, err error) {
		log.Printf("[MQTT] connection lost: %v", err)
	})

	c.client = pahomqtt.NewClient(opts)
	token := c.client.Connect()
	token.Wait()
	if token.Error() != nil {
		return fmt.Errorf("mqtt connect failed: %w", token.Error())
	}
	return nil
}

// Disconnect 断开连接
func (c *Client) Disconnect() {
	if c.client != nil && c.client.IsConnected() {
		c.client.Disconnect(1000)
	}
}

// Publish 发布消息
func (c *Client) Publish(ctx context.Context, topic string, payload []byte, qos byte) error {
	if !c.IsConnected() {
		return fmt.Errorf("mqtt not connected")
	}
	token := c.client.Publish(topic, qos, false, payload)
	token.Wait()
	if token.Error() != nil {
		return fmt.Errorf("mqtt publish failed: %w", token.Error())
	}
	return nil
}

// Subscribe 订阅主题
func (c *Client) Subscribe(ctx context.Context, topic string, qos byte, handler mqtt.Handler) error {
	if !c.IsConnected() {
		return fmt.Errorf("mqtt not connected")
	}

	c.mu.Lock()
	c.subs[topic] = subscription{qos: qos, handler: handler}
	c.mu.Unlock()

	token := c.client.Subscribe(topic, qos, func(_ pahomqtt.Client, msg pahomqtt.Message) {
		handler(msg.Topic(), msg.Payload())
	})
	token.Wait()
	if token.Error() != nil {
		return fmt.Errorf("mqtt subscribe failed: %w", token.Error())
	}
	return nil
}

// Unsubscribe 取消订阅
func (c *Client) Unsubscribe(ctx context.Context, topic string) error {
	if !c.IsConnected() {
		return fmt.Errorf("mqtt not connected")
	}

	c.mu.Lock()
	delete(c.subs, topic)
	c.mu.Unlock()

	token := c.client.Unsubscribe(topic)
	token.Wait()
	if token.Error() != nil {
		return fmt.Errorf("mqtt unsubscribe failed: %w", token.Error())
	}
	return nil
}

// IsConnected 是否已连接
func (c *Client) IsConnected() bool {
	return c.client != nil && c.client.IsConnected()
}

// 确保 Client 实现了 mqtt.Service 接口
var _ mqtt.Service = (*Client)(nil)
