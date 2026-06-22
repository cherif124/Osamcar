// XiaoCar — Seeed XIAO ESP32-C3 + TB6612FNG
// 4x N20 3V 500RPM, links/rechts parallel (Panzer-Steuerung)
// Steuerung: WiFi-AP + WebSocket + Browser Dual-Stick (Kette links / Kette rechts)
// STBY ist hardverdrahtet auf 3V3 — kein GPIO dafuer.
// PWM-Cap begrenzt 3.7V LiPo effektiv auf ~3.0V fuer die Motoren.
//
// Benoetigte Library: "WebSockets" by Markus Sattler (Links2004)
// Board: Seeed XIAO ESP32C3 — Arduino-ESP32 core >= 3.0

#include <WiFi.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WebSocketsServer.h>

// ----- Pin-Belegung (XIAO ESP32-C3) -----
#define PWMA_PIN  2   // D0
#define AIN1_PIN  3   // D1
#define AIN2_PIN  4   // D2
#define PWMB_PIN  5   // D3
#define BIN1_PIN  6   // D4
#define BIN2_PIN  7   // D5

// ----- PWM -----
static const uint32_t PWM_FREQ = 20000;   // 20 kHz, ueber hoerbar
static const uint8_t  PWM_RES  = 8;       // 0..255
static const int      PWM_MAX  = 220;     // ~3.0V/3.7V * 255 — schont 3V N20-Motoren
static const float    DEADZONE = 0.03f;

// LEDC-API: in Arduino-ESP32 core 3.x adressiert man den Pin direkt,
// in 2.x noch ueber einen Kanal. Wir bauen beide Pfade hier ein.
#define PWMA_CH 0
#define PWMB_CH 1
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  #define PWMA_REF PWMA_PIN
  #define PWMB_REF PWMB_PIN
#else
  #define PWMA_REF PWMA_CH
  #define PWMB_REF PWMB_CH
#endif

// ----- WiFi AP -----
static const char* AP_SSID = "XiaoCar";
static const char* AP_PASS = "12345678";  // mind. 8 Zeichen

WebServer       server(80);
WebSocketsServer webSocket(81);

static unsigned long lastCmdMs = 0;
static const unsigned long FAILSAFE_MS = 400;

// ----- Browser-Seite: Dual-Stick Panzer-Controller (Mobile Landscape) -----
static const char INDEX_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1.0,maximum-scale=1.0,user-scalable=no,viewport-fit=cover">
<title>XiaoCar</title>
<style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{
  margin:0;padding:0;width:100%;height:100%;
  background:#1e1e24;color:#fff;
  font-family:'Segoe UI',sans-serif;
  overflow:hidden;touch-action:none;
  user-select:none;-webkit-user-select:none;
  position:fixed;inset:0;
  overscroll-behavior:none;
}
.portrait-warning{display:none}
@media (orientation:portrait){
  .portrait-warning{
    display:flex;position:fixed;inset:0;
    background:#1e1e24;z-index:1000;
    align-items:center;justify-content:center;
    flex-direction:column;gap:18px;
    text-align:center;padding:30px;
  }
  .control-room,.dashboard,.status-bar{display:none!important}
}
.portrait-warning .icon{font-size:4rem;color:#eccc68}
.portrait-warning .text{font-size:1.3rem;color:#eccc68}
.dashboard{
  position:fixed;top:8px;left:50%;transform:translateX(-50%);
  display:flex;gap:24px;
  background:#2f3542;padding:6px 18px;border-radius:12px;
  box-shadow:0 4px 10px rgba(0,0,0,0.3);
  font-family:monospace;font-size:1rem;z-index:10;
}
.motor-val{
  font-weight:bold;color:#eccc68;
  display:inline-block;min-width:3.2em;text-align:right;
}
.stick-wrapper{
  position:fixed;top:50%;transform:translateY(-50%);
  display:flex;flex-direction:column;align-items:center;gap:6px;
}
.stick-wrapper.left{left:3vw}
.stick-wrapper.right{right:3vw}
.joystick-container{
  position:relative;
  height:70vh;max-height:300px;min-height:160px;
  width:22vw;max-width:160px;min-width:100px;
  background:#2f3542;border-radius:30px;
  box-shadow:inset 0 5px 15px rgba(0,0,0,0.5);
  border:3px solid #535c68;
  touch-action:none;
}
.stick{
  position:absolute;
  width:90%;left:5%;aspect-ratio:1;
  background:radial-gradient(circle,#ff7f50 0%,#ff6348 100%);
  border-radius:50%;
  box-shadow:0 6px 15px rgba(0,0,0,0.6);
  touch-action:none;
  top:0;
  transition:background 0.1s;
}
.stick.active{
  background:radial-gradient(circle,#ff6348 0%,#ee5253 100%);
}
.label{
  font-weight:bold;color:#a4b0be;
  text-transform:uppercase;font-size:0.7rem;letter-spacing:1px;
}
.status-bar{
  position:fixed;bottom:8px;left:50%;transform:translateX(-50%);
  display:flex;align-items:center;gap:6px;
  font-size:0.75rem;color:#a4b0be;
}
.led{
  width:9px;height:9px;border-radius:50%;
  background:#57606f;transition:background 0.2s,box-shadow 0.2s;
}
.led.ok{background:#2ed573;box-shadow:0 0 8px #2ed573}
.led.err{background:#ff4757;box-shadow:0 0 8px #ff4757}
</style>
</head>
<body>
<div class="portrait-warning">
  <div class="icon">&#x21BB;</div>
  <div class="text">Bitte Handy quer halten</div>
</div>
<div class="dashboard">
  <div>L:<span id="valLeft" class="motor-val">0</span>%</div>
  <div>R:<span id="valRight" class="motor-val">0</span>%</div>
</div>
<div class="control-room">
  <div class="stick-wrapper left">
    <div class="joystick-container" id="container-left">
      <div class="stick" id="stick-left"></div>
    </div>
    <div class="label">Kette Links</div>
  </div>
  <div class="stick-wrapper right">
    <div class="joystick-container" id="container-right">
      <div class="stick" id="stick-right"></div>
    </div>
    <div class="label">Kette Rechts</div>
  </div>
</div>
<div class="status-bar">
  <div class="led" id="led"></div>
  <span id="status">verbinde...</span>
</div>
<script>
const carState={left:0,right:0};
const statusEl=document.getElementById('status');
const ledEl=document.getElementById('led');
const resetHandlers=[];
let ws=null,lastSent='',lastSendMs=0;

function connect(){
  ws=new WebSocket('ws://'+location.hostname+':81/');
  ws.onopen =()=>{statusEl.textContent='verbunden';ledEl.className='led ok';};
  ws.onclose=()=>{statusEl.textContent='getrennt - reconnect...';ledEl.className='led err';setTimeout(connect,1000);};
  ws.onerror=()=>{try{ws.close();}catch(e){}};
}
connect();

setupJoystick('stick-left', 'container-left', 'left',  'valLeft');
setupJoystick('stick-right','container-right','right', 'valRight');

function setupJoystick(stickId, containerId, side, outputId){
  const stick = document.getElementById(stickId);
  const container = document.getElementById(containerId);
  const output = document.getElementById(outputId);
  let activePointerId = null;
  let startY = 0;
  let currentY = 0;
  let centerPos = 0;
  let maxMove = 0;

  function computeBounds(){
    const cr = container.getBoundingClientRect();
    const sr = stick.getBoundingClientRect();
    centerPos = (cr.height - sr.height) / 2;
    maxMove = centerPos;
    stick.style.top = (centerPos + currentY) + 'px';
  }
  requestAnimationFrame(computeBounds);
  window.addEventListener('resize', computeBounds);
  window.addEventListener('orientationchange', ()=>setTimeout(computeBounds,150));

  // Pointer Events erlauben Multi-Touch (jeder Stick haelt seinen eigenen Pointer).
  stick.addEventListener('pointerdown', start);
  stick.addEventListener('pointermove', move);
  stick.addEventListener('pointerup', end);
  stick.addEventListener('pointercancel', end);
  stick.addEventListener('lostpointercapture', end);

  function start(e){
    if (activePointerId !== null) return;
    e.preventDefault();
    activePointerId = e.pointerId;
    try { stick.setPointerCapture(e.pointerId); } catch(err) {}
    stick.classList.add('active');
    startY = e.clientY - currentY;
  }

  function move(e){
    if (e.pointerId !== activePointerId) return;
    e.preventDefault();
    let deltaY = e.clientY - startY;
    if (deltaY < -maxMove) deltaY = -maxMove;
    if (deltaY >  maxMove) deltaY =  maxMove;
    currentY = deltaY;
    stick.style.top = (centerPos + currentY) + 'px';
    const percent = maxMove > 0 ? Math.round((currentY / maxMove) * -100) : 0;
    output.innerText = percent;
    carState[side] = percent;
    sendData();
  }

  function end(e){
    if (activePointerId === null) return;
    if (e && e.pointerId !== undefined && e.pointerId !== activePointerId) return;
    forceReset();
    sendData(true);
  }

  // Setzt Stick + Zustand zurueck, egal ob gerade ein Pointer aktiv ist.
  function forceReset(){
    if (activePointerId !== null){
      try { stick.releasePointerCapture(activePointerId); } catch(err) {}
    }
    activePointerId = null;
    stick.classList.remove('active');
    currentY = 0;
    stick.style.top = centerPos + 'px';
    output.innerText = 0;
    carState[side] = 0;
  }
  resetHandlers.push(forceReset);
}

function sendData(force){
  if (!ws || ws.readyState !== 1) return;
  const now = Date.now();
  if (!force && now - lastSendMs < 50) return;
  const msg = carState.left + ',' + carState.right;
  if (msg === lastSent && !force) return;
  ws.send(msg);
  lastSent = msg;
  lastSendMs = now;
}

// Heartbeat: 200 ms — Failsafe (400 ms) bleibt ruhig, solange ein Stick gehalten wird.
setInterval(()=>{
  if (ws && ws.readyState === 1){
    const msg = carState.left + ',' + carState.right;
    ws.send(msg);
    lastSent = msg;
    lastSendMs = Date.now();
  }
}, 200);

// Sicherheit: bei Bildschirmsperre oder App-/Tab-Wechsel sofort stoppen.
// Sonst sendet der Heartbeat den letzten Stick-Wert weiter und das Auto faehrt
// ungebremst, falls 'pointerup' nicht mehr feuert.
// Bewusst nur 'visibilitychange'/'pagehide' — die auf Mobile zuverlaessigen
// Signale. 'blur' wuerde auf Handy-Browsern (Adressleiste, Notification-Shade)
// mitten in der Fahrt grundlos stoppen.
function emergencyStop(){
  resetHandlers.forEach(fn=>fn());
  carState.left = 0;
  carState.right = 0;
  sendData(true);
}
document.addEventListener('visibilitychange', ()=>{ if(document.hidden) emergencyStop(); });
window.addEventListener('pagehide', emergencyStop);
</script>
</body>
</html>
)HTML";

// ----- Motor-Treiber -----
static inline float clampf(float v, float lo, float hi){
  return v < lo ? lo : (v > hi ? hi : v);
}

static void setMotor(int in1, int in2, int pwmRef, float speed){
  // speed in -1..1
  // pwmRef ist Pin (core 3.x) oder Kanal (core 2.x) — siehe PWMA_REF/PWMB_REF.
  if (fabsf(speed) < DEADZONE){
    digitalWrite(in1, LOW);
    digitalWrite(in2, LOW);
    ledcWrite(pwmRef, 0);
    return;
  }
  if (speed > 0.f){
    digitalWrite(in1, HIGH);
    digitalWrite(in2, LOW);
  } else {
    digitalWrite(in1, LOW);
    digitalWrite(in2, HIGH);
  }
  int duty = (int)(fabsf(speed) * PWM_MAX);
  if (duty > PWM_MAX) duty = PWM_MAX;
  ledcWrite(pwmRef, duty);
}

static void stopAll(){
  setMotor(AIN1_PIN, AIN2_PIN, PWMA_REF, 0.f);
  setMotor(BIN1_PIN, BIN2_PIN, PWMB_REF, 0.f);
}

// ----- WebSocket-Handler -----
static void onWsEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t len){
  switch (type){
    case WStype_CONNECTED: {
      IPAddress ip = webSocket.remoteIP(num);
      Serial.printf("[ws] #%u verbunden von %s\n", num, ip.toString().c_str());
      lastCmdMs = millis();
    } break;

    case WStype_DISCONNECTED:
      Serial.printf("[ws] #%u getrennt\n", num);
      stopAll();
      break;

    case WStype_TEXT: {
      // payload-Form: "L,R"  Integer-Prozent -100..100
      char buf[24];
      size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
      memcpy(buf, payload, n);
      buf[n] = '\0';
      char* comma = strchr(buf, ',');
      if (!comma) return;
      *comma = '\0';
      long lpct = strtol(buf, nullptr, 10);
      long rpct = strtol(comma + 1, nullptr, 10);
      float left  = clampf(lpct / 100.0f, -1.f, 1.f);
      float right = clampf(rpct / 100.0f, -1.f, 1.f);
      // Mapping-Korrektur (Hardware-Verdrahtung):
      // App-Stick LINKS  -> Kanal B (= physisch linke Kette),  Vorzeichen invertiert (Polung)
      // App-Stick RECHTS -> Kanal A (= physisch rechte Kette), Vorzeichen normal
      setMotor(BIN1_PIN, BIN2_PIN, PWMB_REF, -right);
      setMotor(AIN1_PIN, AIN2_PIN, PWMA_REF,  -left);
      lastCmdMs = millis();
    } break;

    default: break;
  }
}

// ----- HTTP -----
static void handleRoot(){
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

static void handleNotFound(){
  server.send(404, "text/plain", "not found");
}

// ----- Arduino -----
void setup(){
  Serial.begin(115200);
  delay(200);
  Serial.println("\nXiaoCar boot");

  pinMode(AIN1_PIN, OUTPUT); digitalWrite(AIN1_PIN, LOW);
  pinMode(AIN2_PIN, OUTPUT); digitalWrite(AIN2_PIN, LOW);
  pinMode(BIN1_PIN, OUTPUT); digitalWrite(BIN1_PIN, LOW);
  pinMode(BIN2_PIN, OUTPUT); digitalWrite(BIN2_PIN, LOW);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  // Core 3.x: Pin direkt verwenden
  ledcAttach(PWMA_PIN, PWM_FREQ, PWM_RES);
  ledcAttach(PWMB_PIN, PWM_FREQ, PWM_RES);
#else
  // Core 2.x: Kanal konfigurieren + Pin an Kanal binden
  ledcSetup(PWMA_CH, PWM_FREQ, PWM_RES);
  ledcSetup(PWMB_CH, PWM_FREQ, PWM_RES);
  ledcAttachPin(PWMA_PIN, PWMA_CH);
  ledcAttachPin(PWMB_PIN, PWMB_CH);
#endif
  ledcWrite(PWMA_REF, 0);
  ledcWrite(PWMB_REF, 0);

  WiFi.mode(WIFI_AP);
  // Kanal 1, nicht versteckt, max. 1 Client — nur ein Controller steuert das Auto.
  WiFi.softAP(AP_SSID, AP_PASS, 1, 0, 1);
  IPAddress ip = WiFi.softAPIP();
  Serial.printf("AP %s gestartet — http://%s\n", AP_SSID, ip.toString().c_str());

  if (MDNS.begin("xiaocar")){
    Serial.println("mDNS aktiv — http://xiaocar.local");
  }

  server.on("/", handleRoot);
  server.onNotFound(handleNotFound);
  server.begin();

  webSocket.begin();
  webSocket.onEvent(onWsEvent);

  lastCmdMs = millis();
  Serial.println("setup fertig");
}

void loop(){
  server.handleClient();
  webSocket.loop();

  // Failsafe nur einmal ausloesen, nicht in jeder Iteration neu schreiben.
  static bool failsafeActive = false;
  if (millis() - lastCmdMs > FAILSAFE_MS){
    if (!failsafeActive){
      stopAll();
      failsafeActive = true;
    }
  } else {
    failsafeActive = false;
  }
}
