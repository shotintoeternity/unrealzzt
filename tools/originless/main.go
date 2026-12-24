// originless relays HTTP and WebSocket traffic to the ZZTMMO server with the
// Origin header removed, and serves the game's sound to a browser.
//
// Unreal's Linux WebSocket client (libwebsockets) sends the bare server
// address as its Origin, such as "127.0.0.1", with no scheme. The server's
// origin check needs a URL there and refuses the upgrade ("ws upgrade
// forbidden"), while a client sending no Origin at all is accepted. Native
// clients have no page origin to protect, so the relay drops the header.
//
// The remote desktop carries no audio, so /unreal-audio streams what the
// pod's PulseAudio plays (the game's sound, through SDL) as MP3, about a
// second behind, and /unreal-listen is a page that plays it.
//
//	originless -listen 0.0.0.0:8081 -to 127.0.0.1:8083
package main

import (
	"flag"
	"io"
	"log"
	"net/http"
	"net/http/httputil"
	"net/url"
	"os/exec"
)

const listenPage = `<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>UnrealZZT sound</title>
<style>body{background:#0000aa;color:#ffff55;font:20px monospace;text-align:center;padding-top:15vh}
button{font:24px monospace;background:#aaaaaa;color:#000;border:0;padding:12px 28px;cursor:pointer}</style></head>
<body><p>The game's sound, about a second behind the picture.</p>
<button onclick="var a=document.getElementById('a');a.src='/unreal-audio?'+Date.now();a.play();this.textContent='Playing'">Play sound</button>
<audio id="a"></audio></body></html>`

func audio(w http.ResponseWriter, r *http.Request) {
	cmd := exec.CommandContext(r.Context(), "sh", "-c",
		"parec -d @DEFAULT_MONITOR@ --format=s16le --rate=44100 --channels=2 --latency-msec=20 | "+
			"ffmpeg -loglevel error -f s16le -ar 44100 -ac 2 -i - -c:a libmp3lame -b:a 128k -flush_packets 1 -f mp3 -")
	out, err := cmd.StdoutPipe()
	if err != nil {
		http.Error(w, err.Error(), http.StatusInternalServerError)
		return
	}
	if err := cmd.Start(); err != nil {
		http.Error(w, err.Error(), http.StatusInternalServerError)
		return
	}
	defer cmd.Wait()
	w.Header().Set("Content-Type", "audio/mpeg")
	w.Header().Set("Cache-Control", "no-store")
	flusher, _ := w.(http.Flusher)
	buf := make([]byte, 4096)
	for {
		n, err := out.Read(buf)
		if n > 0 {
			if _, werr := w.Write(buf[:n]); werr != nil {
				return
			}
			if flusher != nil {
				flusher.Flush()
			}
		}
		if err == io.EOF || err != nil {
			return
		}
	}
}

func main() {
	listen := flag.String("listen", "0.0.0.0:8081", "address to listen on")
	to := flag.String("to", "127.0.0.1:8083", "ZZTMMO server address")
	flag.Parse()
	target := &url.URL{Scheme: "http", Host: *to}
	proxy := httputil.NewSingleHostReverseProxy(target)
	base := proxy.Director
	proxy.Director = func(r *http.Request) {
		base(r)
		r.Header.Del("Origin")
		r.Host = *to
	}
	mux := http.NewServeMux()
	mux.HandleFunc("/unreal-audio", audio)
	mux.HandleFunc("/unreal-listen", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "text/html; charset=utf-8")
		io.WriteString(w, listenPage)
	})
	mux.Handle("/", proxy)
	log.Printf("relaying %s to %s without Origin; sound at /unreal-listen", *listen, *to)
	log.Fatal(http.ListenAndServe(*listen, mux))
}
