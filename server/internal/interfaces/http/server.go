// Package http HTTP 接口层：Web 控制台 + 指令下发 API + SSE 实时推送
package http

import (
	_ "embed"
	"encoding/json"
	"fmt"
	"log"
	"net/http"

	"go-server/internal/adapter"
	"go-server/internal/application"
	"go-server/internal/domain/mqtt"
	"go-server/internal/infrastructure/config"
)

//go:embed index.html
var indexHTML string

// Server HTTP 服务
type Server struct {
	cfg     *config.Config
	adapter *adapter.MQTTAdapter
	hub     *application.TelemetryHub
}

// NewServer 创建 HTTP 服务
func NewServer(cfg *config.Config, a *adapter.MQTTAdapter, hub *application.TelemetryHub) *Server {
	return &Server{cfg: cfg, adapter: a, hub: hub}
}

// Start 启动 HTTP 监听
func (s *Server) Start() error {
	mux := http.NewServeMux()
	mux.HandleFunc("GET /{$}", s.handleIndex)
	mux.HandleFunc("GET /api/devices", s.handleDevices)
	mux.HandleFunc("GET /api/devices/events", s.handleEvents)
	mux.HandleFunc("POST /api/device/{id}/command", s.handleCommand)
	mux.HandleFunc("GET /healthz", func(w http.ResponseWriter, _ *http.Request) {
		ok := "up"
		if !s.adapter.IsConnected() {
			ok = "down"
		}
		w.Write([]byte("mqtt:" + ok))
	})

	addr := fmt.Sprintf(":%d", s.cfg.Server.Port)
	log.Printf("[HTTP] listening on %s (console: http://localhost:%d/)", addr, s.cfg.Server.Port)
	return http.ListenAndServe(addr, mux)
}

// handleIndex 返回 Web 控制台页面
func (s *Server) handleIndex(w http.ResponseWriter, _ *http.Request) {
	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	w.Write([]byte(indexHTML))
}

// handleDevices GET /api/devices 返回所有设备最新状态
func (s *Server) handleDevices(w http.ResponseWriter, _ *http.Request) {
	w.Header().Set("Content-Type", "application/json")
	json.NewEncoder(w).Encode(s.hub.Snapshots())
}

// handleEvents GET /api/devices/events SSE 实时推送
func (s *Server) handleEvents(w http.ResponseWriter, r *http.Request) {
	flusher, ok := w.(http.Flusher)
	if !ok {
		http.Error(w, "streaming unsupported", http.StatusInternalServerError)
		return
	}
	w.Header().Set("Content-Type", "text/event-stream")
	w.Header().Set("Cache-Control", "no-cache")
	w.Header().Set("Connection", "keep-alive")

	ch, unsub := s.hub.Subscribe()
	defer unsub()

	// 先回放历史，再进入实时推送
	for _, ev := range s.hub.History() {
		if writeSSE(w, flusher, ev) != nil {
			return
		}
	}

	for {
		select {
		case ev := <-ch:
			if writeSSE(w, flusher, ev) != nil {
				return
			}
		case <-r.Context().Done():
			return
		}
	}
}

// writeSSE 以 SSE 格式写一条事件
func writeSSE(w http.ResponseWriter, f http.Flusher, ev application.Event) error {
	data, err := json.Marshal(ev)
	if err != nil {
		return err
	}
	if _, err := fmt.Fprintf(w, "data: %s\n\n", data); err != nil {
		return err
	}
	f.Flush()
	return nil
}

// commandRequest 指令下发请求体（纯文本协议，Cmd 即固件识别的指令）
type commandRequest struct {
	Cmd string `json:"cmd"`
}

// handleCommand POST /api/device/{id}/command
// 示例: curl -X POST localhost:18081/api/device/device/command -d '{"cmd":"led:color:ff0000"}'
// 固件支持的指令：ping / restart / wifi:status / led:on / led:off /
// led:color:RRGGBB / led:bright:N / led:breath:on|off / led:speed:N
func (s *Server) handleCommand(w http.ResponseWriter, r *http.Request) {
	deviceID := r.PathValue("id")

	var req commandRequest
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		http.Error(w, "invalid json body: "+err.Error(), http.StatusBadRequest)
		return
	}
	if req.Cmd == "" {
		http.Error(w, "cmd is required", http.StatusBadRequest)
		return
	}

	cmd := mqtt.Command{Cmd: req.Cmd}
	if err := s.adapter.SendCommand(r.Context(), deviceID, cmd); err != nil {
		http.Error(w, "send command failed: "+err.Error(), http.StatusInternalServerError)
		return
	}

	w.Header().Set("Content-Type", "application/json")
	json.NewEncoder(w).Encode(map[string]any{"ok": true, "cmd": cmd.Cmd, "topic": mqtt.TopicDeviceCmd})
}
