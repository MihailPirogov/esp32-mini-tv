// minitv-relay: lazy MJPEG + MP3 relay of rtmp live/metr for ESP32 mini TV.
package main

import (
	"bufio"
	"bytes"
	"crypto/subtle"
	"flag"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"os"
	"os/exec"
	"regexp"
	"strings"
	"sync"
	"time"
)

var (
	ffmpeg = flag.String("ffmpeg", "ffmpeg", "ffmpeg path")
	src    = flag.String("src", "rtmp://127.0.0.1/live/metr", "source")
	listen = flag.String("listen", ":8090", "listen")
	vf     = flag.String("vf", "fps=12,scale=280:-2:flags=bilinear", "video filter")
	q      = flag.String("q", "7", "jpeg qscale")
	abr    = flag.String("abr", "48k", "mp3 bitrate")
	keyF   = flag.String("keyfile", "key.txt", "file with the access key for non-LAN clients (empty = LAN only)")
	logF   = flag.String("log", "relay.log", "log file (empty = stderr)")
)

// hub runs a producer only while subscribers exist.
type hub struct {
	name  string
	args  func() []string
	split func(r *bufio.Reader, emit func([]byte)) error
	mu    sync.Mutex
	subs  map[chan []byte]bool
	run   bool
	last  []byte
}

func (h *hub) sub() chan []byte {
	c := make(chan []byte, 8)
	h.mu.Lock()
	h.subs[c] = true
	if !h.run {
		h.run = true
		go h.loop()
	}
	h.mu.Unlock()
	return c
}
func (h *hub) unsub(c chan []byte) { h.mu.Lock(); delete(h.subs, c); h.mu.Unlock() }
func (h *hub) n() int              { h.mu.Lock(); defer h.mu.Unlock(); return len(h.subs) }

func (h *hub) loop() {
	idle := time.Time{}
	for {
		if h.n() == 0 {
			if idle.IsZero() {
				idle = time.Now()
			}
			if time.Since(idle) > 10*time.Second {
				h.mu.Lock()
				if len(h.subs) == 0 {
					h.run = false
					h.mu.Unlock()
					log.Printf("[%s] idle, stopped", h.name)
					return
				}
				h.mu.Unlock()
			}
			time.Sleep(time.Second)
			continue
		}
		idle = time.Time{}
		cmd := exec.Command(*ffmpeg, h.args()...)
		out, _ := cmd.StdoutPipe()
		cmd.Stderr = io.Discard
		if err := cmd.Start(); err != nil {
			log.Printf("[%s] start: %v", h.name, err)
			time.Sleep(3 * time.Second)
			continue
		}
		log.Printf("[%s] ffmpeg started pid %d", h.name, cmd.Process.Pid)
		done := make(chan struct{})
		go func() { // stop ffmpeg when no clients for 10s
			t := time.NewTicker(time.Second)
			defer t.Stop()
			z := 0
			for {
				select {
				case <-done:
					return
				case <-t.C:
					if h.n() == 0 {
						z++
					} else {
						z = 0
					}
					if z > 10 {
						cmd.Process.Kill()
						return
					}
				}
			}
		}()
		h.split(bufio.NewReaderSize(out, 1<<16), func(b []byte) {
			h.mu.Lock()
			h.last = b
			for c := range h.subs {
				select {
				case c <- b:
				default: // slow client: drop
				}
			}
			h.mu.Unlock()
		})
		close(done)
		cmd.Process.Kill()
		cmd.Wait()
		log.Printf("[%s] ffmpeg exited, retry in 3s", h.name)
		time.Sleep(3 * time.Second)
	}
}

func splitJPEG(r *bufio.Reader, emit func([]byte)) error {
	var buf bytes.Buffer
	in := false
	var prev byte
	for {
		b, err := r.ReadByte()
		if err != nil {
			return err
		}
		if !in {
			if prev == 0xFF && b == 0xD8 {
				in = true
				buf.Reset()
				buf.Write([]byte{0xFF, 0xD8})
			}
		} else {
			buf.WriteByte(b)
			if prev == 0xFF && b == 0xD9 {
				emit(append([]byte(nil), buf.Bytes()...))
				in = false
				b = 0
			}
		}
		prev = b
	}
}

func splitChunks(r *bufio.Reader, emit func([]byte)) error {
	p := make([]byte, 2048)
	for {
		n, err := r.Read(p)
		if n > 0 {
			emit(append([]byte(nil), p[:n]...))
		}
		if err != nil {
			return err
		}
	}
}

var (
	key    string
	maxCli = flag.Int("max", 10, "max total stream clients")
	perIP  = flag.Int("perip", 2, "max stream clients per IP")
	cliMu  sync.Mutex
	cliIP  = map[string]int{}
	cliTot int
)

func ipOf(r *http.Request) string { h, _, _ := net.SplitHostPort(r.RemoteAddr); return h }

func lan(r *http.Request) bool {
	host := ipOf(r)
	if ip := net.ParseIP(host); ip != nil && (ip.IsPrivate() || ip.IsLoopback()) {
		return true
	}
	return key != "" && subtle.ConstantTimeCompare([]byte(r.URL.Query().Get("key")), []byte(key)) == 1
}

// acquire a client slot; returns release func or nil when over limit
func acquire(r *http.Request) func() {
	ip := ipOf(r)
	cliMu.Lock()
	defer cliMu.Unlock()
	if cliTot >= *maxCli || cliIP[ip] >= *perIP {
		return nil
	}
	cliTot++
	cliIP[ip]++
	return func() {
		cliMu.Lock()
		cliTot--
		if cliIP[ip]--; cliIP[ip] <= 0 {
			delete(cliIP, ip)
		}
		cliMu.Unlock()
	}
}

var (
	weatherURL   = flag.String("weather", "https://metr12.ru/pogoda/widget.html", "METR weather widget URL")
	tempCacheFor = flag.Duration("temp-cache", 8*time.Minute, "weather cache TTL")
	tempMu       sync.Mutex
	tempVal      float64
	tempAt       time.Time
	tempOK       bool
	tempRe       = regexp.MustCompile(`(?s)(?:w-temp|main-temp)[^>]*>\s*([+-]?\d+(?:\.\d+)?)`)
)

func lookupTemp() (float64, error) {
	tempMu.Lock()
	if tempOK && time.Since(tempAt) < *tempCacheFor {
		v := tempVal
		tempMu.Unlock()
		return v, nil
	}
	tempMu.Unlock()
	cli := &http.Client{Timeout: 8 * time.Second}
	resp, err := cli.Get(*weatherURL)
	if err != nil {
		return 0, err
	}
	defer resp.Body.Close()
	body, err := io.ReadAll(io.LimitReader(resp.Body, 64*1024))
	if err != nil {
		return 0, err
	}
	if resp.StatusCode != 200 {
		return 0, fmt.Errorf("weather HTTP %d", resp.StatusCode)
	}
	m := tempRe.FindSubmatch(body)
	if m == nil {
		return 0, fmt.Errorf("temperature not found")
	}
	var v float64
	if _, err := fmt.Sscanf(string(m[1]), "%f", &v); err != nil {
		return 0, err
	}
	if v < -80 || v > 80 {
		return 0, fmt.Errorf("temperature out of range: %v", v)
	}
	tempMu.Lock()
	tempVal, tempAt, tempOK = v, time.Now(), true
	tempMu.Unlock()
	return v, nil
}

func main() {
	flag.Parse()
	in := []string{"-hide_banner", "-loglevel", "error", "-rw_timeout", "10000000", "-i", *src}
	video := &hub{name: "mjpg", subs: map[chan []byte]bool{}, split: splitJPEG, args: func() []string {
		return append(append([]string{}, in...), "-an", "-vf", *vf, "-c:v", "mjpeg", "-q:v", *q, "-pix_fmt", "yuvj420p", "-f", "image2pipe", "pipe:1")
	}}
	audio := &hub{name: "mp3", subs: map[chan []byte]bool{}, split: splitChunks, args: func() []string {
		return append(append([]string{}, in...), "-vn", "-ac", "1", "-ar", "44100", "-c:a", "libmp3lame", "-b:a", *abr, "-f", "mp3", "pipe:1")
	}}
	http.HandleFunc("/metr.mjpg", func(w http.ResponseWriter, r *http.Request) {
		if !lan(r) {
			http.Error(w, "forbidden", 403)
			return
		}
		rel := acquire(r)
		if rel == nil {
			http.Error(w, "too many clients", 429)
			return
		}
		defer rel()
		c := video.sub()
		defer video.unsub(c)
		w.Header().Set("Content-Type", "multipart/x-mixed-replace; boundary=frame")
		w.Header().Set("Cache-Control", "no-cache")
		f, _ := w.(http.Flusher)
		for {
			select {
			case <-r.Context().Done():
				return
			case b := <-c:
				if _, err := fmt.Fprintf(w, "--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %d\r\n\r\n", len(b)); err != nil {
					return
				}
				if _, err := w.Write(append(b, '\r', '\n')); err != nil {
					return
				}
				f.Flush()
			case <-time.After(30 * time.Second):
				return
			}
		}
	})
	http.HandleFunc("/metr.jpg", func(w http.ResponseWriter, r *http.Request) {
		if !lan(r) {
			http.Error(w, "forbidden", 403)
			return
		}
		rel := acquire(r)
		if rel == nil {
			http.Error(w, "too many clients", 429)
			return
		}
		defer rel()
		c := video.sub()
		defer video.unsub(c)
		select {
		case b := <-c:
			w.Header().Set("Content-Type", "image/jpeg")
			w.Write(b)
		case <-time.After(20 * time.Second):
			http.Error(w, "no frame", 504)
		}
	})
	http.HandleFunc("/metr.mp3", func(w http.ResponseWriter, r *http.Request) {
		if !lan(r) {
			http.Error(w, "forbidden", 403)
			return
		}
		rel := acquire(r)
		if rel == nil {
			http.Error(w, "too many clients", 429)
			return
		}
		defer rel()
		c := audio.sub()
		defer audio.unsub(c)
		w.Header().Set("Content-Type", "audio/mpeg")
		w.Header().Set("Cache-Control", "no-cache")
		f, _ := w.(http.Flusher)
		for {
			select {
			case <-r.Context().Done():
				return
			case b := <-c:
				if _, err := w.Write(b); err != nil {
					return
				}
				f.Flush()
			case <-time.After(30 * time.Second):
				return
			}
		}
	})
	http.HandleFunc("/temp", func(w http.ResponseWriter, r *http.Request) {
		if !lan(r) {
			http.Error(w, "forbidden", 403)
			return
		}
		v, err := lookupTemp()
		if err != nil {
			log.Printf("temp: %v", err)
			http.Error(w, "temp unavailable", 503)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.Header().Set("Cache-Control", "max-age=60")
		fmt.Fprintf(w, "{\"t\":%.1f}\n", v)
	})
	http.HandleFunc("/", func(w http.ResponseWriter, r *http.Request) {
		if !lan(r) {
			http.Error(w, "forbidden", 403)
			return
		}
		fmt.Fprintf(w, "minitv relay\n/metr.mjpg clients=%d\n/metr.jpg\n/metr.mp3 clients=%d\n/temp\n", video.n(), audio.n())
	})
	if *logF != "" {
		if lf, _ := os.OpenFile(*logF, os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0644); lf != nil {
			log.SetOutput(lf)
		}
	}
	if kb, err := os.ReadFile(*keyF); *keyF != "" && err == nil {
		key = strings.TrimSpace(string(kb))
	}
	log.Printf("listening %s, key set=%v, max=%d perip=%d", *listen, key != "", *maxCli, *perIP)
	log.Fatal(http.ListenAndServe(*listen, nil))
}
