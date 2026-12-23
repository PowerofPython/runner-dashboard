#include "webui.h"

#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>

#include "config.h"
#include "picture.h"

static WebServer server(80);
static Settings* cfg = nullptr;
static std::function<String()> statusLines;
static std::function<void(bool)> onSaved;
static bool started = false;
static String formToken;            // random per boot; must come back with every save
static unsigned long lastSaveMs = 0;
static const unsigned long MIN_SAVE_GAP_MS = 10000;  // limits redraws (panel wear, blocking)

static String escape(const String& in) {
  String out;
  for (char c : in) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

// Picture editor. The browser does the work: crop, shrink, stretch the contrast and dither
// to black dots (Floyd-Steinberg), so the clock only receives the finished bitmap.
// W and H are defined just before this script.
static const char PICTURE_JS[] = R"JS(
const $=i=>document.getElementById(i),pc=$('pc'),g=pc.getContext('2d');
let src=null,cx=.5,cy=.5,bits=null;
$('pf').onchange=e=>{
  const f=e.target.files[0];if(!f)return;
  const im=new Image();
  im.onload=()=>{
    const k=Math.min(1,1200/Math.max(im.width,im.height));
    src=document.createElement('canvas');
    src.width=Math.max(1,Math.round(im.width*k));src.height=Math.max(1,Math.round(im.height*k));
    const s=src.getContext('2d');
    s.fillStyle='#fff';s.fillRect(0,0,src.width,src.height);
    s.imageSmoothingQuality='high';s.drawImage(im,0,0,src.width,src.height);
    URL.revokeObjectURL(im.src);
    cx=cy=.5;$('pz').value=1;$('pb').value=0;$('pm').textContent='';$('pe').hidden=false;render();
  };
  im.onerror=()=>{$('pe').hidden=true;$('pm').textContent="Couldn't open that picture. Try a JPEG or PNG."};
  im.src=URL.createObjectURL(f);
};
const scale=()=>Math.max(W/src.width,H/src.height)*$('pz').value;
function render(){
  const k=scale(),w=W/k,h=H/k,mx=w/src.width/2,my=h/src.height/2;
  cx=Math.min(1-mx,Math.max(mx,cx));cy=Math.min(1-my,Math.max(my,cy));
  g.imageSmoothingQuality='high';
  g.drawImage(src,cx*src.width-w/2,cy*src.height-h/2,w,h,0,0,W,H);
  const d=g.getImageData(0,0,W,H),n=W*H,v=new Float32Array(n);
  for(let i=0;i<n;i++)v[i]=.299*d.data[4*i]+.587*d.data[4*i+1]+.114*d.data[4*i+2];
  const o=Float32Array.from(v).sort(),lo=o[n*.01|0],hi=o[n*.99|0],r=hi-lo>8?255/(hi-lo):1,b=+$('pb').value;
  for(let i=0;i<n;i++)v[i]=((r>1?(v[i]-lo)*r:v[i])-128)*1.15+128+b;
  bits=new Uint8Array((W+7>>3)*H);
  for(let y=0;y<H;y++)for(let x=0;x<W;x++){
    const i=y*W+x,q=v[i]<128?0:255,e=(Math.min(255,Math.max(0,v[i]))-q)/16;
    if(x+1<W)v[i+1]+=e*7;
    if(y+1<H){if(x)v[i+W-1]+=e*3;v[i+W]+=e*5;if(x+1<W)v[i+W+1]+=e}
    if(!q)bits[y*(W+7>>3)+(x>>3)]|=128>>(x&7);
    d.data[4*i]=d.data[4*i+1]=d.data[4*i+2]=q;d.data[4*i+3]=255;
  }
  g.putImageData(d,0,0);
}
$('pz').oninput=$('pb').oninput=render;
let at=null;
pc.onpointerdown=e=>{at=[e.clientX,e.clientY];pc.setPointerCapture(e.pointerId)};
pc.onpointermove=e=>{
  if(!at)return;
  const k=scale()*pc.clientWidth/W;
  cx-=(e.clientX-at[0])/k/src.width;cy-=(e.clientY-at[1])/k/src.height;
  at=[e.clientX,e.clientY];render();
};
pc.onpointerup=pc.onpointercancel=()=>at=null;
$('ps').onsubmit=()=>{$('ph').value=Array.from(bits,b=>b.toString(16).padStart(2,'0')).join('')};
)JS";

static String pictureSection() {
  String token = "<input type='hidden' name='t' value='" + formToken + "'>";
  String h =
      "<h3>Picture</h3><p class='status'>Shown in black and white beside the miles. "
      "Close-ups of one face or object look best.</p>"
      "<input type='file' id='pf' accept='image/*' aria-label='Choose a picture'>"
      "<p id='pm' class='status'></p><div id='pe' hidden>"
      "<canvas id='pc' width='" + String(PICTURE_W) + "' height='" + String(PICTURE_H) + "'></canvas>"
      "<small>Drag the picture to move it.</small>"
      "<label>Zoom<input type='range' id='pz' min='1' max='5' step='0.02' value='1'></label>"
      "<label>Brightness<input type='range' id='pb' min='-90' max='90' value='0'></label>"
      "<form id='ps' method='post' action='/picture'>" + token +
      "<input type='hidden' name='p' id='ph'><button type='submit'>Put it on the clock</button>"
      "</form></div>";
  if (picture::bitmap()) {
    h += "<form method='post' action='/picture'>" + token +
         "<input type='hidden' name='remove' value='1'>"
         "<button type='submit'>Remove the current picture</button></form>";
  }
  h += "<script>const W=" + String(PICTURE_W) + ",H=" + String(PICTURE_H) + ";";
  h += PICTURE_JS;
  h += "</script>";
  return h;
}

static String option(int value, const char* label, bool selected) {
  return "<option value='" + String(value) + (selected ? "' selected>" : "'>") + label + "</option>";
}

static String page(const String& notice, bool isError) {
  String h =
      "<!doctype html><html><head><meta charset='utf-8'>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>Runner's clock</title><style>"
      "body{font-family:sans-serif;max-width:420px;margin:24px auto;padding:0 16px;color:#222}"
      "label{display:block;margin:14px 0;font-size:14px}"
      "fieldset{border:0;padding:0;margin:0}"
      "input,select{display:block;width:100%;box-sizing:border-box;padding:8px;margin-top:4px;font-size:18px}"
      "button{padding:10px 18px;font-size:16px;margin-top:6px}"
      ".note{padding:8px 12px;border-radius:6px;background:#e7f4e4}.err{background:#fbe9e7}"
      "canvas{width:100%;image-rendering:pixelated;touch-action:none;cursor:grab}"
      ".status{color:#555;font-size:14px;line-height:1.6}small{color:#666}"
      "</style></head><body><h2>Runner's clock</h2>";
  if (notice.length()) {
    h += "<p class='note";
    h += isError ? " err" : "";
    h += "'>";
    h += escape(notice);
    h += "</p>";
  }
  h += "<p class='status'>";
  h += statusLines ? statusLines() : String();
  h += "</p><form method='post' action='/save'><input type='hidden' name='t' value='";
  h += formToken;
  h += "'>"
       "<label>Goal<select name='period' id='gp'>";
  static const char* periods[] = {"No goal", "Every week", "Every month", "Every year"};
  static const char* units[] = {"Miles", "Feet climbed"};
  for (int i = 0; i < 4; i++) h += option(i, periods[i], i == (int)cfg->goal.period);
  h += "</select></label><fieldset id='gf'><label>Amount<input type='number' name='goal' min='1' "
       "max='" + String(goal::MAX_FEET) + "' required value='";
  if (cfg->goal.amount > 0) h += String(cfg->goal.amount);
  h += "'></label><label>Counting<select name='unit'>";
  for (int i = 0; i < 2; i++) h += option(i, units[i], i == (int)cfg->goal.unit);
  h += "</select></label><small>Weeks start on Monday.</small></fieldset>"
       "<script>{const p=document.getElementById('gp'),f=document.getElementById('gf');"
       "(p.onchange=()=>{f.hidden=f.disabled=p.value=='0'})()}</script>"
       "<label>Time zone (POSIX TZ)<input type='text' name='tz' maxlength='64' value='";
  h += escape(cfg->tz);
  h += "'><small>US Eastern is EST5EDT,M3.2.0,M11.1.0 &middot; Central CST6CDT,M3.2.0,M11.1.0 "
       "&middot; Mountain MST7MDT,M3.2.0,M11.1.0 &middot; Pacific PST8PDT,M3.2.0,M11.1.0</small>"
       "</label><button type='submit'>Save</button></form>";
  h += pictureSection();
  h += "</body></html>";
  return h;
}

static bool validTz(const String& tz) {
  if (!tz.length() || tz.length() > 64) return false;
  for (char c : tz) {
    if (c < 0x21 || c > 0x7e) return false;  // printable ASCII, no spaces
  }
  return true;
}

// The request must come from this clock's own page: its Origin (or Referer) must name this
// device, and it must carry the per-boot form token. Stops other web pages opened on the
// home network from changing settings behind someone's back (CSRF).
// Requests must address this device by name or IP. Blocks DNS-rebinding pages, which
// could otherwise read the form token through a hostname they control.
static bool hostIsUs() {
  String host = server.hostHeader();
  int colon = host.indexOf(':');
  if (colon >= 0) host = host.substring(0, colon);
  host.toLowerCase();
  return host == MDNS_HOSTNAME ".local" || host == WiFi.localIP().toString();
}

static bool fromOwnPage() {
  if (!hostIsUs() || server.arg("t") != formToken) return false;
  String origin = server.header("Origin");
  if (!origin.length()) {
    origin = server.header("Referer");
    int slash = origin.indexOf('/', 8);  // keep scheme://host[:port]
    if (slash > 0) origin = origin.substring(0, slash);
  }
  if (!origin.length()) return true;  // token matched; some browsers send neither header
  String ip = "http://" + WiFi.localIP().toString();
  return origin == "http://" MDNS_HOSTNAME ".local" || origin == ip;
}

static void handleSave() {
  if (!fromOwnPage()) {
    server.send(403, "text/html", page("That save didn't come from this page. Reload and try again.", true));
    return;
  }
  Goal goal;
  String tz = server.arg("tz");
  tz.trim();
  if (!server.hasArg("period") ||
      !goal::make(server.arg("period").toInt(), server.arg("unit").toInt(),
                  server.arg("goal").toInt(), goal)) {
    server.send(400, "text/html",
                page("Enter a goal of up to 20,000 miles or 3,000,000 feet, or choose No goal.", true));
    return;
  }
  if (!validTz(tz)) {
    server.send(400, "text/html", page("That time zone doesn't look right. Try one of the examples.", true));
    return;
  }

  bool tzChanged = tz != cfg->tz;
  if (!tzChanged && goal == cfg->goal) {
    server.sendHeader("Location", "/?saved=1");  // nothing to do: no flash write, no redraw
    server.send(303);
    return;
  }
  if (lastSaveMs && millis() - lastSaveMs < MIN_SAVE_GAP_MS) {
    server.send(429, "text/html", page("The screen is still updating. Try again in a few seconds.", true));
    return;
  }
  lastSaveMs = millis();
  cfg->goal = goal;
  cfg->tz = tz;
  settings::saveGoalAndTz(cfg->goal, cfg->tz);
  if (tzChanged) {
    setenv("TZ", cfg->tz.c_str(), 1);
    tzset();
  }
  Serial.printf("Settings page: goal %d %s, period %d, tz %s\n", goal.amount,
                goal.unit == GoalUnit::Feet ? "ft" : "mi", (int)goal.period, cfg->tz.c_str());

  // Redirect first so a refresh doesn't resubmit, then redraw (takes a few seconds).
  server.sendHeader("Location", "/?saved=1");
  server.send(303);
  if (onSaved) onSaved(true);
}

static void handlePicture() {
  if (!fromOwnPage()) {
    server.send(403, "text/html", page("That picture didn't come from this page. Reload and try again.", true));
    return;
  }
  if (lastSaveMs && millis() - lastSaveMs < MIN_SAVE_GAP_MS) {
    server.send(429, "text/html", page("The screen is still updating. Try again in a few seconds.", true));
    return;
  }
  lastSaveMs = millis();
  bool ok = server.hasArg("remove") ? picture::remove() : picture::saveHex(server.arg("p"));
  if (!ok) {
    server.send(400, "text/html", page("The clock couldn't save that picture. Choose it again and retry.", true));
    return;
  }
  Serial.println(picture::bitmap() ? "Settings page: new picture" : "Settings page: picture removed");
  server.sendHeader("Location", "/?saved=1");
  server.send(303);
  if (onSaved) onSaved(false);
}

void webui::begin(Settings& c, std::function<String()> status, std::function<void(bool)> saved) {
  cfg = &c;
  statusLines = std::move(status);
  onSaved = std::move(saved);

  char tok[17];
  snprintf(tok, sizeof(tok), "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  formToken = tok;
  static const char* headerKeys[] = {"Origin", "Referer"};
  server.collectHeaders(headerKeys, 2);

  if (MDNS.begin(MDNS_HOSTNAME)) MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, []() {
    if (!hostIsUs()) {
      server.send(421, "text/plain", "Use http://" MDNS_HOSTNAME ".local/");
      return;
    }
    bool saved = server.hasArg("saved");
    server.send(200, "text/html", page(saved ? "Saved. The screen is updating." : "", false));
  });
  server.on("/save", HTTP_POST, handleSave);
  server.on("/picture", HTTP_POST, handlePicture);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  server.begin();
  started = true;
  Serial.printf("Settings page: http://%s.local/ or http://%s/\n", MDNS_HOSTNAME,
                WiFi.localIP().toString().c_str());
}

void webui::handle() {
  if (started) server.handleClient();
}
