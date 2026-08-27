package config

import (
	"fmt"
	"os"
	"path/filepath"

	"gopkg.in/yaml.v3"
)

// Config 定义了整个服务的配置结构
// 你可以根据 IoT 业务需求在这里扩展字段
type Config struct {
	Server   ServerConfig   `yaml:"server"`
	Database DatabaseConfig `yaml:"database"`
	MQTT     MQTTConfig     `yaml:"mqtt"`
	LogFile  LogFileConfig  `yaml:"logfile"`
}

// ServerConfig Web 服务或 gRPC 服务配置
type ServerConfig struct {
	Port int    `yaml:"port"`
	Mode string `yaml:"mode"` // debug, release
}

// DatabaseConfig 数据库配置 (假设使用 MySQL 或 Postgres)
type DatabaseConfig struct {
	Host     string `yaml:"host"`
	Port     int    `yaml:"port"`
	User     string `yaml:"user"`
	Password string `yaml:"password"`
	DBName   string `yaml:"dbname"`
}

// MQTTConfig IoT 核心配置
type MQTTConfig struct {
	BrokerURL    string `yaml:"broker_url"`
	ClientID     string `yaml:"client_id"`
	Username     string `yaml:"username"`
	Password     string `yaml:"password"`
	KeepAlive    int    `yaml:"keep_alive"`
	CleanSession bool   `yaml:"clean_session"`
}

// LogFileConfig 本地滚动事件日志存储配置
type LogFileConfig struct {
	Path     string `yaml:"path"`      // 日志文件路径，如 data/events.jsonl
	MaxLines int    `yaml:"max_lines"` // 保留的最大行数（超过 2 倍时滚动压缩）
}

// Load 读取并解析配置文件
// path: 配置文件路径，例如 "config.yaml"
func Load(path string) (*Config, error) {
	// 1. 读取文件内容（若当前目录找不到，向上级目录搜索，兼容在 cmd/ 等子目录运行）
	data, err := os.ReadFile(path)
	if err != nil {
		if p := findUpward(path); p != "" {
			data, err = os.ReadFile(p)
		}
		if err != nil {
			return nil, fmt.Errorf("读取配置文件失败 [%s]: %w", path, err)
		}
	}

	// 2. 解析 YAML
	var cfg Config
	if err := yaml.Unmarshal(data, &cfg); err != nil {
		return nil, fmt.Errorf("解析 YAML 失败: %w", err)
	}

	// 3. 简单的默认值处理 (可选)
	if cfg.Server.Port == 0 {
		cfg.Server.Port = 8080
	}
	if cfg.Server.Mode == "" {
		cfg.Server.Mode = "debug"
	}
	if cfg.MQTT.KeepAlive == 0 {
		cfg.MQTT.KeepAlive = 60
	}
	if cfg.MQTT.BrokerURL == "" {
		cfg.MQTT.BrokerURL = "tcp://:1883"
	}
	if cfg.LogFile.Path == "" {
		cfg.LogFile.Path = "data/events.jsonl"
	}
	if cfg.LogFile.MaxLines <= 0 {
		cfg.LogFile.MaxLines = 10000
	}

	return &cfg, nil
}

// findUpward 从当前工作目录向上级目录查找指定文件
func findUpward(name string) string {
	dir, err := os.Getwd()
	if err != nil {
		return ""
	}
	for {
		p := filepath.Join(dir, name)
		if _, err := os.Stat(p); err == nil {
			return p
		}
		parent := filepath.Dir(dir)
		if parent == dir {
			return ""
		}
		dir = parent
	}
}
