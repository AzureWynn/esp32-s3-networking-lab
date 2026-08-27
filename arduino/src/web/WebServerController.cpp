#include "WebServerController.h"
#include <WiFi.h>
#include <functional>
#include "../core/ConsoleUtil.h"
#include "../core/app_config.h"
#include "../wifi/WifiProvision.h"

static const char kIndexHtml[] PROGMEM = R"html(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP32-S3 板载 LED</title>
<style>
:root { color-scheme: dark; }
body { margin: 0; min-height: 100vh; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 22px; padding: 20px; box-sizing: border-box; font-family: -apple-system, "Segoe UI", "PingFang SC", sans-serif; background: #0f1115; color: #e6e6e6; }
h1 { font-size: 22px; font-weight: 600; letter-spacing: .5px; margin: 0; }
#dot { width: 56px; height: 56px; border-radius: 50%; background: #262b33; border: 1px solid #3a4150; transition: background .25s, box-shadow .25s; }
#dot.on { background: #ffd93d; box-shadow: 0 0 34px 6px rgba(255,217,61,.55); border-color: #ffd93d; }
#buttons { display: flex; gap: 14px; }
button { min-width: 110px; font-size: 17px; font-weight: 600; padding: 14px 0; border: none; border-radius: 12px; cursor: pointer; transition: transform .06s, opacity .15s; }
button:active { transform: scale(.96); }
#btnOn { background: #22c55e; color: #fff; }
#btnOff { background: #ef4444; color: #fff; }
#btnMono { background: #3b82f6; color: #fff; }
button:disabled { opacity: .3; cursor: default; }
#status { font-size: 13px; color: #8a919c; }
#wifiPanel { width: min(92vw, 420px); background: #171a21; border: 1px solid #262b36; border-radius: 12px; padding: 18px; text-align: left; box-sizing: border-box; }
#wifiPanel h2 { font-size: 14px; margin: 0 0 10px; color: #8a919c; font-weight: 600; }
.wifi-status { font-size: 13px; color: #8a919c; line-height: 1.8; }
.wifi-status b { color: #e6e6e6; font-weight: 600; }
#btnEditWifi { width: 100%; margin-top: 12px; background: #262b36; color: #aeb8c6; font-size: 14px; padding: 11px 0; }
#wifiForm { display: none; }
#wifiForm label { display: block; font-size: 12px; color: #8a919c; margin: 12px 0 6px; }
#wifiForm input[type=text], #wifiForm input[type=password] { width: 100%; box-sizing: border-box; background: #0f1115; border: 1px solid #262b36; border-radius: 8px; color: #e6e6e6; padding: 10px; font-size: 14px; }
#wifiForm input:focus { outline: 1px solid #3b82f6; }
#wifiForm button { width: 100%; margin-top: 10px; font-size: 14px; padding: 11px 0; }
#btnScanWifi { background: #262b36; color: #aeb8c6; }
#btnSaveWifi { background: #3b82f6; color: #fff; }
#btnResetWifi { background: #262b36; color: #ef4444; }
#wifiScanList { max-height: 150px; overflow-y: auto; margin-top: 10px; }
.scan-item { padding: 8px 10px; border: 1px solid #262b36; border-radius: 6px; margin-top: 6px; font-size: 13px; cursor: pointer; }
.scan-item:hover { border-color: #3b82f6; }
#wifiMsg { margin-top: 12px; font-size: 12px; color: #8a919c; text-align: center; min-height: 16px; }
#wifiMsg.ok { color: #34d399; }
</style>
</head>
<body>
<h1>板载 LED 控制</h1>
<div id="dot"></div>
<div id="buttons">
  <button id="btnOn" type="button">呼吸 (开)</button>
  <button id="btnOff" type="button">关 (OFF)</button>
  <button id="btnMono" type="button">单色</button>
</div>
<div id="status">载入中...</div>

<div id="wifiPanel">
  <h2>WiFi 设置</h2>
  <div class="wifi-status">
    状态: <b id="wsState">-</b><br>
    网络: <b id="wsSsid">-</b> · 信号: <b id="wsRssi">-</b><br>
    IP: <b id="wsIp">-</b><br>
    热点: <b id="wsAp">-</b>
  </div>
  <button id="btnEditWifi" type="button">修改 WiFi</button>
  <div id="wifiForm">
    <label>WiFi 名称 (SSID)</label>
    <input type="text" id="nSsid" placeholder="点击扫描列表自动填入">
    <label>WiFi 密码</label>
    <input type="password" id="nPass" placeholder="留空表示无密码">
    <button id="btnScanWifi" type="button">扫描可用网络</button>
    <div id="wifiScanList"></div>
    <button id="btnSaveWifi" type="button">保存并连接</button>
    <button id="btnResetWifi" type="button">清除配置（回到配网模式）</button>
    <div id="wifiMsg"></div>
  </div>
</div>

<script>
var dot = document.getElementById('dot');
var btnOn = document.getElementById('btnOn');
var btnOff = document.getElementById('btnOff');
var btnMono = document.getElementById('btnMono');
var statusEl = document.getElementById('status');
var wsState = document.getElementById('wsState');
var wsSsid = document.getElementById('wsSsid');
var wsIp = document.getElementById('wsIp');
var wsRssi = document.getElementById('wsRssi');
var wsAp = document.getElementById('wsAp');
var wifiForm = document.getElementById('wifiForm');
var nSsid = document.getElementById('nSsid');
var nPass = document.getElementById('nPass');
var wifiScanList = document.getElementById('wifiScanList');
var wifiMsg = document.getElementById('wifiMsg');

function setUi(m, color) {
  dot.classList.toggle('on', m === 'on');
  if (m === 'mono') {
    dot.style.background = '#' + color;
    dot.style.boxShadow = '0 0 34px 6px #' + color + '55';
  } else {
    dot.style.background = '';
    dot.style.boxShadow = '';
  }
  btnOn.disabled = (m === 'on');
  btnOff.disabled = (m === 'off');
  btnMono.disabled = false;
  statusEl.textContent = m === 'on' ? 'LED: 呼吸' : m === 'mono' ? 'LED: 单色 #' + color : 'LED: 关';
}

function send(state) {
  btnOn.disabled = true;
  btnOff.disabled = true;
  btnMono.disabled = true;
  statusEl.textContent = '发送 ' + state + '...';
  fetch('/api/led', { method: 'POST', body: state })
    .then(function(r) { return r.json(); })
    .then(function(j) {
      if (j.ok) { setUi(j.state, j.color); }
      else { statusEl.textContent = '错误: ' + j.error; }
    })
    .catch(function() { statusEl.textContent = '请求失败'; });
}

function poll() {
  fetch('/api/status')
    .then(function(r) { return r.json(); })
    .then(function(j) { setUi(j.mode, j.color); })
    .catch(function() {});
}

function setWifiMsg(t, ok) { wifiMsg.textContent = t; wifiMsg.className = ok ? 'ok' : ''; }

function pollWifi() {
  fetch('/api/wifi').then(function(r){ return r.json(); }).then(function(j){
    wsState.textContent = j.state;
    wsSsid.textContent = j.ssid || '-';
    wsIp.textContent = j.ip || '-';
    wsRssi.textContent = j.rssi != null ? j.rssi + ' dBm' : '-';
    wsAp.textContent = j.ap_ip || '-';
    if (j.state === 'connecting') { setWifiMsg('连接中...'); }
  }).catch(function(){});
}

btnOn.addEventListener('click', function() { send('on'); });
btnOff.addEventListener('click', function() { send('off'); });
btnMono.addEventListener('click', function() { send('mono'); });

document.getElementById('btnEditWifi').addEventListener('click', function(){
  wifiForm.style.display = wifiForm.style.display === 'none' ? 'block' : 'none';
});

document.getElementById('btnScanWifi').addEventListener('click', function(){
  setWifiMsg('扫描中...');
  wifiScanList.innerHTML = '';
  fetch('/api/wifi/scan').then(function(r){ return r.json(); }).then(function(j){
    var nets = j.networks || [];
    if (!nets.length) { setWifiMsg('未扫描到网络'); return; }
    wifiScanList.innerHTML = '';
    nets.forEach(function(n){
      var d = document.createElement('div');
      d.className = 'scan-item';
      d.textContent = n.ssid + ' (' + n.rssi + ' dBm)' + (n.open ? ' [开放]' : '');
      d.addEventListener('click', function(){ nSsid.value = n.ssid; if (n.open) nPass.value = ''; });
      wifiScanList.appendChild(d);
    });
    setWifiMsg('');
  }).catch(function(){ setWifiMsg('扫描失败'); });
});

document.getElementById('btnSaveWifi').addEventListener('click', function(){
  var ssid = nSsid.value.trim();
  if (!ssid) { setWifiMsg('请填写 SSID'); return; }
  setWifiMsg('保存并连接...');
  var body = new URLSearchParams();
  body.append('ssid', ssid);
  body.append('pass', nPass.value);
  fetch('/api/wifi', { method: 'POST', body: body }).then(function(r){ return r.json(); }).then(function(j){
    if (j.ok) setWifiMsg('已提交，连接中... 若 IP 变化请重新访问设备', true);
    else setWifiMsg('失败: ' + (j.error || 'unknown'));
  }).catch(function(){ setWifiMsg('请求失败（设备可能已切换网络）'); });
});

document.getElementById('btnResetWifi').addEventListener('click', function(){
  if (!confirm('清除 WiFi 配置并回到配网模式？')) return;
  fetch('/api/wifi/reset', { method: 'POST' }).then(function(){
    setWifiMsg('已清除，请连接热点 ' + (wsAp.textContent) + ' 重新配网');
  }).catch(function(){ setWifiMsg('请求失败'); });
});

setUi('on', 'ffd93d');
setInterval(poll, 2000);
setInterval(pollWifi, 2000);
pollWifi();
</script>
</body>
</html>
)html";

static const char kConfigHtml[] PROGMEM = R"html(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP32 配网</title>
<style>
:root { color-scheme: dark; }
body { margin:0; min-height:100vh; display:flex; align-items:center; justify-content:center; font-family:-apple-system,"PingFang SC","Microsoft YaHei",sans-serif; background:#0f1115; color:#e6e6e6; }
.card { width:min(92vw,400px); background:#171a21; border:1px solid #262b36; border-radius:12px; padding:24px; }
h1 { font-size:18px; margin:0 0 4px; }
p.sub { color:#8a919c; font-size:12px; margin:0 0 20px; }
label { display:block; font-size:12px; color:#8a919c; margin:12px 0 6px; }
input[type=text], input[type=password] { width:100%; box-sizing:border-box; background:#0f1115; border:1px solid #262b36; border-radius:8px; color:#e6e6e6; padding:10px; font-size:14px; }
input:focus { outline:1px solid #3b82f6; }
button { width:100%; margin-top:14px; background:#3b82f6; color:#fff; border:none; border-radius:8px; padding:12px; font-size:14px; cursor:pointer; }
button.alt { background:#262b36; color:#aeb8c6; }
button:disabled { opacity:.5; cursor:default; }
#scanList { margin-top:10px; max-height:160px; overflow-y:auto; }
.scan-item { padding:8px 10px; border:1px solid #262b36; border-radius:6px; margin-top:6px; font-size:13px; cursor:pointer; }
.scan-item:hover { border-color:#3b82f6; }
#status { margin-top:14px; font-size:12px; color:#8a919c; text-align:center; min-height:16px; }
#status.ok { color:#34d399; }
</style>
</head>
<body>
<div class="card">
  <h1>ESP32 配网</h1>
  <p class="sub">设备未连接 WiFi。连接热点 <b id="apName"></b> 后填写配置，或用 ESP-Touch 一键配网。</p>
  <label>WiFi 名称 (SSID)</label>
  <input type="text" id="ssid" placeholder="点击下方扫描列表自动填入">
  <label>WiFi 密码</label>
  <input type="password" id="pass" placeholder="留空表示无密码">
  <button id="btnScan">扫描可用网络</button>
  <div id="scanList"></div>
  <button id="btnSave">连接此网络</button>
  <button class="alt" id="btnSmart">使用 ESP-Touch (SmartConfig) 配网</button>
  <div id="status"></div>
</div>
<script>
var ssidEl = document.getElementById('ssid');
var passEl = document.getElementById('pass');
var statusEl = document.getElementById('status');
var scanListEl = document.getElementById('scanList');
var apNameEl = document.getElementById('apName');

function setStatus(t, ok) { statusEl.textContent = t; statusEl.className = ok ? 'ok' : ''; }

function refresh() {
  fetch('/api/wifi').then(function(r){ return r.json(); }).then(function(j){
    if (j.state === 'connected') { location.href = '/'; return; }
    apNameEl.textContent = j.ap_ip || '192.168.4.1';
    if (j.smartconfig_active) { setStatus('等待手机 ESP-Touch 发送配置...'); }
    else if (j.state === 'connecting') { setStatus('连接中...'); }
  }).catch(function(){});
}

document.getElementById('btnScan').addEventListener('click', function(){
  setStatus('扫描中...');
  scanListEl.innerHTML = '';
  fetch('/api/wifi/scan').then(function(r){ return r.json(); }).then(function(j){
    var nets = j.networks || [];
    if (!nets.length) { setStatus('未扫描到网络'); return; }
    scanListEl.innerHTML = '';
    nets.forEach(function(n){
      var d = document.createElement('div');
      d.className = 'scan-item';
      d.textContent = n.ssid + ' (' + n.rssi + ' dBm)' + (n.open ? ' [开放]' : '');
      d.addEventListener('click', function(){ ssidEl.value = n.ssid; if (n.open) passEl.value = ''; });
      scanListEl.appendChild(d);
    });
    setStatus('');
  }).catch(function(){ setStatus('扫描失败'); });
});

document.getElementById('btnSave').addEventListener('click', function(){
  var ssid = ssidEl.value.trim();
  if (!ssid) { setStatus('请填写 WiFi 名称'); return; }
  setStatus('保存并连接...');
  var body = new URLSearchParams();
  body.append('ssid', ssid);
  body.append('pass', passEl.value);
  fetch('/api/wifi', { method: 'POST', body: body }).then(function(r){ return r.json(); }).then(function(j){
    if (j.ok) setStatus('已提交，连接中...', true); else setStatus('失败: ' + (j.error || 'unknown'));
  }).catch(function(){ setStatus('请求失败'); });
});

document.getElementById('btnSmart').addEventListener('click', function(){
  setStatus('正在启动 ESP-Touch...');
  fetch('/api/wifi/smartconfig', { method: 'POST' }).then(function(r){ return r.json(); }).then(function(j){
    if (j.ok) setStatus('等待手机 ESP-Touch 发送配置...', true);
    else setStatus('启动失败');
  }).catch(function(){ setStatus('请求失败'); });
});

refresh();
setInterval(refresh, 2000);
</script>
</body>
</html>
)html";

static const uint32_t kMonoColors[] = {
    0xFF0000, 0x00FF00, 0x0000FF, 0x00FFFF, 0xFF00FF, 0xFFFF00, 0xFFFFFF
};
static const int kMonoCount = sizeof(kMonoColors) / sizeof(kMonoColors[0]);

WebServerController::WebServerController(IConsole* console, IWifiDriver* wifi, WifiProvision* provision)
    : server_(80), console_(console), wifi_(wifi), provision_(provision), started_(false),
      mode_("on"), color_("ffd93d"), monoIndex_(-1)
{
}

void WebServerController::begin()
{
    EventBus::instance().subscribe(this);
    server_.on("/", HTTP_GET, std::bind(&WebServerController::handleRoot, this));
    server_.on("/api/led", HTTP_POST, std::bind(&WebServerController::handleLed, this));
    server_.on("/api/status", HTTP_GET, std::bind(&WebServerController::handleStatus, this));
    server_.on("/api/wifi", HTTP_GET, std::bind(&WebServerController::handleWifiGet, this));
    server_.on("/api/wifi", HTTP_POST, std::bind(&WebServerController::handleWifiPost, this));
    server_.on("/api/wifi/scan", HTTP_GET, std::bind(&WebServerController::handleWifiScan, this));
    server_.on("/api/wifi/smartconfig", HTTP_POST, std::bind(&WebServerController::handleWifiSmartConfig, this));
    server_.on("/api/wifi/reset", HTTP_POST, std::bind(&WebServerController::handleWifiReset, this));
    server_.onNotFound(std::bind(&WebServerController::handleNotFound, this));
    start();
}

void WebServerController::tick()
{
    if (started_) server_.handleClient();
}

void WebServerController::onWifiEvent(const WifiEvent& e)
{
    if (e.type == WifiEvent::Connected && console_) {
        consolePrintf(*console_, "Web server: http://%s (LAN)\n", WiFi.localIP().toString().c_str());
    }
}

void WebServerController::start()
{
    if (started_) return;
    server_.begin();
    started_ = true;
    if (console_) {
        consolePrintf(*console_, "Web server: http://%s (AP %s)\n",
                      WiFi.softAPIP().toString().c_str(), APP_AP_SSID);
    }
}

void WebServerController::handleRoot()
{
    bool connected = wifi_ && wifi_->state() == WifiConnected;
    if (connected) {
        server_.send_P(200, "text/html", kIndexHtml);
    } else {
        server_.send_P(200, "text/html", kConfigHtml);
    }
}

void WebServerController::handleLed()
{
    String state;
    if (server_.hasArg("state")) {
        state = server_.arg("state");
    } else {
        for (int i = 0; i < server_.args(); i++) {
            if (server_.argName(i) == "on" || server_.argName(i) == "off" || server_.argName(i) == "mono") {
                state = server_.argName(i);
                break;
            }
        }
        if (state.isEmpty()) state = server_.arg("plain");
    }
    state.trim();
    LedEvent e;
    if (state == "on") {
        e.sub = LedEvent::BreathOn;
        mode_ = "on";
    } else if (state == "off") {
        e.sub = LedEvent::Off;
        mode_ = "off";
    } else if (state == "mono") {
        monoIndex_ = (monoIndex_ + 1) % kMonoCount;
        uint32_t c = kMonoColors[monoIndex_];
        char hex[8];
        snprintf(hex, sizeof(hex), "%02x%02x%02x",
                 (unsigned int)((c >> 16) & 0xff),
                 (unsigned int)((c >> 8) & 0xff),
                 (unsigned int)(c & 0xff));
        color_ = hex;
        LedEvent ce;
        ce.sub = LedEvent::Color;
        ce.value = c;
        EventBus::instance().publish(ce);
        mode_ = "mono";
        char buf[96];
        snprintf(buf, sizeof(buf), "{\"ok\":true,\"state\":\"mono\",\"color\":\"%s\"}", hex);
        server_.send(200, "application/json", buf);
        return;
    } else {
        server_.send(400, "application/json", "{\"ok\":false,\"error\":\"state must be on, off or mono\"}");
        return;
    }
    EventBus::instance().publish(e);
    char buf[80];
    snprintf(buf, sizeof(buf), "{\"ok\":true,\"state\":\"%s\"}", mode_.c_str());
    server_.send(200, "application/json", buf);
}

void WebServerController::handleStatus()
{
    char buf[64];
    snprintf(buf, sizeof(buf), "{\"mode\":\"%s\",\"color\":\"%s\"}",
             mode_.c_str(), color_.c_str());
    server_.send(200, "application/json", buf);
}

void WebServerController::handleWifiGet()
{
    WifiState st = wifi_ ? wifi_->state() : WifiDisabled;
    const char* state = (st == WifiConnected) ? "connected"
                       : (st == WifiConnecting) ? "connecting" : "down";
    char buf[384];
    snprintf(buf, sizeof(buf),
        "{\"state\":\"%s\",\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"ap_ip\":\"%s\","
        "\"has_config\":%s,\"smartconfig_active\":%s,\"smartconfig_done\":%s}",
        state,
        wifi_ ? wifi_->ssid() : "",
        wifi_ ? wifi_->ipString() : "",
        wifi_ ? (int)wifi_->rssi() : 0,
        WiFi.softAPIP().toString().c_str(),
        provision_ && provision_->hasConfig() ? "true" : "false",
        provision_ && provision_->smartConfigActive() ? "true" : "false",
        provision_ && provision_->smartConfigDone() ? "true" : "false");
    server_.send(200, "application/json", buf);
}

void WebServerController::handleWifiPost()
{
    String ssid = server_.arg("ssid");
    String pass = server_.arg("pass");
    ssid.trim();
    pass.trim();
    if (ssid.isEmpty()) {
        server_.send(400, "application/json", "{\"ok\":false,\"error\":\"ssid required\"}");
        return;
    }
    if (provision_) {
        provision_->saveAndConnect(ssid.c_str(), pass.c_str());
    }
    server_.send(200, "application/json", "{\"ok\":true}");
}

void WebServerController::handleWifiScan()
{
    if (!wifi_) {
        server_.send(500, "application/json", "{\"ok\":false}");
        return;
    }
    int n = wifi_->scanBegin();
    String json = "{\"networks\":[";
    for (int i = 0; i < n; i++) {
        if (i > 0) json += ",";
        json += "{\"ssid\":\"" + String(wifi_->scanSsid(i)) +
                "\",\"rssi\":" + String(wifi_->scanRssi(i)) +
                ",\"open\":" + (wifi_->scanOpen(i) ? "true" : "false") + "}";
    }
    json += "]}";
    wifi_->scanEnd();
    server_.send(200, "application/json", json);
}

void WebServerController::handleWifiSmartConfig()
{
    bool ok = provision_ && provision_->smartConfigStart();
    char buf[48];
    snprintf(buf, sizeof(buf), "{\"ok\":%s}", ok ? "true" : "false");
    server_.send(200, "application/json", buf);
}

void WebServerController::handleWifiReset()
{
    if (provision_) {
        provision_->clear();
    }
    server_.send(200, "application/json", "{\"ok\":true}");
}

void WebServerController::handleNotFound()
{
    server_.send(404, "text/plain", "Not found");
}
