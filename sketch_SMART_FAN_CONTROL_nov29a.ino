
#include <WiFi.h>
#include <WebServer.h>
#include <esp_arduino_version.h>

// FAN
#define PWM_PIN 22
#define TACH_PIN 21

// TRAFFIC LIGHT
#define GREEN_PIN 18
#define YELLOW_PIN 19
#define RED_PIN 23

#if ESP_ARDUINO_VERSION_MAJOR >= 4
const int PWM_MAX = 256;
#else
const int PWM_MAX = 255;
#endif

const char* SSID = "Lifehackstogo";
const char* PASSWORD = "Fan12345";

WebServer server(80);

portMUX_TYPE tachMux = portMUX_INITIALIZER_UNLOCKED;

volatile uint32_t pulses = 0;

uint32_t rpm = 0;
uint32_t lastMeasure = 0;

int speedPercent = 0;


// RPM measurement
void IRAM_ATTR tachISR() {

  portENTER_CRITICAL_ISR(&tachMux);
  pulses++;
  portEXIT_CRITICAL_ISR(&tachMux);

}


// TRAFFIC LIGHT
void updateTrafficLight() {

  bool running = rpm > 0 && speedPercent > 0;

  digitalWrite(GREEN_PIN,
    running && speedPercent <= 40);

  digitalWrite(YELLOW_PIN,
    running && speedPercent > 40 &&
    speedPercent <= 75);

  digitalWrite(RED_PIN,
    running && speedPercent > 75);

}


// FAN PWM CONTROL
void setSpeed(int percent) {

  speedPercent = constrain(percent, 0, 100);

  int duty =
    ((100 - speedPercent) * PWM_MAX + 50) / 100;

#if ESP_ARDUINO_VERSION_MAJOR >= 3

  ledcWrite(PWM_PIN, duty);

#else

  ledcWrite(0, duty);

#endif

  updateTrafficLight();

}


// SMARTPHONE DISPLAY
const char PAGE[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="en">

<head>

<meta charset="UTF-8">

<meta name="viewport"
content="width=device-width, initial-scale=1">

<title>Lifehackstogo Fan Control</title>

<style>

*{
  box-sizing:border-box;
}

body{
  margin:0;
  background:#080f1c;
  color:white;
  font-family:Arial,sans-serif;
  padding:15px;
}

.card{
  max-width:440px;
  margin:auto;
  padding:22px;
  background:#142133;
  border-radius:24px;
}

header{
  color:#62e6ae;
  display:flex;
  justify-content:space-between;
  font-weight:bold;
}

h2{
  text-align:center;
  font-size:21px;
  margin-top:25px;
}

svg{
  width:100%;
}

input{
  width:100%;
  height:35px;
  accent-color:var(--color);
}

.line{
  display:flex;
  justify-content:space-between;
  align-items:center;
}

#percent{
  font-size:32px;
  color:var(--color);
}

.buttons{
  display:grid;
  grid-template-columns:repeat(4,1fr);
  gap:7px;
  margin-top:12px;
}

button{
  background:#202f43;
  border:2px solid currentColor;
  border-radius:12px;
  padding:14px 0;
  font-weight:bold;
  font-size:16px;
}

button.active{
  background:var(--color);
  color:#101820 !important;
}

#status{
  color:var(--color);
  font-size:22px;
  text-align:center;
  font-weight:bold;
  margin-top:20px;
}

small{
  display:block;
  text-align:center;
  color:#a0aab8;
  margin-top:20px;
}

</style>

</head>

<body>

<div class="card" id="card"
style="--color:#8593a6">

<header>
<span>Lifehackstogo</span>
<span>WiFi</span>
</header>

<h2>SMART FAN CONTROL</h2>

<svg viewBox="0 0 280 165">

<path d="M37 134 A103 103 0 0 1 243 134"
stroke="#334359"
stroke-width="14"
fill="none"
stroke-linecap="round"/>

<path id="arc"
d="M37 134 A103 103 0 0 1 243 134"
pathLength="100"
stroke="#8593a6"
stroke-width="14"
fill="none"
stroke-dasharray="0 100"
stroke-linecap="round"/>

<text id="rpm"
x="140" y="103"
fill="white"
font-size="44"
font-weight="bold"
text-anchor="middle">0</text>

<text x="140" y="127"
fill="#a0aab8"
font-size="15"
text-anchor="middle">RPM</text>

<text id="level"
x="140" y="153"
font-size="19"
font-weight="bold"
fill="#8593a6"
text-anchor="middle">OFF</text>

</svg>

<div class="line">

<span>FAN SPEED</span>
<b id="percent">0%</b>

</div>

<input type="range"
id="slider" min="0" max="100" value="0">

<div class="buttons">

<button data-speed="0"
style="color:#8593a6">OFF</button>

<button data-speed="30"
style="color:#32df73">30%</button>

<button data-speed="60"
style="color:#ffdb28">60%</button>

<button data-speed="100"
style="color:#ff3939">MAX</button>

</div>

<div id="status">CONNECTING</div>

<small>Noctua NF-A9x14 PWM | ESP32</small>

</div>

<script>

const slider = document.getElementById('slider');
const card = document.getElementById('card');
const rpm = document.getElementById('rpm');
const arc = document.getElementById('arc');
const statusText = document.getElementById('status');

let editing = false;
let pending = 0;
let queue = Promise.resolve();


function showSpeed(v){

  v = Number(v);

  let color = '#8593a6';
  let level = 'OFF';

  if(v > 0 && v <= 40){

    color = '#32df73';
    level = 'LOW';

  }
  else if(v > 40 && v <= 75){

    color = '#ffdb28';
    level = 'MEDIUM';

  }
  else if(v > 75){

    color = '#ff3939';
    level = v === 100 ? 'MAX' : 'HIGH';

  }

  card.style.setProperty('--color',color);

  slider.value = v;

  document.getElementById('percent')
    .textContent = v + '%';

  document.getElementById('level')
    .textContent = level;

  document.getElementById('level')
    .setAttribute('fill',color);

  rpm.setAttribute('fill',color);

  arc.setAttribute('stroke',color);

  arc.setAttribute(
    'stroke-dasharray',v+' 100'
  );

  document.querySelectorAll('button')
    .forEach(b=>{

      b.classList.toggle(
        'active',
        Number(b.dataset.speed) === v
      );

    });

}


function send(v){

  showSpeed(v);

  pending++;

  queue = queue.catch(()=>{}).then(async()=>{

    try{

      const r = await fetch('/set?p='+v,{
        cache:'no-store'
      });

      if(!r.ok) throw Error();

    }
    catch(e){

      statusText.textContent = 'CONNECTION LOST';

    }
    finally{

      pending--;

    }

  });

}


slider.onpointerdown = ()=>editing=true;
slider.onpointerup = ()=>editing=false;
slider.onpointercancel = ()=>editing=false;

slider.oninput = ()=>showSpeed(slider.value);
slider.onchange = ()=>send(slider.value);

document.querySelectorAll('button')
  .forEach(b=>{

    b.onclick = ()=>send(b.dataset.speed);

  });


async function refresh(){

  try{

    const r = await fetch('/status',{
      cache:'no-store'
    });

    if(!r.ok) throw Error();

    const d = await r.json();

    rpm.textContent = d.rpm;

    statusText.textContent =
      d.rpm > 0 ? 'RUNNING' :
      d.speed > 0 ? 'STARTING / NO RPM' :
      'STOPPED';

    if(!editing && !pending)
      showSpeed(d.speed);

  }
  catch(e){

    rpm.textContent = '---';

    statusText.textContent = 'CONNECTION LOST';

  }
  finally{

    setTimeout(refresh,1000);

  }

}

showSpeed(0);
refresh();

</script>

</body>
</html>
)HTML";


// SETUP
void setup(){

  Serial.begin(115200);

  // Traffic light outputs
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(YELLOW_PIN, OUTPUT);
  pinMode(RED_PIN, OUTPUT);

  digitalWrite(GREEN_PIN, LOW);
  digitalWrite(YELLOW_PIN, LOW);
  digitalWrite(RED_PIN, LOW);

  // Fan PWM
  pinMode(PWM_PIN, OUTPUT);
  digitalWrite(PWM_PIN, HIGH);

#if ESP_ARDUINO_VERSION_MAJOR >= 3

  if(!ledcAttach(PWM_PIN,25000,8)){

    Serial.println("PWM setup failed");
    return;

  }

#else

  ledcSetup(0,25000,8);
  ledcAttachPin(PWM_PIN,0);

#endif

  setSpeed(0);

  // RPM input
  pinMode(TACH_PIN, INPUT_PULLUP);

  attachInterrupt(
    digitalPinToInterrupt(TACH_PIN),
    tachISR,
    FALLING
  );

  lastMeasure = millis();

  // WIFI
  WiFi.mode(WIFI_AP);

  if(!WiFi.softAP(SSID,PASSWORD)){

    Serial.println("WiFi failed");
    return;

  }

  Serial.println(WiFi.softAPIP());

  server.on("/",HTTP_GET,[](){

    server.send_P(200,"text/html",PAGE);

  });

  server.on("/set",HTTP_GET,[](){

    if(!server.hasArg("p")){

      server.send(400,"text/plain","Missing p");
      return;

    }

    String p = server.arg("p");

    if(p.length()==0 || p.length()>3){

      server.send(400,"text/plain","Invalid p");
      return;

    }

    for(unsigned int i=0;i<p.length();i++){

      if(p[i]<'0' || p[i]>'9'){

        server.send(400,"text/plain","Invalid p");
        return;

      }

    }

    setSpeed(p.toInt());

    server.send(200,"text/plain","OK");

  });

  server.on("/status",HTTP_GET,[](){

    String json =
      "{\"rpm\":"+String(rpm)+
      ",\"speed\":"+String(speedPercent)+"}";

    server.sendHeader("Cache-Control","no-store");

    server.send(200,"application/json",json);

  });

  server.begin();

}


// MAIN LOOP
void loop(){

  server.handleClient();

  uint32_t now = millis();
  uint32_t elapsed = now-lastMeasure;

  if(elapsed >= 1000){

    portENTER_CRITICAL(&tachMux);

    uint32_t n = pulses;
    pulses = 0;

    portEXIT_CRITICAL(&tachMux);

    rpm = (uint32_t)(
      ((uint64_t)n*30000ULL+elapsed/2)
      /elapsed
    );

    lastMeasure = now;

    updateTrafficLight();

  }

  delay(1);

}
