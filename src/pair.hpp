#pragma once
#include "pair_tls.hpp"
#include "qrcodegen.hpp"
#include <SDL2/SDL.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#ifndef __SWITCH__
#include <ifaddrs.h>
#include <signal.h>
#endif
#include <optional>

enum Lang { Es, En, Ja };
inline Lang language = Es;
inline string tr(string es, string en, string ja = "") {
  if (language == Ja)
    return ja.empty() ? en : ja;
  return language == En ? en : es;
}
struct FD {
  int fd = -1;
  ~FD() { reset(); }
  void reset(int next = -1) {
    if (fd >= 0)
      close(fd);
    fd = next;
  }
};
inline string hexOf(const unsigned char *p, int n) {
  const char *d = "0123456789ABCDEF";
  string s;
  for (int i = 0; i < n; ++i) {
    s += d[p[i] >> 4];
    s += d[p[i] & 15];
  }
  return s;
}
inline bool localIP(uint32_t ip) {
  auto a = ntohl(ip);
  return (a >> 24) == 10 || (a >> 20) == 0xac1 || (a >> 16) == 0xc0a8;
}
inline uint32_t lanAddress() {
#ifdef __SWITCH__
  return gethostid();
#else
  ifaddrs *list = nullptr;
  if (getifaddrs(&list))
    return 0;
  uint32_t ip = 0;
  for (auto *i = list; i; i = i->ifa_next)
    if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET) {
      auto a = reinterpret_cast<sockaddr_in *>(i->ifa_addr)->sin_addr.s_addr;
      if (localIP(a)) {
        ip = a;
        break;
      }
    }
  freeifaddrs(list);
  return ip;
#endif
}
struct Pairing {
  FD server, peer;
  std::unique_ptr<PairTLS> ctx;
  string nonce, host, fingerprint, request, response;
  std::optional<qrcodegen::QrCode> qr;
  std::optional<Api> pending;
  Uint32 since = 0, connected = 0;
  void drop() {

    peer.reset();
    request.clear();
    response.clear();
  }
  void stop() {
    drop();
    server.reset();
    ctx.reset();
    qr.reset();
    nonce.clear();
    pending.reset();
  }
  static void check(bool ok) {
    if (!ok)
      throw std::runtime_error(
          tr("No se pudo iniciar el QR local", "Local pairing unavailable",
             "ローカルQRペアリングを開始できませんでした"));
  }
  void begin(uint32_t ip) {
    stop();
    if (!localIP(ip) && ip != htonl(INADDR_LOOPBACK))
      throw std::runtime_error(tr("Conecta a una red Wi-Fi privada",
                                  "Connect to a private Wi-Fi network",
                                  "プライベートWi-Fiネットワークに接続してください"));
    unsigned char rnd[24];
    ctx = std::make_unique<PairTLS>();
    unsigned char digest[32];
    check(ctx->prepare(ip, rnd, digest));
    nonce = hexOf(rnd, sizeof rnd);
    fingerprint = hexOf(digest, sizeof digest);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = ip;
    char buf[64];
    check(inet_ntop(AF_INET, &a.sin_addr, buf, sizeof buf));
    server.reset(socket(AF_INET, SOCK_STREAM, 0));
    socklen_t n = sizeof a;
    check(server.fd >= 0 && !bind(server.fd, (sockaddr *)&a, n) &&
          !listen(server.fd, 4) &&
          !getsockname(server.fd, (sockaddr *)&a, &n) &&
          fcntl(server.fd, F_SETFL, O_NONBLOCK) >= 0);
    host = string(buf) + ":" + std::to_string(ntohs(a.sin_port));
    qr.emplace(qrcodegen::QrCode::encodeText(
        ("https://" + host + "/#" + nonce).c_str(),
        qrcodegen::QrCode::Ecc::MEDIUM));
    since = SDL_GetTicks();
  }
  string page() {
    return R"HTML(<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>HomeNX2</title><style>body{background:#03122c;color:white;font:18px system-ui;max-width:26em;margin:8vh auto;padding:20px}b{color:#5ff6c5}input:not([type=checkbox]),button{box-sizing:border-box;width:100%;padding:16px;margin:10px 0 24px;background:#172842;border:0;border-radius:12px;color:white;font:inherit}button{background:#5ff6c5;color:#03122c;font-weight:bold}</style><h1>Home<b>NX2</b></h1><p>)HTML" +
           tr("Comprueba la huella del certificado en la consola antes de "
              "introducir el token.",
              "Check the certificate fingerprint on your console before "
              "entering the token.",
              "トークンを入力する前に、本体に表示されている証明書のフィンガープリントを確認してください。") +
           "</p><form autocomplete=off><label>" +
           tr("Servidor Home Assistant", "Home Assistant server", "Home Assistant サーバー") +
           R"HTML(<input type=url required placeholder="http://homeassistant.local:8123/" id=addr></label><label id=warning hidden><input type=checkbox id=lan> )HTML" +
           tr("Acepto enviar el token sin cifrar a Home Assistant por HTTP en "
              "mi red privada.",
              "I agree to send the token unencrypted to Home Assistant over "
              "HTTP on my private network.",
              "プライベートネットワーク上でHTTP経由（非暗号化）にてトークンをHome Assistantに送信することに同意します。") +
           "<br><br></label><label>" + tr("Token de acceso", "Access token", "アクセストークン") +
           R"HTML(<input type=password required autocomplete=new-password id=tok></label><button>)HTML" +
           tr("Enviar a la consola", "Send to console", "本体へ送信") +
           R"HTML(</button></form><p id=msg></p><script>
 const addr=document.getElementById('addr'),lan=document.getElementById('lan'),warning=document.getElementById('warning');
 addr.oninput=()=>{lan.checked=false;warning.hidden=!addr.value.trim().startsWith('http://');lan.required=!warning.hidden;};
 const code=location.hash.slice(1);history.replaceState(null,'','/');
 document.querySelector('form').onsubmit=async e=>{e.preventDefault();const f=e.target;f.querySelector('button').disabled=true;
 try{const res=await fetch('/pair',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({code,permitir_http:lan.checked,url:addr.value.trim(),token:tok.value.trim()})});if(!res.ok)throw Error();f.reset();f.hidden=true;msg.textContent=')HTML" +
           tr("Confirma el servidor en la consola.",
              "Confirm the server on your console.",
              "本体側でサーバーを確認してください。") +
           "';}catch{msg.textContent='" +
           tr("Revisa los datos o escanea de nuevo.",
              "Check the details or scan again.",
              "入力内容を確認するか、もう一度スキャンしてください。") +
           "';f.querySelector('button').disabled=false;}};</script>";
  }
  void handle() {
    auto end = request.find("\r\n\r\n");
    if (end == string::npos)
      return;
    string hdr = request.substr(0, end + 2);
    for (auto &c : hdr)
      c = std::tolower((unsigned char)c);
    string status = "400 Bad Request", body = "Invalid";
    if (hdr.find("\r\nhost: " + host + "\r\n") != string::npos) {
      if (hdr.starts_with("get / http/1.1\r\n")) {
        body = page();
        status = "200 OK";
      } else if (hdr.starts_with("post /pair http/1.1\r\n") &&
                 hdr.find("\r\norigin: https://" + host + "\r\n") !=
                     string::npos &&
                 hdr.find("\r\ncontent-type: application/json\r\n") !=
                     string::npos) {
        auto p = hdr.find("\r\ncontent-length: ");
        if (p != string::npos) {
          auto size = strtoul(hdr.c_str() + p + 18, nullptr, 10);
          if (size <= 6000 && request.size() - end - 4 < size)
            return;
          if (size <= 6000 && request.size() - end - 4 == size) {
            auto j = J::parse(request.substr(end + 4), nullptr, false);
            auto code = str(j, "code");
            if (code.size() == nonce.size() &&
                !mbedtls_ct_memcmp(code.data(), nonce.data(), nonce.size()) &&
                (str(j, "url").starts_with("https://") ||
                 str(j, "url").starts_with("http://"))) {
              try {
                pending = Api::from(j, ROOT "cacert.pem");
                status = "200 OK";
                body = "OK";
              } catch (...) {
              }
            }
          }
        }
      }
    }
    response =
        "HTTP/1.1 " + status +
        "\r\nConnection: close\r\nCache-Control: no-store\r\nReferrer-Policy: "
        "no-referrer\r\nContent-Security-Policy: default-src 'none'; "
        "script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src "
        "'self'; frame-ancestors 'none'; form-action 'none'\r\nContent-Type: "
        "text/html; charset=utf-8\r\nContent-Length: " +
        std::to_string(body.size()) + "\r\n\r\n" + body;
  }
  void tick() {
    if (SDL_GetTicks() - since >= 180000)
      throw std::runtime_error(
          tr("QR caducado. Genera otro.", "QR expired. Generate another.",
             "QRコードの有効期限が切れました。再生成してください。"));
    if (peer.fd < 0) {
      if (pending)
        return;
      peer.reset(accept(server.fd, nullptr, nullptr));
      if (peer.fd < 0)
        return;
      connected = SDL_GetTicks();
      check(fcntl(peer.fd, F_SETFL, O_NONBLOCK) >= 0 && ctx->attach(peer.fd));
    }
    if (SDL_GetTicks() - connected > 6000) {
      drop();
      return;
    }
    char buf[4096];
    bool send = !response.empty();
    auto n = send ? mbedtls_ssl_write(&ctx->session,
                                      (const unsigned char *)response.data(),
                                      response.size())
                  : mbedtls_ssl_read(&ctx->session, (unsigned char *)buf,
                                     sizeof buf);
    if (n <= 0) {
      if (n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE)
        drop();
      return;
    }
    if (send) {
      response.erase(0, n);
      if (!response.empty())
        return;
      mbedtls_ssl_close_notify(&ctx->session);
      drop();
    } else {
      request.append(buf, n);
      if (request.size() > 16384)
        drop();
      else
        handle();
    }
  }
};
