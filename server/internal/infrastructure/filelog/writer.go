// Package filelog 基于本地文件的滚动事件日志存储（无需数据库）
// 以 JSON Lines 格式追加写入，超过 maxLines 后压缩为最近 maxLines 条。
package filelog

import (
	"bufio"
	"os"
	"path/filepath"
	"strings"
	"sync"
)

// Writer 滚动文件写入器，线程安全
type Writer struct {
	mu        sync.Mutex
	path      string
	f         *os.File
	maxLines  int
	lineCount int
}

// New 打开（或创建）日志文件，并统计已有行数
func New(path string, maxLines int) (*Writer, error) {
	if path == "" {
		path = "data/events.jsonl"
	}
	if maxLines <= 0 {
		maxLines = 10000
	}
	if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
		return nil, err
	}
	f, err := os.OpenFile(path, os.O_CREATE|os.O_WRONLY|os.O_APPEND, 0o644)
	if err != nil {
		return nil, err
	}
	w := &Writer{path: path, f: f, maxLines: maxLines}
	w.lineCount = w.countLines()
	return w, nil
}

// countLines 统计文件当前行数
func (w *Writer) countLines() int {
	f, err := os.Open(w.path)
	if err != nil {
		return 0
	}
	defer f.Close()
	sc := bufio.NewScanner(f)
	sc.Buffer(make([]byte, 64*1024), 1024*1024)
	n := 0
	for sc.Scan() {
		n++
	}
	return n
}

// AppendLine 追加一行（自动补换行），行数超限时滚动压缩
func (w *Writer) AppendLine(line []byte) error {
	w.mu.Lock()
	defer w.mu.Unlock()

	if _, err := w.f.Write(append(line, '\n')); err != nil {
		return err
	}
	w.lineCount++
	if w.lineCount >= 2*w.maxLines {
		return w.compact()
	}
	return nil
}

// compact 重写文件，仅保留最近 maxLines 行（删除最旧的部分）
func (w *Writer) compact() error {
	data, err := os.ReadFile(w.path)
	if err != nil {
		return err
	}
	lines := strings.Split(string(data), "\n")
	if len(lines) > 0 && lines[len(lines)-1] == "" {
		lines = lines[:len(lines)-1]
	}
	if len(lines) > w.maxLines {
		lines = lines[len(lines)-w.maxLines:]
	}
	if err := w.f.Close(); err != nil {
		return err
	}
	f, err := os.OpenFile(w.path, os.O_CREATE|os.O_WRONLY|os.O_TRUNC, 0o644)
	if err != nil {
		return err
	}
	// 压缩后以换行结尾，保证下一次 AppendLine 不会与最后一行粘连
	if _, err := f.WriteString(strings.Join(lines, "\n") + "\n"); err != nil {
		f.Close()
		return err
	}
	if err := f.Close(); err != nil {
		return err
	}
	f, err = os.OpenFile(w.path, os.O_CREATE|os.O_WRONLY|os.O_APPEND, 0o644)
	if err != nil {
		return err
	}
	w.f = f
	w.lineCount = len(lines)
	return nil
}

// Lines 读取文件中的所有行（供启动时回放历史）
func (w *Writer) Lines() [][]byte {
	w.mu.Lock()
	defer w.mu.Unlock()
	f, err := os.Open(w.path)
	if err != nil {
		return nil
	}
	defer f.Close()
	sc := bufio.NewScanner(f)
	sc.Buffer(make([]byte, 64*1024), 1024*1024)
	var out [][]byte
	for sc.Scan() {
		out = append(out, append([]byte(nil), sc.Bytes()...))
	}
	return out
}

// Close 关闭文件
func (w *Writer) Close() error {
	w.mu.Lock()
	defer w.mu.Unlock()
	return w.f.Close()
}
