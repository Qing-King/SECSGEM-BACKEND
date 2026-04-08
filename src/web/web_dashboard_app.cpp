#include "secsgem/web/web_dashboard_app.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>

#include "secsgem/infra/logger.hpp"
#include "secsgem/infra/winsock_context.hpp"
#include "secsgem/secs2/standard_messages.hpp"

namespace secsgem::web {
namespace {

constexpr const char* kDashboardHtml = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>SECS/GEM Host Mission Control</title>
<style>
:root{--bg:#071219;--bg2:#0e2530;--panel:rgba(9,27,35,.86);--line:rgba(101,174,185,.24);--text:#eef5f5;--muted:#9ab8bb;--cyan:#63d8d6;--amber:#ffbc61;--danger:#ff7b77;--mint:#80efc3;--shadow:0 22px 60px rgba(0,0,0,.34)}
*{box-sizing:border-box}body{margin:0;color:var(--text);font-family:"Trebuchet MS","Segoe UI",sans-serif;background:radial-gradient(circle at 15% 10%,rgba(99,216,214,.16),transparent 26%),radial-gradient(circle at 82% 8%,rgba(255,188,97,.16),transparent 24%),linear-gradient(140deg,var(--bg),var(--bg2))}
body:before{content:"";position:fixed;inset:0;pointer-events:none;background-image:linear-gradient(rgba(255,255,255,.02) 1px,transparent 1px),linear-gradient(90deg,rgba(255,255,255,.02) 1px,transparent 1px);background-size:34px 34px;mask-image:linear-gradient(to bottom,rgba(0,0,0,.45),transparent 88%)}
.shell{width:min(1380px,calc(100vw - 24px));margin:18px auto 28px}.hero,.panel{background:linear-gradient(180deg,rgba(16,42,52,.95),rgba(7,20,27,.93));border:1px solid var(--line);border-radius:22px;box-shadow:var(--shadow);backdrop-filter:blur(14px);animation:rise .45s ease both}.hero{padding:26px;overflow:hidden;position:relative}.hero:after{content:"";position:absolute;width:300px;height:300px;right:-90px;top:-130px;background:radial-gradient(circle,rgba(99,216,214,.18),transparent 72%)}
.eyebrow{color:var(--amber);font-size:.8rem;letter-spacing:.22em;text-transform:uppercase;margin-bottom:10px}h1,h2{font-family:Georgia,"Times New Roman",serif;margin:0}h1{font-size:clamp(2rem,4vw,3.2rem);line-height:1.04;max-width:10.5ch}.lead{max-width:720px;color:var(--muted);line-height:1.6;margin:12px 0 0}.hero-grid,.workspace{display:grid;gap:18px}.hero-grid{grid-template-columns:1.15fr .85fr;align-items:end}.workspace{grid-template-columns:minmax(340px,1.02fr) minmax(340px,.98fr);margin-top:18px;align-items:start}
.status-strip{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:12px;margin-top:24px}.signal,.meta,.feed-item,.form-card{background:rgba(4,14,19,.72);border:1px solid rgba(255,255,255,.06);border-radius:18px}.signal{padding:14px 16px}.signal span{display:block;color:var(--muted);font-size:.77rem;text-transform:uppercase;letter-spacing:.12em;margin-bottom:6px}.signal strong{font-size:1.02rem}.telemetry,.stack{display:grid;gap:14px}.telemetry{padding:16px;border-radius:18px;background:rgba(4,14,19,.68);border:1px solid rgba(99,216,214,.15)}.pills,.row,.tabs{display:flex;flex-wrap:wrap;gap:10px}.pill,.tab{padding:9px 12px;border-radius:999px;background:rgba(255,255,255,.06);border:1px solid rgba(255,255,255,.06);color:var(--muted);font-size:.86rem}.pill strong{color:var(--text);margin-left:6px}.meta-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}.meta{padding:14px}.meta span{display:block;color:var(--muted);font-size:.78rem;text-transform:uppercase;letter-spacing:.08em;margin-bottom:6px}.meta strong,.meta code{display:block;word-break:break-word;line-height:1.45}.meta code,.terminal,.feed-detail,textarea{font-family:Consolas,"SFMono-Regular",monospace}.meta code{color:var(--mint)}
.panel{padding:22px}.panel-head{display:flex;justify-content:space-between;gap:12px;align-items:baseline;margin-bottom:16px}.subtle,.tiny{color:var(--muted)}.subtle{font-size:.92rem}.tiny{font-size:.82rem}.stack{gap:12px}.form-card{padding:16px}.form-title{display:flex;justify-content:space-between;gap:10px;align-items:center;margin-bottom:12px}.form-title strong{font-size:1rem}label{display:grid;gap:6px;flex:1 1 180px;color:var(--muted);font-size:.88rem}input,textarea,button{font:inherit}input,textarea{width:100%;padding:12px 14px;color:var(--text);background:rgba(4,14,19,.86);border:1px solid rgba(123,173,182,.22);border-radius:14px;transition:border-color .18s ease,transform .18s ease,box-shadow .18s ease}input:focus,textarea:focus{outline:none;border-color:rgba(99,216,214,.66);box-shadow:0 0 0 4px rgba(99,216,214,.12);transform:translateY(-1px)}textarea{min-height:112px;resize:vertical;line-height:1.45}button{border:0;border-radius:999px;padding:11px 16px;cursor:pointer;transition:transform .18s ease,box-shadow .18s ease}button:hover{transform:translateY(-1px);box-shadow:0 12px 24px rgba(0,0,0,.24)}button:active{transform:translateY(0)}.primary{background:linear-gradient(120deg,#73e3dd,#3dbeca);color:#042028;font-weight:700}.secondary{background:rgba(255,255,255,.08);color:var(--text)}.warning{background:linear-gradient(120deg,#ffcd75,#ff9d57);color:#2d1501;font-weight:700}.danger{background:linear-gradient(120deg,#ff9a90,#ff6d74);color:#2d0609;font-weight:700}
.feed{display:grid;gap:10px;max-height:410px;overflow:auto;padding:10px;border-radius:18px;background:rgba(4,14,19,.72);border:1px solid rgba(255,255,255,.06)}.feed-item{padding:14px}.feed-item.success{border-color:rgba(128,239,195,.25)}.feed-item.error{border-color:rgba(255,123,119,.25)}.feed-head{display:flex;justify-content:space-between;gap:8px;align-items:baseline;margin-bottom:8px;font-weight:700}.feed-detail{color:var(--muted);white-space:pre-wrap;word-break:break-word;line-height:1.48}.tab.active{background:rgba(99,216,214,.16);border-color:rgba(99,216,214,.32);color:var(--text)}.terminal{min-height:420px;padding:16px;margin:0;border-radius:18px;background:#041117;border:1px solid rgba(99,216,214,.14);color:#c6f5ed;font-size:.88rem;line-height:1.55;white-space:pre-wrap;word-break:break-word;overflow:auto}
@keyframes rise{from{opacity:0;transform:translateY(10px)}to{opacity:1;transform:translateY(0)}}@media (max-width:1080px){.hero-grid,.workspace{grid-template-columns:1fr}}@media (max-width:720px){.shell{width:min(100vw - 16px,100%);margin-top:10px}.hero,.panel{padding:18px}.status-strip,.meta-grid{grid-template-columns:1fr 1fr}}
</style></head>
<body><div class="shell">
<section class="hero"><div class="eyebrow">Browser Console</div><div class="hero-grid"><div><h1>SECS/GEM Host Mission Control</h1><p class="lead">把现在的 host core 换成浏览器驾驶舱。CLI 常用命令被整理成控制面板、状态概览和实时 HSMS/TCP 日志，方便直接联调。</p></div>
<div class="telemetry"><div class="pills"><div class="pill">HSMS<strong id="statePill">-</strong></div><div class="pill">TCP<strong id="tcpPill">-</strong></div><div class="pill">Running<strong id="runningPill">-</strong></div><div class="pill">Pending<strong id="pendingPill">-</strong></div></div>
<div class="meta-grid"><div class="meta"><span>Equipment</span><strong id="equipmentValue">-</strong></div><div class="meta"><span>Device ID</span><strong id="deviceIdValue">-</strong></div><div class="meta"><span>Config</span><code id="configValue">-</code></div><div class="meta"><span>Transition</span><code id="transitionValue">-</code></div></div></div></div>
<div class="status-strip"><div class="signal"><span>Service Summary</span><strong id="statusSummary">-</strong></div><div class="signal"><span>App Log</span><strong id="appLogValue">-</strong></div><div class="signal"><span>HSMS Log</span><strong id="hsmsLogValue">-</strong></div><div class="signal"><span>TCP Log</span><strong id="tcpLogValue">-</strong></div></div></section>
<div class="workspace">
<section class="panel"><div class="panel-head"><div><h2>Control Deck</h2><div class="subtle">保留原来的命令语义，但入口变成浏览器。</div></div><div class="tiny" id="heartbeatValue">polling...</div></div>
<div class="stack">
<div class="form-card"><div class="form-title"><strong>Session Controls</strong><span class="tiny">connect / select / linktest</span></div><div class="row"><button class="primary" data-action="connect">Connect</button><button class="secondary" data-action="select">Select</button><button class="secondary" data-action="linktest">Linktest</button><button class="warning" data-action="deselect">Deselect</button><button class="danger" data-action="disconnect">Disconnect</button></div></div>
<form class="form-card" id="configForm"><div class="form-title"><strong>Config Reload</strong><span class="tiny">等价于 CLI 的 load_config</span></div><div class="row"><label>Config Path<input id="configPathInput" name="path" placeholder="configs/host.yaml"></label></div><div class="row"><button class="primary" type="submit">Reload Config</button></div></form>
<div class="form-card"><div class="form-title"><strong>Quick Messages</strong><span class="tiny">最常用请求一键发</span></div><div class="row"><button class="primary" data-action="s1f1">S1F1</button><button class="secondary" data-action="s1f15">Offline / S1F15</button><button class="secondary" data-action="s1f17">Online / S1F17</button></div></div>
<form class="form-card" id="s1f13Form"><div class="form-title"><strong>S1F13 Establish Comm</strong><span class="tiny">默认 HOST / 0.1.0</span></div><div class="row"><label>MDLN<input name="mdln" placeholder="HOST"></label><label>SOFTREV<input name="softrev" placeholder="0.1.0"></label></div><div class="row"><button class="primary" type="submit">Send S1F13</button></div></form>
<form class="form-card" id="s2f13Form"><div class="form-title"><strong>S2F13 Equipment Constants</strong><span class="tiny">逗号、空格或换行分隔</span></div><div class="row"><label>ECIDs<input name="ecids" placeholder="1, 2, 1001"></label></div><div class="row"><button class="primary" type="submit">Send S2F13</button></div></form>
<form class="form-card" id="s2f15Form"><div class="form-title"><strong>S2F15 Set EC</strong><span class="tiny">数值或 ASCII 都行</span></div><div class="row"><label>ECID<input name="ecid" placeholder="1"></label><label>Value<input name="value" placeholder="123 or LOT-A001"></label></div><div class="row"><button class="primary" type="submit">Send S2F15</button></div></form>
<form class="form-card" id="s2f41Form"><div class="form-title"><strong>S2F41 Remote Command</strong><span class="tiny">每行一个 name=value</span></div><div class="row"><label>RCMD<input name="rcmd" placeholder="START"></label></div><div class="row"><label>Parameters<textarea name="params" placeholder="LOT=A001&#10;COUNT=25"></textarea></label></div><div class="row"><button class="primary" type="submit">Send S2F41</button></div></form>
</div></section>
<section class="panel"><div class="panel-head"><div><h2>Live Feed</h2><div class="subtle">动作回执和日志轮询都会收进这里。</div></div><div class="tiny" id="logPathLabel">-</div></div>
<div class="stack"><div><div class="subtle" style="margin-bottom:10px">Recent Actions</div><div class="feed" id="activityFeed"><div class="feed-item"><div class="feed-head"><span>Dashboard Ready</span><span class="tiny">just now</span></div><div class="feed-detail">等待你发起第一条主机命令。</div></div></div></div>
<div><div class="tabs"><button class="tab active" data-channel="app" type="button">App Log</button><button class="tab" data-channel="hsms" type="button">HSMS Trace</button><button class="tab" data-channel="tcp" type="button">TCP Trace</button></div><pre class="terminal" id="logOutput">Loading logs...</pre></div></div></section>
</div></div>
<script>
const state={channel:"app"};const id=(v)=>document.getElementById(v);
const esc=(v)=>String(v).replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;");
async function fetchJson(url,opt){const res=await fetch(url,{cache:"no-store",...opt});const text=await res.text();let data=null;try{data=text?JSON.parse(text):null}catch(e){data=null}if(!res.ok){throw new Error(data&&data.detail?data.detail:(text||`HTTP ${res.status}`))}return data}
const stamp=()=>new Date().toLocaleTimeString();
function addFeed(kind,title,detail){const box=id("activityFeed");const item=document.createElement("div");item.className=`feed-item ${kind}`;item.innerHTML=`<div class="feed-head"><span>${esc(title)}</span><span class="tiny">${esc(stamp())}</span></div><div class="feed-detail">${esc(detail||"")}</div>`;box.prepend(item);while(box.children.length>14){box.removeChild(box.lastElementChild)}}
function setText(name,value){id(name).textContent=value}
async function refreshStatus(){const d=await fetchJson("/api/status");setText("statePill",d.state);setText("tcpPill",d.connected?"connected":"disconnected");setText("runningPill",d.running?"yes":"no");setText("pendingPill",String(d.pendingTransactions));setText("equipmentValue",`${d.equipment.ip}:${d.equipment.port}`);setText("deviceIdValue",String(d.deviceId));setText("configValue",d.configPath);setText("transitionValue",d.lastTransition||"awaiting first transition");setText("statusSummary",d.statusText);setText("appLogValue",d.logs.app);setText("hsmsLogValue",d.logs.hsms);setText("tcpLogValue",d.logs.tcp);setText("heartbeatValue",`last poll ${stamp()}`);const input=id("configPathInput");if(document.activeElement!==input){input.value=d.configPath}}
async function refreshLogs(){const d=await fetchJson(`/api/logs?channel=${encodeURIComponent(state.channel)}&limit=120`);setText("logPathLabel",`${d.channel.toUpperCase()} · ${d.path}`);id("logOutput").textContent=d.content||"No log lines yet."}
async function runAction(action,values){const body=new URLSearchParams(values||{});try{const d=await fetchJson(`/api/actions/${action}`,{method:"POST",headers:{"Content-Type":"application/x-www-form-urlencoded"},body});addFeed(d.ok?"success":"error",d.title,d.detail)}catch(e){addFeed("error",`${action} failed`,e.message)}await refreshStatus();await refreshLogs()}
function formDataObject(form){return Object.fromEntries(new FormData(form).entries())}
function bindButtons(){document.querySelectorAll("[data-action]").forEach((btn)=>btn.addEventListener("click",async()=>{btn.disabled=true;try{await runAction(btn.dataset.action,{})}finally{btn.disabled=false}}))}
function bindForms(){[["configForm","load_config"],["s1f13Form","s1f13"],["s2f13Form","s2f13"],["s2f15Form","s2f15"],["s2f41Form","s2f41"]].forEach(([formId,action])=>{const form=id(formId);form.addEventListener("submit",async(ev)=>{ev.preventDefault();const btn=form.querySelector("button[type='submit']");btn.disabled=true;try{await runAction(action,formDataObject(form))}finally{btn.disabled=false}})})}
function bindTabs(){document.querySelectorAll(".tab").forEach((btn)=>btn.addEventListener("click",async()=>{document.querySelectorAll(".tab").forEach((x)=>x.classList.remove("active"));btn.classList.add("active");state.channel=btn.dataset.channel;await refreshLogs()}))}
window.addEventListener("DOMContentLoaded",async()=>{bindButtons();bindForms();bindTabs();try{await refreshStatus();await refreshLogs()}catch(e){addFeed("error","initial load failed",e.message)}window.setInterval(async()=>{try{await refreshStatus();await refreshLogs()}catch(e){setText("heartbeatValue",`poll error ${stamp()}`)}},2000)});
</script></body></html>)HTML";

struct HttpRequest {
    std::string method;
    std::string target;
    std::string path;
    std::map<std::string, std::string> query_params;
    std::map<std::string, std::string> headers;
    std::string body;
};

struct HttpResponse {
    int status_code{200};
    std::string status_text{"OK"};
    std::string content_type{"text/plain; charset=utf-8"};
    std::string body;
};

struct ActionResult {
    bool ok{true};
    std::string title;
    std::string detail;
};

SOCKET invalid_socket() {
    return INVALID_SOCKET;
}

SOCKET to_socket(std::uintptr_t handle) {
    return static_cast<SOCKET>(handle);
}

std::string trim(const std::string& value) {
    const auto begin = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
    const auto end = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();
    if (begin >= end) {
        return {};
    }
    return std::string(begin, end);
}

std::string to_lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

std::string json_escape(const std::string& value) {
    std::ostringstream oss;
    for (unsigned char ch : value) {
        switch (ch) {
        case '\\':
            oss << "\\\\";
            break;
        case '"':
            oss << "\\\"";
            break;
        case '\n':
            oss << "\\n";
            break;
        case '\r':
            oss << "\\r";
            break;
        case '\t':
            oss << "\\t";
            break;
        default:
            if (ch < 0x20U) {
                oss << ' ';
            } else {
                oss << static_cast<char>(ch);
            }
            break;
        }
    }
    return oss.str();
}

std::string url_decode(const std::string& value) {
    std::string decoded;
    decoded.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '+') {
            decoded.push_back(' ');
            continue;
        }
        if (value[i] == '%' && i + 2 < value.size()) {
            char* end = nullptr;
            const std::string hex = value.substr(i + 1, 2);
            const long parsed = std::strtol(hex.c_str(), &end, 16);
            if (end != nullptr && *end == '\0') {
                decoded.push_back(static_cast<char>(parsed));
                i += 2;
                continue;
            }
        }
        decoded.push_back(value[i]);
    }
    return decoded;
}

std::map<std::string, std::string> parse_form_encoded(const std::string& text) {
    std::map<std::string, std::string> values;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto end = text.find('&', start);
        const std::string part = text.substr(start, end == std::string::npos ? text.size() - start : end - start);
        if (!part.empty()) {
            const auto eq = part.find('=');
            const std::string key = url_decode(part.substr(0, eq));
            const std::string value = eq == std::string::npos ? std::string{} : url_decode(part.substr(eq + 1));
            values[key] = value;
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return values;
}

std::string bool_json(bool value) {
    return value ? "true" : "false";
}

std::size_t parse_limit(const std::string& value, std::size_t fallback) {
    if (value.empty()) {
        return fallback;
    }
    const auto parsed = static_cast<std::size_t>(std::stoul(value));
    return std::max<std::size_t>(1, std::min<std::size_t>(parsed, 400));
}

std::string response_to_text(const secsgem::secs2::Secs2Message& response) {
    std::ostringstream oss;
    oss << response.describe();
    try {
        oss << " | ACK=" << secsgem::secs2::StandardMessages::parse_ack_byte(response);
    } catch (const std::exception&) {
    }
    return oss.str();
}

std::vector<std::uint32_t> parse_ecids(const std::string& value) {
    std::string normalized = value;
    for (char& ch : normalized) {
        if (ch == ',' || ch == '\n' || ch == '\r' || ch == '\t') {
            ch = ' ';
        }
    }

    std::istringstream input(normalized);
    std::vector<std::uint32_t> ecids;
    std::string token;
    while (input >> token) {
        ecids.push_back(static_cast<std::uint32_t>(std::stoul(token)));
    }
    return ecids;
}

std::vector<std::pair<std::string, std::string>> parse_command_params(const std::string& value) {
    std::vector<std::pair<std::string, std::string>> params;
    std::istringstream input(value);
    std::string line;
    while (std::getline(input, line)) {
        const std::string cleaned = trim(line);
        if (cleaned.empty()) {
            continue;
        }
        const auto pos = cleaned.find('=');
        if (pos == std::string::npos) {
            throw std::runtime_error("expected name=value on each parameter line");
        }
        params.push_back({trim(cleaned.substr(0, pos)), trim(cleaned.substr(pos + 1))});
    }
    return params;
}

std::string tail_file_lines(const std::string& path, std::size_t limit) {
    std::ifstream input(path);
    if (!input) {
        return "log file not found: " + path;
    }

    std::deque<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
        if (lines.size() > limit) {
            lines.pop_front();
        }
    }

    std::ostringstream oss;
    bool first = true;
    for (const auto& current : lines) {
        if (!first) {
            oss << '\n';
        }
        oss << current;
        first = false;
    }
    return oss.str();
}

HttpResponse json_response(const std::string& body,
                           int status_code = 200,
                           const std::string& status_text = "OK") {
    return HttpResponse{status_code, status_text, "application/json; charset=utf-8", body};
}

HttpResponse html_response(const std::string& body) {
    return HttpResponse{200, "OK", "text/html; charset=utf-8", body};
}

HttpResponse empty_response(int status_code, const std::string& status_text) {
    return HttpResponse{status_code, status_text, "text/plain; charset=utf-8", {}};
}

HttpResponse error_json_response(int status_code,
                                 const std::string& status_text,
                                 const std::string& detail) {
    std::ostringstream oss;
    oss << '{'
        << "\"ok\":false,"
        << "\"title\":\"" << json_escape(status_text) << "\","
        << "\"detail\":\"" << json_escape(detail) << "\""
        << '}';
    return json_response(oss.str(), status_code, status_text);
}

bool send_all(SOCKET socket, const std::string& payload) {
    std::size_t total_sent = 0;
    while (total_sent < payload.size()) {
        const int sent = ::send(socket,
                                payload.data() + static_cast<std::ptrdiff_t>(total_sent),
                                static_cast<int>(payload.size() - total_sent),
                                0);
        if (sent <= 0) {
            return false;
        }
        total_sent += static_cast<std::size_t>(sent);
    }
    return true;
}

bool receive_http_request(SOCKET socket, HttpRequest& request) {
    std::string raw;
    raw.reserve(4096);
    char buffer[4096];

    std::size_t header_end = std::string::npos;
    while ((header_end = raw.find("\r\n\r\n")) == std::string::npos) {
        const int received = ::recv(socket, buffer, static_cast<int>(sizeof(buffer)), 0);
        if (received <= 0) {
            return false;
        }
        raw.append(buffer, buffer + received);
        if (raw.size() > 1024U * 1024U) {
            throw std::runtime_error("request too large");
        }
    }

    const std::string header_block = raw.substr(0, header_end);
    std::istringstream header_stream(header_block);
    std::string request_line;
    if (!std::getline(header_stream, request_line)) {
        throw std::runtime_error("missing request line");
    }
    if (!request_line.empty() && request_line.back() == '\r') {
        request_line.pop_back();
    }

    {
        std::istringstream input(request_line);
        std::string version;
        if (!(input >> request.method >> request.target >> version)) {
            throw std::runtime_error("malformed request line");
        }
    }

    std::string header_line;
    while (std::getline(header_stream, header_line)) {
        if (!header_line.empty() && header_line.back() == '\r') {
            header_line.pop_back();
        }
        if (header_line.empty()) {
            continue;
        }
        const auto colon = header_line.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        request.headers[to_lower(trim(header_line.substr(0, colon)))] = trim(header_line.substr(colon + 1));
    }

    std::size_t content_length = 0;
    if (const auto it = request.headers.find("content-length"); it != request.headers.end()) {
        content_length = static_cast<std::size_t>(std::stoul(it->second));
    }

    const std::size_t body_offset = header_end + 4U;
    while (raw.size() < body_offset + content_length) {
        const int received = ::recv(socket, buffer, static_cast<int>(sizeof(buffer)), 0);
        if (received <= 0) {
            return false;
        }
        raw.append(buffer, buffer + received);
    }

    request.body = raw.substr(body_offset, content_length);
    const auto query_pos = request.target.find('?');
    request.path = query_pos == std::string::npos ? request.target : request.target.substr(0, query_pos);
    if (query_pos != std::string::npos) {
        request.query_params = parse_form_encoded(request.target.substr(query_pos + 1));
    }
    return true;
}

std::string serialize_http_response(const HttpResponse& response) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << response.status_code << ' ' << response.status_text << "\r\n"
        << "Content-Type: " << response.content_type << "\r\n"
        << "Content-Length: " << response.body.size() << "\r\n"
        << "Cache-Control: no-store\r\n"
        << "Connection: close\r\n"
        << "X-Content-Type-Options: nosniff\r\n\r\n"
        << response.body;
    return oss.str();
}

}  // namespace

WebDashboardApp::WebDashboardApp(WebDashboardOptions options)
    : options_(std::move(options)) {}

WebDashboardApp::~WebDashboardApp() {
    stop();
}

void WebDashboardApp::start() {
    if (started_) {
        return;
    }

    start_host_service();
    try {
        start_http_server();
        started_ = true;
        secsgem::infra::log_info("web dashboard listening on " + url());
    } catch (const std::exception&) {
        stop_host_service();
        throw;
    }
}

void WebDashboardApp::stop() {
    if (!started_ && !server_running_) {
        return;
    }

    stop_http_server();
    stop_host_service();
    started_ = false;
}

std::string WebDashboardApp::url() const {
    const std::string host =
        (options_.host.empty() || options_.host == "0.0.0.0") ? "127.0.0.1" : options_.host;
    return "http://" + host + ":" + std::to_string(options_.port) + "/";
}

void WebDashboardApp::start_host_service() {
    std::lock_guard<std::mutex> lock(service_mutex_);
    host_service_.init(options_.config_path);
    host_service_.start();
}

void WebDashboardApp::stop_host_service() {
    std::lock_guard<std::mutex> lock(service_mutex_);
    host_service_.stop();
}

void WebDashboardApp::start_http_server() {
    secsgem::infra::WinsockContext::ensure_initialized();

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;

    addrinfo* result = nullptr;
    const std::string port_text = std::to_string(options_.port);
    if (::getaddrinfo(options_.host.c_str(), port_text.c_str(), &hints, &result) != 0) {
        throw std::runtime_error("failed to resolve dashboard bind address");
    }

    SOCKET listen_socket = invalid_socket();
    for (addrinfo* current = result; current != nullptr; current = current->ai_next) {
        listen_socket = ::socket(current->ai_family, current->ai_socktype, current->ai_protocol);
        if (listen_socket == invalid_socket()) {
            continue;
        }

        const BOOL reuse = TRUE;
        ::setsockopt(listen_socket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

        if (::bind(listen_socket, current->ai_addr, static_cast<int>(current->ai_addrlen)) == 0 &&
            ::listen(listen_socket, SOMAXCONN) == 0) {
            break;
        }

        ::closesocket(listen_socket);
        listen_socket = invalid_socket();
    }
    ::freeaddrinfo(result);

    if (listen_socket == invalid_socket()) {
        throw std::runtime_error("failed to bind web dashboard socket");
    }

    listen_socket_ = static_cast<std::uintptr_t>(listen_socket);
    server_running_ = true;
    accept_thread_ = std::thread(&WebDashboardApp::accept_loop, this);
}

void WebDashboardApp::stop_http_server() {
    server_running_ = false;

    SOCKET listen_socket = to_socket(listen_socket_);
    listen_socket_ = static_cast<std::uintptr_t>(invalid_socket());
    if (listen_socket != invalid_socket()) {
        ::shutdown(listen_socket, SD_BOTH);
        ::closesocket(listen_socket);
    }

    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }
}

void WebDashboardApp::accept_loop() {
    while (server_running_) {
        SOCKET listen_socket = to_socket(listen_socket_);
        if (listen_socket == invalid_socket()) {
            break;
        }

        sockaddr_in client_addr{};
        int client_length = sizeof(client_addr);
        SOCKET client_socket = ::accept(listen_socket, reinterpret_cast<sockaddr*>(&client_addr), &client_length);
        if (client_socket == invalid_socket()) {
            if (!server_running_) {
                break;
            }
            continue;
        }

        handle_client(static_cast<std::uintptr_t>(client_socket));
    }
}

void WebDashboardApp::handle_client(std::uintptr_t client_socket_handle) {
    SOCKET client_socket = to_socket(client_socket_handle);
    try {
        HttpRequest request;
        if (!receive_http_request(client_socket, request)) {
            ::shutdown(client_socket, SD_BOTH);
            ::closesocket(client_socket);
            return;
        }

        HttpResponse response;
        if (request.path == "/" && request.method == "GET") {
            response = html_response(kDashboardHtml);
        } else if (request.path == "/favicon.ico") {
            response = empty_response(204, "No Content");
        } else if (request.path == "/api/status" && request.method == "GET") {
            response = json_response(build_status_json());
        } else if (request.path == "/api/logs" && request.method == "GET") {
            const auto channel_it = request.query_params.find("channel");
            const std::string channel = channel_it == request.query_params.end() ? "app" : channel_it->second;
            const auto limit_it = request.query_params.find("limit");
            const std::size_t limit =
                parse_limit(limit_it == request.query_params.end() ? std::string{} : limit_it->second, 120);
            response = json_response(build_logs_json(channel, limit));
        } else if (request.path.rfind("/api/actions/", 0) == 0 && request.method == "POST") {
            const std::string action = request.path.substr(std::string("/api/actions/").size());
            response = json_response(build_action_json(action, request.body));
        } else if (request.path.rfind("/api/", 0) == 0) {
            response = error_json_response(404, "Not Found", "unknown API route");
        } else {
            response = empty_response(404, "Not Found");
        }

        send_all(client_socket, serialize_http_response(response));
    } catch (const std::exception& ex) {
        send_all(client_socket,
                 serialize_http_response(error_json_response(500, "Internal Server Error", ex.what())));
    }

    ::shutdown(client_socket, SD_BOTH);
    ::closesocket(client_socket);
}

std::string WebDashboardApp::build_status_json() const {
    std::lock_guard<std::mutex> lock(service_mutex_);
    const auto& config = host_service_.config();
    const std::string app_log = config.logging.file;
    const std::string hsms_log = secsgem::infra::Logger::derive_protocol_log_path(app_log, "hsms");
    const std::string tcp_log = secsgem::infra::Logger::derive_protocol_log_path(app_log, "tcp");

    std::ostringstream oss;
    oss << '{'
        << "\"running\":" << bool_json(host_service_.is_running()) << ','
        << "\"connected\":" << bool_json(host_service_.is_connected()) << ','
        << "\"state\":\"" << json_escape(secsgem::hsms::to_string(host_service_.state())) << "\","
        << "\"lastTransition\":\"" << json_escape(host_service_.last_transition_text()) << "\","
        << "\"statusText\":\"" << json_escape(host_service_.status_text()) << "\","
        << "\"pendingTransactions\":" << host_service_.pending_transaction_count() << ','
        << "\"configPath\":\"" << json_escape(options_.config_path) << "\","
        << "\"deviceId\":" << config.secsgem.device_id << ','
        << "\"equipment\":{"
        << "\"ip\":\"" << json_escape(config.equipment.ip) << "\","
        << "\"port\":" << config.equipment.port
        << "},"
        << "\"logs\":{"
        << "\"app\":\"" << json_escape(app_log) << "\","
        << "\"hsms\":\"" << json_escape(hsms_log) << "\","
        << "\"tcp\":\"" << json_escape(tcp_log) << "\""
        << "}"
        << '}';
    return oss.str();
}

std::string WebDashboardApp::build_logs_json(const std::string& channel, std::size_t limit) const {
    std::string path;
    {
        std::lock_guard<std::mutex> lock(service_mutex_);
        const std::string app_log = host_service_.config().logging.file;
        if (channel == "app") {
            path = app_log;
        } else if (channel == "hsms") {
            path = secsgem::infra::Logger::derive_protocol_log_path(app_log, "hsms");
        } else if (channel == "tcp") {
            path = secsgem::infra::Logger::derive_protocol_log_path(app_log, "tcp");
        } else {
            throw std::runtime_error("unsupported log channel: " + channel);
        }
    }

    std::ostringstream oss;
    oss << '{'
        << "\"channel\":\"" << json_escape(channel) << "\","
        << "\"path\":\"" << json_escape(path) << "\","
        << "\"content\":\"" << json_escape(tail_file_lines(path, limit)) << "\""
        << '}';
    return oss.str();
}

std::string WebDashboardApp::build_action_json(const std::string& action, const std::string& body) {
    const auto params = parse_form_encoded(body);
    ActionResult result;

    try {
        std::lock_guard<std::mutex> lock(service_mutex_);

        if (action == "load_config") {
            const auto path_it = params.find("path");
            const std::string new_path = path_it == params.end() ? std::string{} : trim(path_it->second);
            if (new_path.empty()) {
                throw std::runtime_error("config path is required");
            }
            host_service_.stop();
            host_service_.init(new_path);
            host_service_.start();
            options_.config_path = new_path;
            result.title = "Config reloaded";
            result.detail = "host restarted with " + new_path;
        } else if (action == "connect") {
            result.ok = host_service_.connect();
            result.title = result.ok ? "Connect requested" : "Connect failed";
            result.detail = host_service_.status_text();
        } else if (action == "disconnect") {
            host_service_.disconnect();
            result.title = "Disconnected";
            result.detail = host_service_.status_text();
        } else if (action == "select") {
            result.ok = host_service_.select();
            result.title = result.ok ? "Select OK" : "Select failed";
            result.detail = host_service_.status_text();
        } else if (action == "deselect") {
            result.ok = host_service_.deselect();
            result.title = result.ok ? "Deselect OK" : "Deselect failed";
            result.detail = host_service_.status_text();
        } else if (action == "linktest") {
            result.ok = host_service_.linktest();
            result.title = result.ok ? "Linktest OK" : "Linktest failed";
            result.detail = host_service_.status_text();
        } else if (action == "s1f1") {
            result.title = "S1F1 completed";
            result.detail = response_to_text(host_service_.send_s1f1());
        } else if (action == "s1f15") {
            result.title = "S1F15 completed";
            result.detail = response_to_text(host_service_.send_s1f15());
        } else if (action == "s1f17") {
            result.title = "S1F17 completed";
            result.detail = response_to_text(host_service_.send_s1f17());
        } else if (action == "s1f13") {
            const std::string mdln = trim(params.count("mdln") == 0 ? std::string{} : params.at("mdln"));
            const std::string softrev = trim(params.count("softrev") == 0 ? std::string{} : params.at("softrev"));
            result.title = "S1F13 completed";
            result.detail = response_to_text(
                host_service_.send_s1f13(mdln.empty() ? "HOST" : mdln, softrev.empty() ? "0.1.0" : softrev));
        } else if (action == "s2f13") {
            const auto it = params.find("ecids");
            result.title = "S2F13 completed";
            result.detail = response_to_text(host_service_.send_s2f13(
                parse_ecids(it == params.end() ? std::string{} : it->second)));
        } else if (action == "s2f15") {
            const auto ecid_it = params.find("ecid");
            const auto value_it = params.find("value");
            if (ecid_it == params.end() || trim(ecid_it->second).empty()) {
                throw std::runtime_error("ecid is required");
            }
            if (value_it == params.end()) {
                throw std::runtime_error("value is required");
            }
            result.title = "S2F15 completed";
            result.detail = response_to_text(host_service_.send_s2f15(
                static_cast<std::uint32_t>(std::stoul(trim(ecid_it->second))), value_it->second));
        } else if (action == "s2f41") {
            const auto rcmd_it = params.find("rcmd");
            if (rcmd_it == params.end() || trim(rcmd_it->second).empty()) {
                throw std::runtime_error("rcmd is required");
            }
            const auto param_it = params.find("params");
            result.title = "S2F41 completed";
            result.detail = response_to_text(host_service_.send_s2f41(
                trim(rcmd_it->second),
                parse_command_params(param_it == params.end() ? std::string{} : param_it->second)));
        } else {
            throw std::runtime_error("unsupported action: " + action);
        }
    } catch (const std::exception& ex) {
        result.ok = false;
        result.title = action + " failed";
        result.detail = ex.what();
    }

    std::ostringstream oss;
    oss << '{'
        << "\"ok\":" << bool_json(result.ok) << ','
        << "\"title\":\"" << json_escape(result.title) << "\","
        << "\"detail\":\"" << json_escape(result.detail) << "\""
        << '}';
    return oss.str();
}

}  // namespace secsgem::web
