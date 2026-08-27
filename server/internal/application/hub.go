// Package application 应用层：内存遥测中心，聚合设备状态并广播给 Web 订阅者
package application

import (
	"sort"
	"sync"
	"time"

	"go-server/internal/domain/mqtt"
)

const (
	// historyLimit 保留的历史事件条数
	historyLimit = 200
	// HeartbeatTimeout 设备离线判定阈值（设备心跳上报间隔通常为 10s）
	HeartbeatTimeout = 30 * time.Second
)

// Event 广播给 Web 控制台的事件
type Event struct {
	Type     string             `json:"type"` // status | log | command
	DeviceID string             `json:"device_id"`
	Status   *mqtt.DeviceStatus `json:"status,omitempty"`
	Log      *mqtt.DeviceLog    `json:"log,omitempty"`
	Command  *mqtt.Command      `json:"command,omitempty"`
	At       time.Time          `json:"at"`
}

// Snapshot 设备最新状态快照（供 GET /api/devices 返回）
type Snapshot struct {
	DeviceID string            `json:"device_id"`
	Status   mqtt.DeviceStatus `json:"status"`
	LastSeen time.Time         `json:"last_seen"`
	Online   bool              `json:"online"`
}

type deviceState struct {
	status   mqtt.DeviceStatus
	lastSeen time.Time
}

// TelemetryHub 内存遥测中心：记录设备最新状态、保留事件历史，并向 SSE 订阅者推送
type TelemetryHub struct {
	mu      sync.RWMutex
	devices map[string]deviceState
	history []Event
	subs    map[chan Event]struct{}
	persist func(Event) // 可选持久化钩子（写入本地滚动文件等）
}

// NewTelemetryHub 创建遥测中心
func NewTelemetryHub() *TelemetryHub {
	return &TelemetryHub{
		devices: make(map[string]deviceState),
		subs:    make(map[chan Event]struct{}),
	}
}

// SetPersister 设置事件持久化钩子（每次 emit 后调用，在锁外执行）
func (h *TelemetryHub) SetPersister(p func(Event)) {
	h.persist = p
}

// OnDeviceStatus 设备状态上报
func (h *TelemetryHub) OnDeviceStatus(st mqtt.DeviceStatus) {
	h.emit(Event{Type: "status", DeviceID: st.DeviceID, Status: &st})
}

// OnDeviceLog 设备日志上报
func (h *TelemetryHub) OnDeviceLog(l mqtt.DeviceLog) {
	h.emit(Event{Type: "log", DeviceID: l.DeviceID, Log: &l})
}

// OnCommandSent 下发指令
func (h *TelemetryHub) OnCommandSent(deviceID string, cmd mqtt.Command) {
	h.emit(Event{Type: "command", DeviceID: deviceID, Command: &cmd})
}

// emit 记录事件并广播给所有订阅者（非阻塞）
func (h *TelemetryHub) emit(ev Event) {
	ev.At = time.Now()

	h.mu.Lock()
	if ev.Status != nil {
		st := *ev.Status
		h.devices[st.DeviceID] = deviceState{status: st, lastSeen: ev.At}
	}
	h.history = append(h.history, ev)
	if len(h.history) > historyLimit {
		h.history = h.history[len(h.history)-historyLimit:]
	}
	for ch := range h.subs {
		select {
		case ch <- ev:
		default: // 订阅者消费慢则丢弃，避免阻塞
		}
	}
	h.mu.Unlock()

	if h.persist != nil {
		h.persist(ev)
	}
}

// LoadHistory 启动时将持久化的历史事件回放到内存（供 SSE 回放）
func (h *TelemetryHub) LoadHistory(events []Event) {
	h.mu.Lock()
	defer h.mu.Unlock()
	if len(events) > historyLimit {
		events = events[len(events)-historyLimit:]
	}
	h.history = append(h.history, events...)
}

// Subscribe 订阅实时事件，返回事件通道与取消函数
func (h *TelemetryHub) Subscribe() (<-chan Event, func()) {
	ch := make(chan Event, 64)
	h.mu.Lock()
	h.subs[ch] = struct{}{}
	h.mu.Unlock()
	return ch, func() {
		h.mu.Lock()
		delete(h.subs, ch)
		h.mu.Unlock()
	}
}

// Snapshots 返回所有设备的最新状态快照（按设备ID排序）
func (h *TelemetryHub) Snapshots() []Snapshot {
	h.mu.RLock()
	defer h.mu.RUnlock()
	out := make([]Snapshot, 0, len(h.devices))
	for id, ds := range h.devices {
		out = append(out, Snapshot{
			DeviceID: id,
			Status:   ds.status,
			LastSeen: ds.lastSeen,
			Online:   time.Since(ds.lastSeen) < HeartbeatTimeout,
		})
	}
	sort.Slice(out, func(i, j int) bool { return out[i].DeviceID < out[j].DeviceID })
	return out
}

// History 返回事件历史（副本）
func (h *TelemetryHub) History() []Event {
	h.mu.RLock()
	defer h.mu.RUnlock()
	out := make([]Event, len(h.history))
	copy(out, h.history)
	return out
}
