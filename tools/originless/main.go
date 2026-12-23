// originless relays HTTP and WebSocket traffic to the ZZTMMO server with the
// Origin header removed.
//
// Unreal's Linux WebSocket client (libwebsockets) sends the bare server
// address as its Origin, such as "127.0.0.1", with no scheme. The server's
// origin check needs a URL there and refuses the upgrade ("ws upgrade
// forbidden"), while a client sending no Origin at all is accepted. Native
// clients have no page origin to protect, so the relay drops the header.
//
//	originless -listen 0.0.0.0:8081 -to 127.0.0.1:8083
package main

import (
	"flag"
	"log"
	"net/http"
	"net/http/httputil"
	"net/url"
)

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
		// The server compares nothing against Host once Origin is gone, but
		// keep it the server's own so its links and logs read right.
		r.Host = *to
	}
	log.Printf("relaying %s to %s without Origin", *listen, *to)
	log.Fatal(http.ListenAndServe(*listen, proxy))
}
