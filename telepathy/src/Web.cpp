#include "Server.hpp"

#include "json.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <chrono>
#include <ctime>
#include <fstream>
#include <sstream>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#endif

/// @file Web.cpp
/// @brief The server's stats page: who is in, how hard it is working, and how full its disk is.
///
/// One page, `/`, that asks `/stats.json` for numbers every two seconds and draws them; nothing on it
/// changes anything. It listens on the address the session does, on @ref Server::Config::webPort.
/// It is plain HTTP with no login: it shows names and addresses, so keep the session on the LAN.

using nlohmann::json;
namespace fs = std::filesystem;

namespace telepathy {
namespace {

/// @brief CPU time this process has used, in seconds, and what it holds in memory, in bytes.
struct Usage {
    double cpu = 0;
    double rss = 0;
    int threads = 0;
};

Usage usage()
{
    Usage u;
#ifdef _WIN32
    FILETIME created, exited, kernel, user;
    if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
        const auto seconds = [](const FILETIME& f) {
            return static_cast<double>((static_cast<std::uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime) * 1e-7;
        };
        u.cpu = seconds(kernel) + seconds(user);
    }
    PROCESS_MEMORY_COUNTERS m{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m)) u.rss = static_cast<double>(m.WorkingSetSize);
    u.threads = 1;
#else
    std::ifstream in("/proc/self/stat");
    std::string line;
    std::getline(in, line);
    const auto close = line.rfind(')');   // the name can hold spaces; everything after it cannot
    if (close != std::string::npos) {
        std::istringstream rest(line.substr(close + 2));
        std::vector<std::string> f{std::istream_iterator<std::string>(rest), {}};
        // fields from the third on: utime is the 14th, stime the 15th, threads the 20th, rss the 24th
        if (f.size() > 21) {
            const double tick = static_cast<double>(sysconf(_SC_CLK_TCK));
            u.cpu = (std::stod(f[11]) + std::stod(f[12])) / tick;
            u.threads = std::stoi(f[17]);
            u.rss = std::stod(f[21]) * static_cast<double>(sysconf(_SC_PAGESIZE));
        }
    }
#endif
    return u;
}

/// @brief The machine's load and memory, where the system says (Linux); zeros elsewhere.
json machine()
{
    json m{{"cores", std::thread::hardware_concurrency()}, {"load", json::array()}, {"memTotal", 0}, {"memAvailable", 0}};
#ifndef _WIN32
    std::ifstream load("/proc/loadavg");
    double a = 0, b = 0, c = 0;
    if (load >> a >> b >> c) m["load"] = {a, b, c};
    std::ifstream mem("/proc/meminfo");
    std::string key;
    std::uint64_t kb = 0;
    std::string unit;
    while (mem >> key >> kb) {
        std::getline(mem, unit);
        if (key == "MemTotal:") m["memTotal"] = kb * 1024;
        else if (key == "MemAvailable:") m["memAvailable"] = kb * 1024;
    }
#endif
    return m;
}

double wallNow() { return static_cast<double>(std::time(nullptr)); }

// In pieces: one string literal may only be so long for some compilers.
const char* const page[] = {
R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>telepathy - server</title>
<style>
:root{--bg:#07060d;--panel:#100e1c;--line:#2a2545;--ink:#e8e4ff;--dim:#8a84ad;--pink:#ff3ea5;--cyan:#2ee6ff;
--lime:#9dff3e;--gold:#ffc93e;--red:#ff4d4d;--violet:#a77bff}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--ink);font:14px/1.45 ui-monospace,Consolas,"DejaVu Sans Mono",monospace;
background-image:linear-gradient(rgba(255,255,255,.025) 1px,transparent 1px),linear-gradient(90deg,rgba(255,255,255,.025) 1px,transparent 1px);
background-size:24px 24px}
header{display:flex;flex-wrap:wrap;align-items:baseline;gap:8px 24px;padding:18px 24px 10px}
h1{margin:0;font-size:28px;letter-spacing:.18em;color:var(--pink);text-shadow:0 0 10px rgba(255,62,165,.45)}
.meta{color:var(--dim)}
.meta b{color:var(--ink);font-weight:600}
#state{display:inline-block;width:10px;height:10px;border-radius:50%;background:var(--dim);margin-right:6px}
#state.ok{background:var(--lime);box-shadow:0 0 8px var(--lime)}
#state.bad{background:var(--red);box-shadow:0 0 8px var(--red)}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,520px),1fr));gap:16px;padding:8px 24px 24px}
.tiles{grid-column:1/-1;display:grid;grid-template-columns:repeat(auto-fit,minmax(160px,1fr));gap:12px}
.tile{background:var(--panel);border:1px solid var(--line);border-left:3px solid var(--c,var(--cyan));padding:10px 14px;border-radius:6px}
.tile .k{color:var(--dim);font-size:12px;letter-spacing:.12em}
.tile .v{font-size:24px;font-weight:700;color:var(--c,var(--cyan));white-space:nowrap}
.tile .s{color:var(--dim);font-size:12px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
section{background:var(--panel);border:1px solid var(--line);border-top:3px solid var(--c,var(--cyan));border-radius:6px;padding:12px 16px;min-width:0}
section.wide{grid-column:1/-1}
h2{margin:0 0 10px;font-size:13px;letter-spacing:.2em;color:var(--c,var(--cyan))}
table{width:100%;border-collapse:collapse}
th{color:var(--dim);font-weight:400;font-size:12px;text-align:left;padding:4px 8px;border-bottom:1px solid var(--line)}
td{padding:6px 8px;border-bottom:1px solid rgba(42,37,69,.6);white-space:nowrap}
td.n,th.n{text-align:right}
.lead{color:var(--gold);font-size:11px;border:1px solid var(--gold);border-radius:3px;padding:0 4px;margin-left:6px}
.off td{color:var(--dim)}
.bar{height:8px;background:#1c1830;border-radius:4px;overflow:hidden;min-width:60px}
.bar i{display:block;height:100%;background:var(--pink)}
.graphs{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:14px}
.graph .t{display:flex;justify-content:space-between;color:var(--dim);font-size:12px}
.graph .t b{color:var(--c);font-weight:600}
canvas{width:100%;height:90px;display:block;background:#0b0a14;border:1px solid var(--line);border-radius:4px}
.disk{display:flex;height:22px;border-radius:4px;overflow:hidden;background:#1c1830;margin:4px 0 12px;border:1px solid var(--line)}
.disk i{display:block;height:100%}
.legend{display:flex;flex-wrap:wrap;gap:4px 16px;color:var(--dim);font-size:12px;margin-bottom:8px}
.legend span::before{content:"";display:inline-block;width:10px;height:10px;margin-right:6px;vertical-align:-1px;background:var(--c)}
dl{display:grid;grid-template-columns:auto 1fr;gap:4px 16px;margin:0}
dt{color:var(--dim);white-space:nowrap}
dd{margin:0;text-align:right}
pre{margin:0;max-height:260px;overflow:auto;color:var(--dim);font:12px/1.5 inherit;white-space:pre-wrap}
.empty{color:var(--dim);padding:8px 0}
</style></head>
)HTML",
R"HTML(<body>
<header><h1>TELEPATHY</h1>
<span class="meta"><span id="state"></span><span id="conn">connecting</span></span>
<span class="meta">up <b id="uptime">-</b></span>
<span class="meta">session <b id="addr">-</b></span>
<span class="meta">protocol <b id="ver">-</b></span>
<span class="meta" id="tempo"></span></header>
<main>
<div class="tiles">
 <div class="tile" style="--c:var(--pink)"><div class="k">IN THE SESSION</div><div class="v" id="tPeers">-</div><div class="s" id="tPeersS"></div></div>
 <div class="tile" style="--c:var(--cyan)"><div class="k">CPU</div><div class="v" id="tCpu">-</div><div class="s" id="tCpuS"></div></div>
 <div class="tile" style="--c:var(--violet)"><div class="k">MEMORY</div><div class="v" id="tMem">-</div><div class="s" id="tMemS"></div></div>
 <div class="tile" style="--c:var(--gold)"><div class="k">LOOP LAG</div><div class="v" id="tLag">-</div><div class="s">how late the server's one thread wakes</div></div>
 <div class="tile" style="--c:var(--lime)"><div class="k">NETWORK</div><div class="v" id="tNet">-</div><div class="s" id="tNetS"></div></div>
 <div class="tile" style="--c:var(--red)"><div class="k">STORAGE</div><div class="v" id="tDisk">-</div><div class="s" id="tDiskS"></div></div>
</div>
<section class="wide" style="--c:var(--pink)"><h2>WHO'S IN</h2>
<table><thead><tr><th>USER</th><th>FROM</th><th class="n">CONNECTED</th><th class="n">IDLE</th><th class="n">RECEIVED</th><th class="n">SENT</th><th class="n">QUEUED</th><th>UPLOAD</th></tr></thead>
<tbody id="peers"></tbody></table></section>
<section class="wide" style="--c:var(--cyan)"><h2>PERFORMANCE - LAST 5 MINUTES</h2><div class="graphs">
 <div class="graph" style="--c:var(--cyan)"><div class="t">CPU (% of one core)<b id="gCpu"></b></div><canvas id="cCpu"></canvas></div>
 <div class="graph" style="--c:var(--lime)"><div class="t"><span>NETWORK in / <span style="color:var(--pink)">out</span></span><b id="gNet"></b></div><canvas id="cNet"></canvas></div>
 <div class="graph" style="--c:var(--gold)"><div class="t">LOOP LAG (ms)<b id="gLag"></b></div><canvas id="cLag"></canvas></div>
 <div class="graph" style="--c:var(--violet)"><div class="t">MEMORY<b id="gMem"></b></div><canvas id="cMem"></canvas></div>
</div></section>
<section style="--c:var(--red)"><h2>STORAGE</h2>
<div class="disk" id="diskbar"></div>
<div class="legend"><span style="--c:var(--pink)">loops</span><span style="--c:var(--violet)">rest of the disk</span><span style="--c:#1c1830">free</span></div>
<dl id="storage"></dl></section>
<section style="--c:var(--violet)"><h2>MACHINE &amp; TOTALS</h2><dl id="totals"></dl></section>
<section class="wide" style="--c:var(--gold)"><h2>LOG</h2><pre id="log"></pre></section>
</main>
)HTML",
R"HTML(<script>
"use strict";
const $=id=>document.getElementById(id);
const css=n=>getComputedStyle(document.documentElement).getPropertyValue(n).trim();
function bytes(n){if(!(n>=0))return"-";const u=["B","KB","MB","GB","TB"];let i=0;while(n>=1024&&i<u.length-1){n/=1024;i++}return(i?n.toFixed(n<10?2:n<100?1:0):n)+" "+u[i]}
function rate(n){return bytes(n)+"/s"}
function span(s){if(!(s>=0))return"-";s=Math.floor(s);const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60),x=s%60;
 return d?d+"d "+h+"h":h?h+"h "+m+"m":m?m+"m "+x+"s":x+"s"}
function cell(tr,text,cls){const td=document.createElement("td");td.textContent=text;if(cls)td.className=cls;tr.appendChild(td);return td}
function pairs(el,rows){el.replaceChildren();for(const[k,v]of rows){const dt=document.createElement("dt");dt.textContent=k;const dd=document.createElement("dd");dd.textContent=v;el.append(dt,dd)}}
function draw(id,series,fixedMax){
 const c=$(id),r=devicePixelRatio||1,w=c.clientWidth,h=c.clientHeight;
 if(c.width!==w*r||c.height!==h*r){c.width=w*r;c.height=h*r}
 const g=c.getContext("2d");g.setTransform(r,0,0,r,0,0);g.clearRect(0,0,w,h);
 let max=fixedMax||0;for(const s of series)for(const v of s.data)max=Math.max(max,v);if(!max)max=1;max*=1.1;
 g.strokeStyle="rgba(255,255,255,.06)";g.lineWidth=1;
 for(let i=1;i<4;i++){const y=Math.round(h*i/4)+.5;g.beginPath();g.moveTo(0,y);g.lineTo(w,y);g.stroke()}
 for(const s of series){const d=s.data,n=300;if(!d.length)continue;
  g.beginPath();d.forEach((v,i)=>{const x=w-(d.length-1-i)*w/(n-1),y=h-2-(h-4)*v/max;i?g.lineTo(x,y):g.moveTo(x,y)});
  g.strokeStyle=s.color;g.lineWidth=1.5;g.shadowColor=s.color;g.shadowBlur=6;g.stroke();g.shadowBlur=0;
  g.lineTo(w,h);g.lineTo(w-(d.length-1)*w/(n-1),h);g.closePath();g.globalAlpha=.12;g.fillStyle=s.color;g.fill();g.globalAlpha=1}
 g.fillStyle=css("--dim");g.font="11px ui-monospace,monospace";g.fillText(s0(max/1.1),4,12);
 function s0(v){return series[0].fmt?series[0].fmt(v):(Math.round(v*10)/10)}
}
function show(j){
 const s=j.server,p=j.process,m=j.machine,t=j.totals,st=j.storage,h=j.history;
 $("uptime").textContent=span(s.uptime);$("addr").textContent=s.listen+":"+s.port;$("ver").textContent="v"+s.version;
 $("tempo").textContent=j.tempo&&j.tempo.bpm?(j.tempo.playing?"playing ":"stopped ")+(+j.tempo.bpm).toFixed(1)+" bpm":"";
 const on=new Set(j.peers.map(x=>x.user));
 $("tPeers").textContent=j.peers.length+" / "+j.users.length;
 $("tPeersS").textContent=j.peers.length?j.peers.map(x=>x.user).join(", "):"nobody in";
 $("tCpu").textContent=p.cpu.toFixed(1)+" %";
 $("tCpuS").textContent=m.load.length?"load "+m.load.map(x=>x.toFixed(2)).join(" ")+" on "+m.cores+" cores":m.cores+" cores";
 $("tMem").textContent=bytes(p.rss);
 $("tMemS").textContent=m.memTotal?bytes(m.memAvailable)+" of "+bytes(m.memTotal)+" free":p.threads+" thread(s)";
 const lag=h.lag.length?h.lag[h.lag.length-1]:0;$("tLag").textContent=lag.toFixed(1)+" ms";
 const ni=h.in.length?h.in[h.in.length-1]:0,no=h.out.length?h.out[h.out.length-1]:0;
 $("tNet").textContent="\u2193"+bytes(ni)+" \u2191"+bytes(no);$("tNetS").textContent="per second; "+bytes(t.bytesIn)+" in, "+bytes(t.bytesOut)+" out in all";
 $("tDisk").textContent=bytes(st.used);$("tDiskS").textContent=st.files+" files, "+bytes(st.available)+" free";
)HTML",
R"HTML( const tb=$("peers");tb.replaceChildren();
 for(const x of j.peers){const tr=document.createElement("tr");
  const u=cell(tr,x.user);if(x.leader){const l=document.createElement("span");l.className="lead";l.textContent="LEADS";u.appendChild(l)}
  cell(tr,x.from);cell(tr,span(s.now-x.since),"n");cell(tr,span(x.idle),"n");cell(tr,bytes(x.bytesIn),"n");cell(tr,bytes(x.bytesOut),"n");
  cell(tr,x.queued,"n");const up=cell(tr,"");
  if(x.uploading>=0){const b=document.createElement("div");b.className="bar";const i=document.createElement("i");i.style.width=(100*x.uploading).toFixed(0)+"%";b.appendChild(i);up.appendChild(b)}
  else up.textContent="-";
  tb.appendChild(tr)}
 for(const u of j.users)if(!on.has(u)){const tr=document.createElement("tr");tr.className="off";cell(tr,u);cell(tr,"not connected");for(let i=0;i<6;i++)cell(tr,"",i<5?"n":"");tb.appendChild(tr)}
 if(!j.users.length){const tr=document.createElement("tr");const td=cell(tr,"no users");td.colSpan=8;td.className="empty";tb.appendChild(tr)}
 const fmtB=v=>bytes(v);
 draw("cCpu",[{data:h.cpu,color:css("--cyan")}],5);$("gCpu").textContent=p.cpu.toFixed(1)+" %";
 draw("cNet",[{data:h.in,color:css("--lime"),fmt:v=>rate(v)},{data:h.out,color:css("--pink")}],1024);$("gNet").textContent=rate(ni)+" / "+rate(no);
 draw("cLag",[{data:h.lag,color:css("--gold")}],2);$("gLag").textContent=lag.toFixed(2)+" ms";
 draw("cMem",[{data:h.rss,color:css("--violet"),fmt:fmtB}]);$("gMem").textContent=bytes(p.rss);
 const cap=st.capacity||1,other=Math.max(0,cap-st.free-st.used);
 const bar=$("diskbar");bar.replaceChildren();
 for(const[v,c]of[[st.used,css("--pink")],[other,css("--violet")]]){const i=document.createElement("i");i.style.width=(100*v/cap)+"%";i.style.minWidth=v>0?"3px":"0";i.style.background=c;bar.appendChild(i)}
 pairs($("storage"),[["folder",st.path],["loops stored",st.loops+(st.partial?" (+"+st.partial+" arriving)":"")],["files",st.files],
  ["space taken by loops",bytes(st.used)],["free on the disk",bytes(st.free)+" ("+(100*st.free/cap).toFixed(1)+" %)"],
  ["free to this user",bytes(st.available)],["disk size",bytes(st.capacity)]]);
 pairs($("totals"),[["started",new Date(s.started*1000).toLocaleString()],["connections",t.connections],["logins",t.logins],
  ["refused logins",t.refused],["frames in / out",t.framesIn+" / "+t.framesOut],["received",bytes(t.bytesIn)],["sent",bytes(t.bytesOut)],
  ["loops stored since start",t.loopsStored+" ("+bytes(t.bytesStored)+")"],["fetches",t.fetches],["process CPU time",p.cpuSeconds.toFixed(1)+" s"],
  ["threads",p.threads],["machine memory",m.memTotal?bytes(m.memTotal-m.memAvailable)+" used of "+bytes(m.memTotal):"-"]]);
 const lg=$("log"),atEnd=lg.scrollTop+lg.clientHeight>=lg.scrollHeight-4;lg.textContent=j.log.join("\n");if(atEnd)lg.scrollTop=lg.scrollHeight;
}
async function poll(){
 try{const r=await fetch("stats.json",{cache:"no-store"});if(!r.ok)throw new Error(r.status);show(await r.json());
  $("state").className="ok";$("conn").textContent="live"}
 catch(e){$("state").className="bad";$("conn").textContent="no answer from the server"}
 setTimeout(poll,2000)}
poll();
</script></body></html>
)HTML",
nullptr};

/// @brief Answers one request and hangs up.
asio::awaitable<void> answer(asio::ip::tcp::socket socket, const Server& server)
{
    // a request that dawdles is dropped: a page that asks does so at once
    asio::steady_timer limit(socket.get_executor());
    limit.expires_after(std::chrono::seconds(5));
    limit.async_wait([&socket](const asio::error_code& ec) {
        if (!ec) {
            asio::error_code ignored;
            socket.close(ignored);
        }
    });

    std::string request;
    char buf[2048];
    while (request.find("\r\n\r\n") == std::string::npos && request.size() < 8192) {
        const auto [ec, n] = co_await socket.async_read_some(asio::buffer(buf), asio::as_tuple(asio::use_awaitable));
        if (ec || n == 0) co_return;
        request.append(buf, n);
    }
    limit.cancel();

    const auto lineEnd = request.find("\r\n");
    std::istringstream first(request.substr(0, lineEnd));
    std::string method, target;
    first >> method >> target;
    target = target.substr(0, target.find('?'));

    std::string status = "200 OK", type, body;
    if (method != "GET" && method != "HEAD") {
        status = "405 Method Not Allowed";
        type = "text/plain";
        body = "only GET\n";
    } else if (target == "/" || target == "/index.html") {
        type = "text/html; charset=utf-8";
        for (const char* const* p = page; *p; ++p) body += *p;
    } else if (target == "/stats.json") {
        type = "application/json";
        body = server.stats();
    } else {
        status = "404 Not Found";
        type = "text/plain";
        body = "not here\n";
    }

    std::string out = "HTTP/1.0 " + status + "\r\nContent-Type: " + type +
                      "\r\nContent-Length: " + std::to_string(body.size()) +
                      "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff"
                      "\r\nContent-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; "
                      "style-src 'unsafe-inline'; connect-src 'self'\r\nConnection: close\r\n\r\n";
    if (method != "HEAD") out += body;
    co_await asio::async_write(socket, asio::buffer(out), asio::as_tuple(asio::use_awaitable));
    asio::error_code ec;
    socket.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
}

}  // namespace

asio::awaitable<void> Server::web()
{
    asio::ip::tcp::acceptor acceptor(io);
    try {
        acceptor = asio::ip::tcp::acceptor(io, {asio::ip::make_address(config.listen),
                                                static_cast<std::uint16_t>(config.webPort)});
    } catch (const std::exception& e) {
        log("no stats page: port " + std::to_string(config.webPort) + ": " + e.what());
        co_return;
    }
    log("stats page on http://" + config.listen + ":" + std::to_string(config.webPort) + "/");
    for (;;) {
        auto [ec, socket] = co_await acceptor.async_accept(asio::as_tuple(asio::use_awaitable));
        if (ec) continue;
        asio::co_spawn(io, answer(std::move(socket), *this), asio::detached);
    }
}

asio::awaitable<void> Server::sample()
{
    asio::steady_timer tick(io);
    Usage was = usage();
    double wasAt = now();
    Counters wasCounted = counters;
    for (int n = 0;; ++n) {
        if (n % 5 == 0) {   // the folder is walked now and then, not on every request
            Disk d;
            std::error_code ec;
            for (auto it = fs::recursive_directory_iterator(config.storage, ec);
                 !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                std::error_code e2;
                if (!it->is_regular_file(e2)) continue;
                ++d.files;
                d.used += it->file_size(e2);
                const auto ext = it->path().extension();
                if (ext == ".flac") ++d.loops;
                else if (ext == ".part") ++d.partial;
            }
            const fs::space_info room = fs::space(config.storage, ec);
            if (!ec) {
                d.capacity = room.capacity;
                d.free = room.free;
                d.available = room.available;
            }
            disk = d;
        }

        tick.expires_after(std::chrono::seconds(1));
        const auto due = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        co_await tick.async_wait(asio::as_tuple(asio::use_awaitable));
        // how late the wake-up came: everything shares this one thread, so this is how long a
        // peer's frame could have waited too
        const double lag = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - due).count();

        const Usage u = usage();
        const double at = now();
        const double dt = std::max(1e-3, at - wasAt);
        Sample s;
        s.at = wallNow();
        s.cpu = 100.0 * (u.cpu - was.cpu) / dt;
        s.rss = u.rss;
        s.in = static_cast<double>(counters.bytesIn - wasCounted.bytesIn) / dt;
        s.out = static_cast<double>(counters.bytesOut - wasCounted.bytesOut) / dt;
        s.lag = std::max(0.0, lag);
        s.peers = static_cast<int>(peers.size());
        history.push_back(s);
        while (history.size() > 300) history.pop_front();
        was = u;
        wasAt = at;
        wasCounted = counters;
    }
}

std::string Server::stats() const
{
    const double at = now();
    const Usage u = usage();
    json j;
    j["server"] = {{"version", version}, {"started", startedWall}, {"uptime", at - startedAt},
                   {"now", wallNow()}, {"listen", config.listen}, {"port", config.port}, {"web", config.webPort}};
    j["process"] = {{"rss", u.rss}, {"threads", u.threads}, {"cpuSeconds", u.cpu},
                    {"cpu", history.empty() ? 0.0 : history.back().cpu}};
    j["machine"] = machine();
    j["totals"] = {{"connections", counters.connections}, {"logins", counters.logins}, {"refused", counters.refused},
                   {"bytesIn", counters.bytesIn}, {"bytesOut", counters.bytesOut}, {"framesIn", counters.framesIn},
                   {"framesOut", counters.framesOut}, {"loopsStored", counters.loopsStored},
                   {"bytesStored", counters.bytesStored}, {"fetches", counters.fetches}};

    json in = json::array();
    for (const auto& p : peers) {
        const auto& t = p->traffic();
        in.push_back({{"user", p->user()}, {"leader", p.get() == leader()}, {"from", t.from}, {"since", t.since},
                      {"idle", at - t.heard}, {"bytesIn", t.bytesIn}, {"bytesOut", t.bytesOut},
                      {"framesIn", t.framesIn}, {"framesOut", t.framesOut}, {"queued", p->queued()},
                      {"uploading", p->uploading()}});
    }
    j["peers"] = in;
    json users = json::array();
    for (const auto& [name, key] : config.users) users.push_back(name);   // names only, never the keys
    j["users"] = users;
    j["tempo"] = tempo.empty() ? json() : json::parse(tempo, nullptr, false);

    j["storage"] = {{"path", config.storage.string()}, {"used", disk.used}, {"files", disk.files},
                    {"loops", disk.loops}, {"partial", disk.partial}, {"indexed", store.list().size()},
                    {"capacity", disk.capacity}, {"free", disk.free}, {"available", disk.available}};

    json h = {{"at", json::array()}, {"cpu", json::array()}, {"rss", json::array()}, {"in", json::array()},
              {"out", json::array()}, {"lag", json::array()}, {"peers", json::array()}};
    for (const Sample& s : history) {
        h["at"].push_back(s.at);
        h["cpu"].push_back(std::round(s.cpu * 10) / 10);
        h["rss"].push_back(s.rss);
        h["in"].push_back(std::round(s.in));
        h["out"].push_back(std::round(s.out));
        h["lag"].push_back(std::round(s.lag * 100) / 100);
        h["peers"].push_back(s.peers);
    }
    j["history"] = h;
    j["log"] = json(std::vector<std::string>(recent.begin(), recent.end()));
    return j.dump();
}

}  // namespace telepathy
