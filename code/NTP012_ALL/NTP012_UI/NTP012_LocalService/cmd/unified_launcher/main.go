package main

import (
	"fmt"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"syscall"
	"time"
)

const (
	gatewayURL       = "http://127.0.0.1:8080/api/status"
	localServiceName = "NTP012_LocalService.exe"
	gatewayName      = "NTP012Gateway.exe"
)

func main() {
	rootDir, err := executableDir()
	if err != nil {
		writeLog(".", fmt.Sprintf("resolve launcher path failed: %v", err))
		return
	}

	logPath := filepath.Join(rootDir, "logs", "NTP012_Start.log")
	writeLogFile(logPath, "launcher starting")

	gatewayPath := filepath.Join(rootDir, "ntp012_gateway", gatewayName)
	if !gatewayHealthy() {
		startDetached(logPath, gatewayPath, filepath.Dir(gatewayPath))
		time.Sleep(300 * time.Millisecond)
	} else {
		writeLogFile(logPath, "gateway already running")
	}

	servicePath := filepath.Join(rootDir, "NTP012_LocalService", localServiceName)
	startDetached(logPath, servicePath, filepath.Dir(servicePath))
}

func executableDir() (string, error) {
	executablePath, err := os.Executable()
	if err != nil {
		return "", err
	}
	return filepath.Dir(executablePath), nil
}

func gatewayHealthy() bool {
	client := http.Client{Timeout: 500 * time.Millisecond}
	response, err := client.Get(gatewayURL)
	if err != nil {
		return false
	}
	defer response.Body.Close()
	return response.StatusCode == http.StatusOK
}

func startDetached(logPath string, executablePath string, workDir string) {
	if _, err := os.Stat(executablePath); err != nil {
		writeLogFile(logPath, fmt.Sprintf("missing executable: %s (%v)", executablePath, err))
		return
	}

	command := exec.Command(executablePath)
	command.Dir = workDir
	if runtime.GOOS == "windows" {
		command.SysProcAttr = &syscall.SysProcAttr{CreationFlags: 0x08000000}
	}

	if err := command.Start(); err != nil {
		writeLogFile(logPath, fmt.Sprintf("start failed: %s (%v)", executablePath, err))
		return
	}
	writeLogFile(logPath, fmt.Sprintf("started: %s", executablePath))
}

func writeLog(dir string, message string) {
	writeLogFile(filepath.Join(dir, "NTP012_Start.log"), message)
}

func writeLogFile(logPath string, message string) {
	_ = os.MkdirAll(filepath.Dir(logPath), 0755)
	file, err := os.OpenFile(logPath, os.O_CREATE|os.O_WRONLY|os.O_APPEND, 0644)
	if err != nil {
		return
	}
	defer file.Close()
	_, _ = fmt.Fprintf(file, "%s %s\n", time.Now().Format(time.RFC3339), message)
}
