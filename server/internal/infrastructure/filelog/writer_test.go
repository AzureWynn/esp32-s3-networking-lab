package filelog

import (
	"os"
	"path/filepath"
	"testing"
)

func TestRolling(t *testing.T) {
	dir := t.TempDir()
	path := filepath.Join(dir, "events.jsonl")

	w, err := New(path, 10)
	if err != nil {
		t.Fatal(err)
	}
	defer w.Close()

	for i := 0; i < 100; i++ {
		if err := w.AppendLine([]byte("line-" + string(rune('0'+i%10)) + string(rune('0'+i/10)))); err != nil {
			t.Fatal(err)
		}
	}

	lines := w.Lines()
	if len(lines) != 10 {
		t.Fatalf("expected 10 lines after rolling, got %d", len(lines))
	}
	if string(lines[0]) != "line-09" {
		t.Fatalf("expected oldest kept line line-09, got %s", lines[0])
	}
	if string(lines[9]) != "line-99" {
		t.Fatalf("expected newest line line-99, got %s", lines[9])
	}

	data, err := os.ReadFile(path)
	if err != nil {
		t.Fatal(err)
	}
	if len(data) > 0 && data[len(data)-1] != '\n' {
		t.Fatal("file should end with newline")
	}
}

func TestAppendAfterRoll(t *testing.T) {
	dir := t.TempDir()
	w, err := New(filepath.Join(dir, "e.jsonl"), 5)
	if err != nil {
		t.Fatal(err)
	}
	defer w.Close()

	// 追加 9 行 x（尚未触发滚动），再追加 y 使行数达到 2*maxLines=10 触发滚动
	for i := 0; i < 9; i++ {
		if err := w.AppendLine([]byte("x")); err != nil {
			t.Fatal(err)
		}
	}
	if err := w.AppendLine([]byte("y")); err != nil {
		t.Fatal(err)
	}
	// 滚动后保留最近 maxLines 条且包含新行
	lines := w.Lines()
	if len(lines) != 5 {
		t.Fatalf("expected 5 lines, got %d", len(lines))
	}
	if string(lines[len(lines)-1]) != "y" {
		t.Fatalf("expected last line y, got %s", lines[len(lines)-1])
	}
	if string(lines[0]) != "x" {
		t.Fatalf("expected first line x, got %s", lines[0])
	}
}
