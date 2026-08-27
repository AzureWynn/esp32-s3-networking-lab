package main

import (
	"context"
	"errors"
	"log"
	"net/http"
	"os"
	"os/signal"
	"syscall"

	"go-server/internal/di"
	"go-server/internal/infrastructure/config"
	httpserver "go-server/internal/interfaces/http"
)

func main() {
	// 1. 加载配置
	cfg, err := config.Load("config.yaml")
	if err != nil {
		log.Fatalf("Failed to load config: %v", err)
	}

	// 2. 初始化 DI 容器
	container, err := di.InitContainer(cfg)
	if err != nil {
		log.Fatalf("Failed to init container: %v", err)
	}

	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()

	// 3. 启动 MQTT 适配器（连接 Broker，订阅设备上报）
	if err := container.Adapter.Start(ctx); err != nil {
		log.Fatalf("Failed to start MQTT adapter: %v", err)
	}
	log.Println("Server started, waiting for device messages...")

	// 4. 启动极简 HTTP 服务（Web 控制台 + 指令下发 API）
	srv := httpserver.NewServer(cfg, container.Adapter, container.Hub)
	go func() {
		if err := srv.Start(); err != nil && !errors.Is(err, http.ErrServerClosed) {
			log.Fatalf("HTTP server failed: %v", err)
		}
	}()

	// 5. 优雅退出
	sigCh := make(chan os.Signal, 1)
	signal.Notify(sigCh, syscall.SIGINT, syscall.SIGTERM)
	<-sigCh
	log.Println("Received signal, shutting down...")
	cancel()

	// 6. 资源清理
	container.Close()
	log.Println("Server stopped gracefully")
}
