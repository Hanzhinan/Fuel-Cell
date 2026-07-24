package main

import (
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"log"
	"mime"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"time"
)

const (
	appName        = "NTP012 Local Service"
	appVersion     = "0.1.0"
	defaultAddress = "127.0.0.1:18080"
	dataDirName    = "NTP012_mini"
)

type servicePaths struct {
	DocumentsDir          string `json:"documentsDir"`
	DataDir               string `json:"dataDir"`
	LogsDir               string `json:"logsDir"`
	HydrogenRuntimeDir    string `json:"hydrogenRuntimeDir"`
	DiagnosticPackagesDir string `json:"diagnosticPackagesDir"`
	ConfigDir             string `json:"configDir"`
	FrontendDir           string `json:"frontendDir"`
}

func main() {
	address := flag.String("addr", defaultAddress, "HTTP listen address")
	frontendPath := flag.String("frontend", "", "frontend dist directory")
	noBrowser := flag.Bool("no-browser", false, "do not open browser on start")
	flag.Parse()

	_ = mime.AddExtensionType(".js", "text/javascript;charset=utf-8")
	refreshFrontendDistIfSourceAvailable(*frontendPath)

	url := fmt.Sprintf("http://%s/", *address)
	if openExistingServiceIfAvailable(url, *noBrowser) {
		return
	}

	paths, err := ensureDataDirs()
	if err != nil {
		log.Fatalf("prepare data directory failed: %v", err)
	}
	paths.FrontendDir = resolveFrontendDir(*frontendPath)

	mux := http.NewServeMux()
	registerAPI(mux, paths)
	registerFrontend(mux, paths.FrontendDir)

	server := &http.Server{
		Addr:              *address,
		Handler:           withCORS(mux),
		ReadHeaderTimeout: 5 * time.Second,
	}

	if !*noBrowser {
		go func() {
			time.Sleep(300 * time.Millisecond)
			if err := openAppPages(url); err != nil {
				log.Printf("open browser failed: %v", err)
			}
		}()
	}

	log.Printf("%s %s listening on %s", appName, appVersion, url)
	log.Printf("data directory: %s", paths.DataDir)
	if paths.FrontendDir == "" {
		log.Printf("frontend dist not found; run frontend build before using bundled UI")
	} else {
		log.Printf("serving frontend: %s", paths.FrontendDir)
	}

	if err := server.ListenAndServe(); err != nil && !errors.Is(err, http.ErrServerClosed) {
		log.Fatal(err)
	}
}

func openExistingServiceIfAvailable(url string, noBrowser bool) bool {
	client := http.Client{Timeout: 500 * time.Millisecond}
	response, err := client.Get(strings.TrimRight(url, "/") + "/api/health")
	if err != nil {
		return false
	}
	defer response.Body.Close()

	if response.StatusCode != http.StatusOK {
		return false
	}
	content, err := io.ReadAll(io.LimitReader(response.Body, 4096))
	if err != nil || !strings.Contains(string(content), appName) {
		return false
	}

	if !noBrowser {
		if err := openAppPages(url); err != nil {
			log.Printf("open browser failed: %v", err)
		}
	}
	log.Printf("%s is already running on %s", appName, url)
	return true
}

func openAppPages(url string) error {
	pages := []string{
		url,
		strings.TrimRight(url, "/") + "/#/mobile",
	}
	var firstErr error
	for index, pageURL := range pages {
		if index > 0 {
			time.Sleep(150 * time.Millisecond)
		}
		if err := openBrowser(pageURL); err != nil && firstErr == nil {
			firstErr = err
		}
	}
	return firstErr
}

func ensureDataDirs() (servicePaths, error) {
	documentsDir, err := getDocumentsDir()
	if err != nil {
		return servicePaths{}, err
	}

	paths := servicePaths{
		DocumentsDir:          documentsDir,
		DataDir:               filepath.Join(documentsDir, dataDirName),
		LogsDir:               filepath.Join(documentsDir, dataDirName, "logs"),
		HydrogenRuntimeDir:    filepath.Join(documentsDir, dataDirName, "hydrogen_runtime"),
		DiagnosticPackagesDir: filepath.Join(documentsDir, dataDirName, "diagnostic_packages"),
		ConfigDir:             filepath.Join(documentsDir, dataDirName, "config"),
	}

	for _, dir := range []string{
		paths.DataDir,
		paths.LogsDir,
		paths.HydrogenRuntimeDir,
		paths.DiagnosticPackagesDir,
		paths.ConfigDir,
	} {
		if err := os.MkdirAll(dir, 0755); err != nil {
			return servicePaths{}, err
		}
	}

	return paths, nil
}

func getDocumentsDir() (string, error) {
	if userProfile := os.Getenv("USERPROFILE"); userProfile != "" {
		return filepath.Join(userProfile, "Documents"), nil
	}
	homeDir, err := os.UserHomeDir()
	if err != nil {
		return "", err
	}
	return filepath.Join(homeDir, "Documents"), nil
}

func resolveFrontendDir(frontendPath string) string {
	candidates := make([]string, 0, 5)
	if frontendPath != "" {
		candidates = append(candidates, frontendPath)
	}
	if cwd, err := os.Getwd(); err == nil {
		candidates = append(candidates,
			filepath.Join(cwd, "..", "NTP012_Frontend", "dist"),
			filepath.Join(cwd, "NTP012_Frontend", "dist"),
		)
	}
	if executablePath, err := os.Executable(); err == nil {
		executableDir := filepath.Dir(executablePath)
		candidates = append(candidates,
			filepath.Join(executableDir, "NTP012_Frontend", "dist"),
			filepath.Join(executableDir, "frontend"),
			filepath.Join(executableDir, "dist"),
			filepath.Join(executableDir, "..", "NTP012_Frontend", "dist"),
		)
	}

	for _, candidate := range candidates {
		absolute, err := filepath.Abs(candidate)
		if err != nil {
			continue
		}
		if fileExists(filepath.Join(absolute, "index.html")) {
			return absolute
		}
	}
	return ""
}

func resolveFrontendSourceDir(frontendPath string) string {
	candidates := make([]string, 0, 6)
	if frontendPath != "" {
		candidates = append(candidates, frontendPath, filepath.Dir(frontendPath))
	}
	if cwd, err := os.Getwd(); err == nil {
		candidates = append(candidates,
			filepath.Join(cwd, "..", "NTP012_Frontend"),
			filepath.Join(cwd, "NTP012_Frontend"),
		)
	}
	if executablePath, err := os.Executable(); err == nil {
		executableDir := filepath.Dir(executablePath)
		candidates = append(candidates,
			filepath.Join(executableDir, "NTP012_Frontend"),
			filepath.Join(executableDir, "..", "NTP012_Frontend"),
		)
	}

	for _, candidate := range candidates {
		absolute, err := filepath.Abs(candidate)
		if err != nil {
			continue
		}
		if fileExists(filepath.Join(absolute, "package.json")) && fileExists(filepath.Join(absolute, "src", "main.ts")) {
			return absolute
		}
	}
	return ""
}

func refreshFrontendDistIfSourceAvailable(frontendPath string) {
	sourceDir := resolveFrontendSourceDir(frontendPath)
	if sourceDir == "" {
		return
	}

	sourceTime, err := newestFrontendSourceModTime(sourceDir)
	if err != nil {
		log.Printf("check frontend source failed: %v", err)
		return
	}
	distIndexPath := filepath.Join(sourceDir, "dist", "index.html")
	distInfo, err := os.Stat(distIndexPath)
	if err == nil && !distInfo.IsDir() && !sourceTime.After(distInfo.ModTime()) {
		return
	}

	npmPath, err := exec.LookPath("npm")
	if err != nil {
		log.Printf("frontend source is newer than dist, but npm was not found: %v", err)
		return
	}

	log.Printf("frontend source is newer than dist; running npm run build in %s", sourceDir)
	command := exec.Command(npmPath, "run", "build")
	command.Dir = sourceDir
	output, err := command.CombinedOutput()
	if err != nil {
		log.Printf("frontend build failed: %v\n%s", err, tailOutput(output, 4096))
		return
	}
	log.Printf("frontend dist refreshed")
}

func newestFrontendSourceModTime(sourceDir string) (time.Time, error) {
	var newest time.Time
	sourceItems := []string{
		"index.html",
		"package.json",
		"package-lock.json",
		"vite.config.ts",
		"tsconfig.json",
		"tsconfig.app.json",
		"src",
		"public",
	}

	for _, item := range sourceItems {
		path := filepath.Join(sourceDir, item)
		info, err := os.Stat(path)
		if errors.Is(err, os.ErrNotExist) {
			continue
		}
		if err != nil {
			return time.Time{}, err
		}
		if !info.IsDir() {
			if info.ModTime().After(newest) {
				newest = info.ModTime()
			}
			continue
		}
		if err := filepath.WalkDir(path, func(currentPath string, entry os.DirEntry, walkErr error) error {
			if walkErr != nil {
				return walkErr
			}
			name := entry.Name()
			if entry.IsDir() && (name == "node_modules" || name == "dist") {
				return filepath.SkipDir
			}
			info, err := entry.Info()
			if err != nil {
				return err
			}
			if info.ModTime().After(newest) {
				newest = info.ModTime()
			}
			return nil
		}); err != nil {
			return time.Time{}, err
		}
	}
	return newest, nil
}

func tailOutput(output []byte, limit int) string {
	if len(output) <= limit {
		return string(output)
	}
	return string(output[len(output)-limit:])
}

func registerAPI(mux *http.ServeMux, paths servicePaths) {
	mux.HandleFunc("/api/health", func(response http.ResponseWriter, request *http.Request) {
		if request.Method != http.MethodGet {
			http.Error(response, "method not allowed", http.StatusMethodNotAllowed)
			return
		}
		writeJSON(response, map[string]any{
			"app":     appName,
			"version": appVersion,
			"status":  "ok",
			"time":    time.Now().Format(time.RFC3339),
		})
	})

	mux.HandleFunc("/api/paths", func(response http.ResponseWriter, request *http.Request) {
		if request.Method != http.MethodGet {
			http.Error(response, "method not allowed", http.StatusMethodNotAllowed)
			return
		}
		writeJSON(response, paths)
	})

	mux.HandleFunc("/api/hydrogen-runtime", func(response http.ResponseWriter, request *http.Request) {
		if request.Method != http.MethodPut {
			http.Error(response, "method not allowed", http.StatusMethodNotAllowed)
			return
		}

		fileName, err := sanitizeDataFilePath(request.URL.Query().Get("file"))
		if err != nil {
			http.Error(response, err.Error(), http.StatusBadRequest)
			return
		}

		content, err := io.ReadAll(http.MaxBytesReader(response, request.Body, 50<<20))
		if err != nil {
			http.Error(response, "request body is too large", http.StatusRequestEntityTooLarge)
			return
		}

		targetPath := filepath.Join(paths.HydrogenRuntimeDir, fileName)
		if err := atomicWriteFile(targetPath, content); err != nil {
			http.Error(response, err.Error(), http.StatusInternalServerError)
			return
		}

		writeJSON(response, map[string]any{
			"ok":   true,
			"path": targetPath,
		})
	})
}

func registerFrontend(mux *http.ServeMux, frontendDir string) {
	mux.HandleFunc("/", func(response http.ResponseWriter, request *http.Request) {
		if strings.HasPrefix(request.URL.Path, "/api/") {
			http.NotFound(response, request)
			return
		}
		if frontendDir == "" {
			writeMissingFrontendPage(response)
			return
		}

		cleanPath := filepath.Clean(strings.TrimPrefix(request.URL.Path, "/"))
		if cleanPath == "." {
			cleanPath = "index.html"
		}
		if strings.HasPrefix(cleanPath, "..") {
			http.ServeFile(response, request, filepath.Join(frontendDir, "index.html"))
			return
		}

		filePath := filepath.Join(frontendDir, cleanPath)
		if info, err := os.Stat(filePath); err == nil && !info.IsDir() {
			http.ServeFile(response, request, filePath)
			return
		}
		http.ServeFile(response, request, filepath.Join(frontendDir, "index.html"))
	})
}

func withCORS(next http.Handler) http.Handler {
	return http.HandlerFunc(func(response http.ResponseWriter, request *http.Request) {
		response.Header().Set("Access-Control-Allow-Origin", "*")
		response.Header().Set("Access-Control-Allow-Methods", "GET,PUT,OPTIONS")
		response.Header().Set("Access-Control-Allow-Headers", "content-type")
		if request.Method == http.MethodOptions {
			response.WriteHeader(http.StatusNoContent)
			return
		}
		next.ServeHTTP(response, request)
	})
}

func sanitizeDataFilePath(fileName string) (string, error) {
	normalizedName := strings.ReplaceAll(strings.TrimSpace(fileName), "\\", "/")
	parts := strings.Split(normalizedName, "/")
	if len(parts) == 0 {
		return "", errors.New("missing file name")
	}
	for _, part := range parts {
		if part == "" || part == "." || part == ".." || part != filepath.Base(part) {
			return "", errors.New("invalid file path")
		}
		if strings.ContainsAny(part, `<>:"|?*`) {
			return "", errors.New("invalid file path")
		}
	}
	lowerName := strings.ToLower(parts[len(parts)-1])
	if !strings.HasSuffix(lowerName, ".csv") && !strings.HasSuffix(lowerName, ".json") {
		return "", errors.New("file name must end with .csv or .json")
	}
	return filepath.Join(parts...), nil
}

func atomicWriteFile(targetPath string, content []byte) error {
	if err := os.MkdirAll(filepath.Dir(targetPath), 0755); err != nil {
		return err
	}
	tempPath := targetPath + ".tmp"
	if err := os.WriteFile(tempPath, content, 0644); err != nil {
		return err
	}
	return os.Rename(tempPath, targetPath)
}

func writeJSON(response http.ResponseWriter, value any) {
	response.Header().Set("content-type", "application/json;charset=utf-8")
	if err := json.NewEncoder(response).Encode(value); err != nil {
		log.Printf("write json failed: %v", err)
	}
}

func writeMissingFrontendPage(response http.ResponseWriter) {
	response.Header().Set("content-type", "text/html;charset=utf-8")
	_, _ = response.Write([]byte(`<!doctype html>
<html lang="zh-CN">
<head><meta charset="utf-8"><title>NTP012 Local Service</title></head>
<body style="font-family:system-ui,Segoe UI,sans-serif;padding:32px;color:#17233f">
<h1>NTP012 本地服务已启动</h1>
<p>未找到前端 dist。请先在 NTP012_Frontend 执行 <code>npm run build</code>，或用 <code>-frontend</code> 指定 dist 目录。</p>
<p>本地日志目录已自动创建，可访问 <a href="/api/paths">/api/paths</a> 查看。</p>
</body>
</html>`))
}

func fileExists(path string) bool {
	info, err := os.Stat(path)
	return err == nil && !info.IsDir()
}

func openBrowser(url string) error {
	switch runtime.GOOS {
	case "windows":
		return exec.Command("cmd", "/c", "start", "", url).Start()
	case "darwin":
		return exec.Command("open", url).Start()
	default:
		return exec.Command("xdg-open", url).Start()
	}
}
