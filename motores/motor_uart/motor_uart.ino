#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <MPU6050_tockn.h>
#include <ESP32Servo.h>

// === CONFIGURACIÓN DE PINES ===
// Motores (ESC / Servos)
#define RMOT_PIN 13
#define LMOT_PIN 14

// I2C Unificado (MPU-6050 y GY-271 QMC5883L)
#define I2C_SDA_PIN 25
#define I2C_SCL_PIN 26

// Dirección I2C del chip QMC5883L
#define QMC_ADDR 0x0D

// === CONFIGURACIÓN WI-FI (AP) ===
const char* ssid = "ESP32_Dron_Control";
const char* password = "password123";

WebServer server(80);

// === INSTANCIAS DE SENSORES Y MOTORES ===
MPU6050 mpu6050(Wire);
Servo RMOT, LMOT;

// === VARIABLES GLOBALES DE ESTADO ===
int raw_mx = 0, raw_my = 0, raw_mz = 0;
int pulsoMD = 1500, pulsoMI = 1500;
int aceleracionPct = 0;
char direccionLetra = 'R';

// UART desde el receptor LoRa: TX GPIO17 -> RX GPIO15, GND comun.
// Texto X,Y\n, 115200 baudios, 8N1. No se agrega ninguna libreria.
constexpr int JOYSTICK_UART_RX_PIN = 15;
constexpr int JOYSTICK_UART_TX_PIN = 17; // No hace falta conectar este TX.
char joystickLine[24];
size_t joystickLineLength = 0;
bool discardJoystickLine = false;
// Arranca con el joystick web original. La pagina permite elegir UART/LoRa.
bool controlPorUART = false;
// Diagnostico de recepcion; no cambia la salida ni el failsafe de motores.
unsigned long uartBytesRecibidos = 0;
unsigned long uartTramasValidas = 0;
unsigned long uartTramasInvalidas = 0;
unsigned long ultimoUARTValido = 0;
int uartRawX = -1, uartRawY = -1;
// Muestra circular de los ultimos bytes para diagnosticar formato y cableado.
uint8_t uartMuestra[64] = {};
size_t uartMuestraLength = 0;
size_t uartMuestraNext = 0;

// Variables del joystick recibidas por UART y convertidas a los rangos originales.
int j_x_val = 0; // Giro: -250 a 250
int j_y_val = 0; // Aceleración: -500 a 500
unsigned long ultimoMuestreo = 0;
unsigned long ultimaLecturaJoystick = 0; // Failsafe (seguridad por pérdida de señal)

// === PÁGINA HTML / DASHBOARD ===
const char html_page[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
  <title>Telemetría y Control Dron</title>
  <style>
    body { font-family: Arial, sans-serif; text-align: center; margin: 0; padding: 15px; background-color: #1a1a1a; color: #fff; touch-action: manipulation; }
    h1 { color: #ffaa00; margin-bottom: 10px; font-size: 1.4rem; }
    .card { background: #2a2a2a; padding: 15px; margin: 12px auto; width: 95%; max-width: 520px; border-radius: 10px; box-shadow: 0 4px 10px rgba(0,0,0,0.6); }
    h2 { color: #00ffcc; font-size: 1.15rem; margin-top: 5px; border-bottom: 1px solid #444; padding-bottom: 5px; }
    p { margin: 8px 0; font-size: 0.95rem; }
    span { font-weight: bold; color: #ffcc00; }
    .status-box { display: flex; justify-content: space-around; flex-wrap: wrap; }
    .status-item { min-width: 120px; margin: 5px; }
    
    /* Estilos del Joystick Virtual */
    #joy-container {
      width: 200px; height: 200px; background: #333; border-radius: 50%;
      position: relative; margin: 20px auto; touch-action: none;
      box-shadow: inset 0 0 15px rgba(0,0,0,0.8); border: 2px solid #555;
    }
    #joy-knob {
      width: 60px; height: 60px; background: #00ffcc; border-radius: 50%;
      position: absolute; top: 50%; left: 50%;
      transform: translate(-50%, -50%);
      box-shadow: 0 4px 8px rgba(0,0,0,0.6); pointer-events: none;
    }
  </style>
</head>
<body>
  <h1>Panel de Control del Dron</h1>

  <!-- SECCIÓN JOYSTICK VIRTUAL -->
  <div class="card">
    <h2>Control de Vuelo</h2>
    <label for="control-source">Mando:</label>
    <select id="control-source">
      <option value="web" selected>Joystick de esta página</option>
      <option value="uart">UART / LoRa</option>
    </select>
    <p>Recepción: <span id="uart-status">Esperando datos de la placa...</span></p>
    <p>UART bruto X/Y: <span id="uart-raw">—</span></p>
    <p>Bytes: <span id="uart-bytes">0</span> · Tramas válidas: <span id="uart-valid">0</span> · Inválidas: <span id="uart-invalid">0</span></p>
    <p>Últimos bytes (texto): <span id="uart-text" style="overflow-wrap:anywhere">—</span></p>
    <p>Últimos bytes (hex): <span id="uart-hex" style="overflow-wrap:anywhere">—</span></p>
    <div id="joy-container">
      <div id="joy-knob"></div>
    </div>
    <div class="status-box">
      <div class="status-item"><p>Eje X: <span id="jx">0</span></p></div>
      <div class="status-item"><p>Eje Y: <span id="jy">0</span></p></div>
    </div>
    <div class="status-box">
      <div class="status-item"><p>Aceleración: <span id="acel">0</span>%</p></div>
      <div class="status-item"><p>Dirección: <span id="dir">R</span></p></div>
    </div>
  </div>

  <!-- SECCIÓN SENSORES Y MOTORES -->
  <div class="card">
    <h2>Estado de Motores</h2>
    <div class="status-box">
      <div class="status-item"><p>Motor Izq (LMOT): <span id="mot_i">1500</span> µs</p></div>
      <div class="status-item"><p>Motor Der (RMOT): <span id="mot_d">1500</span> µs</p></div>
    </div>
    <h2>Telemetría (MPU-6050 & QMC5883L)</h2>
    <div class="status-box">
      <div class="status-item"><p>Pitch: <span id="pitch">0</span>°</p></div>
      <div class="status-item"><p>Roll: <span id="roll">0</span>°</p></div>
      <div class="status-item"><p>Yaw (Mag): <span id="mz">0</span></p></div>
    </div>
  </div>

  <script>
    // Lógica del Joystick Virtual
    const joyContainer = document.getElementById('joy-container');
    const joyKnob = document.getElementById('joy-knob');
    let isDragging = false;
    let maxDist = 70; // Rango de movimiento máximo del knob
    let joyX = 0, joyY = 0; // Datos a enviar
    const controlSource = document.getElementById('control-source');
    controlSource.addEventListener('change', () => {
      resetJoy();
      controlSource.disabled = true;
      fetch(`/control?fuente=${controlSource.value}`, {method: 'POST'})
        .then(response => {
          if (!response.ok) throw new Error('No se pudo cambiar el mando');
        })
        .catch(() => alert('No se pudo confirmar el mando. Revisá la conexión.'))
        .finally(() => { controlSource.disabled = false; });
    });

    function moveJoy(e) {
      if(!isDragging || controlSource.disabled || controlSource.value !== 'web') return;
      e.preventDefault();
      let rect = joyContainer.getBoundingClientRect();
      let cx = e.clientX || (e.touches && e.touches[0].clientX);
      let cy = e.clientY || (e.touches && e.touches[0].clientY);

      let x = cx - rect.left - rect.width/2;
      let y = cy - rect.top - rect.height/2;
      let dist = Math.sqrt(x*x + y*y);

      if (dist > maxDist) {
        x = (x / dist) * maxDist;
        y = (y / dist) * maxDist;
      }

      joyKnob.style.transform = `translate(calc(-50% + ${x}px), calc(-50% + ${y}px))`;

      // Mapear: x (-250 a 250), y (-500 a 500, invertido para que adelante sea positivo)
      joyX = Math.round((x / maxDist) * 250);
      joyY = Math.round(-(y / maxDist) * 500);
    }

    function resetJoy() {
      isDragging = false;
      joyKnob.style.transform = 'translate(-50%, -50%)';
      joyX = 0;
      joyY = 0;
    }

    joyContainer.addEventListener('mousedown', () => isDragging = true);
    joyContainer.addEventListener('touchstart', () => isDragging = true);
    document.addEventListener('mouseup', resetJoy);
    document.addEventListener('touchend', resetJoy);
    document.addEventListener('mousemove', moveJoy);
    document.addEventListener('touchmove', moveJoy, {passive: false});

    // El joystick original funciona cuando se elige el mando web.
    setInterval(() => {
      if (!controlSource.disabled && controlSource.value === 'web') {
        fetch(`/joystick?x=${joyX}&y=${joyY}`).catch(()=>{});
      }
    }, 100);

    // Leer Telemetría del ESP32 (Cada 250ms)
    setInterval(() => {
      fetch('/datos')
        .then(response => response.json())
        .then(data => {
          if (!controlSource.disabled && controlSource.value !== data.fuente) {
            resetJoy();
            controlSource.value = data.fuente;
          }
          let uartStatus = 'Sin bytes UART en RX15';
          if (data.uart_bytes > 0) {
            if (data.uart_validas === 0) uartStatus = 'Llegan bytes, pero ninguna trama X,Y válida';
            else if (data.uart_edad_ms > 500) uartStatus = 'Sin trama UART válida en los últimos 500 ms';
            else if (data.uart_x === 2048 && data.uart_y === 2048) uartStatus = 'UART válido: llega neutro (2048,2048)';
            else uartStatus = 'UART válido: llegan órdenes';
          }
          document.getElementById('uart-status').innerText = uartStatus;
          document.getElementById('uart-raw').innerText = data.uart_validas > 0 ? `${data.uart_x},${data.uart_y}` : '—';
          document.getElementById('uart-bytes').innerText = data.uart_bytes;
          document.getElementById('uart-valid').innerText = data.uart_validas;
          document.getElementById('uart-invalid').innerText = data.uart_invalidas;
          const muestra = data.uart_muestra || [];
          document.getElementById('uart-text').innerText = muestra.map(byte => {
            if (byte === 10) return String.fromCharCode(92) + 'n';
            if (byte === 13) return String.fromCharCode(92) + 'r';
            if (byte >= 32 && byte <= 126) return String.fromCharCode(byte);
            return String.fromCharCode(92) + 'x' + byte.toString(16).padStart(2, '0');
          }).join('') || '—';
          document.getElementById('uart-hex').innerText = muestra.map(byte => byte.toString(16).padStart(2, '0')).join(' ') || '—';
          document.getElementById('jx').innerText = data.jx;
          document.getElementById('jy').innerText = data.jy;
          document.getElementById('acel').innerText = data.acel;
          document.getElementById('dir').innerText = data.dir;
          document.getElementById('mot_i').innerText = data.m_izq;
          document.getElementById('mot_d').innerText = data.m_der;
          document.getElementById('pitch').innerText = data.pitch;
          document.getElementById('roll').innerText = data.roll;
          document.getElementById('mz').innerText = data.mz; // Usamos Mag Z para simplificar visual
        }).catch(()=>{});
    }, 250); 
  </script>
</body>
</html>
)rawliteral";

// === RUTAS DEL SERVIDOR WEB ===
void handleRoot() {
  server.send(200, "text/html", html_page);
}

void seleccionarFuente(bool usarUART) {
  if (controlPorUART == usarUART) return;
  controlPorUART = usarUART;
  j_x_val = 0;
  j_y_val = 0;
  ultimaLecturaJoystick = 0;
  joystickLineLength = 0;
  discardJoystickLine = false;
  // Descartar datos anteriores al cambio de mando.
  while (Serial2.available()) Serial2.read();
}

void handleControl() {
  if (!server.hasArg("fuente") ||
      (server.arg("fuente") != "web" && server.arg("fuente") != "uart")) {
    server.send(400, "text/plain", "Fuente invalida");
    return;
  }
  seleccionarFuente(server.arg("fuente") == "uart");
  server.send(200, "text/plain", "OK");
}

void handleJoystick() {
  if (controlPorUART) {
    server.send(409, "text/plain", "Control por UART activo");
    return;
  }
  if (server.hasArg("x") && server.hasArg("y")) {
    j_x_val = server.arg("x").toInt();
    j_y_val = server.arg("y").toInt();
    ultimaLecturaJoystick = millis(); // Actualizar temporizador de seguridad
  }
  server.send(200, "text/plain", "OK");
}

// Mantiene centro exacto en 2048 y los extremos originales de control.
int convertirEjeUART(int raw, int limite) {
  const int delta = raw - 2048;
  return delta < 0 ? delta * limite / 2048 : delta * limite / 2047;
}

bool procesarJoystickUART(const char* line) {
  int valores[2] = {0, 0};
  const char* cursor = line;
  for (int eje = 0; eje < 2; ++eje) {
    int digitos = 0;
    while (*cursor >= '0' && *cursor <= '9') {
      if (++digitos > 4) return false;
      valores[eje] = valores[eje] * 10 + (*cursor++ - '0');
    }
    if (digitos == 0 || valores[eje] > 4095) return false;
    if (eje == 0) {
      if (*cursor++ != ',') return false;
    } else if (*cursor != '\0') {
      return false;
    }
  }
  uartRawX = valores[0];
  uartRawY = valores[1];
  ultimoUARTValido = millis();
  ++uartTramasValidas;
  if (controlPorUART) {
    j_x_val = convertirEjeUART(valores[0], 250);
    // El receptor envia Y bajo para avance; el control original usa Y positivo.
    j_y_val = -convertirEjeUART(valores[1], 500);
    ultimaLecturaJoystick = ultimoUARTValido;
  }
  return true;
}

void leerJoystickUART() {
  while (Serial2.available()) {
    const char c = static_cast<char>(Serial2.read());
    ++uartBytesRecibidos;
    uartMuestra[uartMuestraNext] = static_cast<uint8_t>(c);
    uartMuestraNext = (uartMuestraNext + 1) % sizeof(uartMuestra);
    if (uartMuestraLength < sizeof(uartMuestra)) ++uartMuestraLength;
    if (c == '\n') {
      if (!discardJoystickLine && joystickLineLength > 0) {
        // Acepta tambien finales CRLF sin permitir CR dentro de los numeros.
        if (joystickLine[joystickLineLength - 1] == '\r') --joystickLineLength;
        joystickLine[joystickLineLength] = '\0';
        if (!procesarJoystickUART(joystickLine)) ++uartTramasInvalidas;
      } else if (discardJoystickLine) {
        ++uartTramasInvalidas;
      }
      joystickLineLength = 0;
      discardJoystickLine = false;
    } else if (c == '\0') {
      discardJoystickLine = true;
    } else if (!discardJoystickLine) {
      if (joystickLineLength < sizeof(joystickLine) - 1) {
        joystickLine[joystickLineLength++] = c;
      } else {
        discardJoystickLine = true;
      }
    }
  }
}

void handleDatos() {
  String json = "{";
  json += "\"fuente\":\"";
  json += controlPorUART ? "uart" : "web";
  json += "\",";
  json += "\"uart_muestra\":[";
  for (size_t i = 0; i < uartMuestraLength; ++i) {
    if (i > 0) json += ",";
    const size_t start = (uartMuestraNext + sizeof(uartMuestra) - uartMuestraLength) % sizeof(uartMuestra);
    json += String(uartMuestra[(start + i) % sizeof(uartMuestra)]);
  }
  json += "],";
  json += "\"uart_bytes\":" + String(uartBytesRecibidos) + ",";
  json += "\"uart_validas\":" + String(uartTramasValidas) + ",";
  json += "\"uart_invalidas\":" + String(uartTramasInvalidas) + ",";
  json += "\"uart_x\":" + String(uartRawX) + ",";
  json += "\"uart_y\":" + String(uartRawY) + ",";
  json += "\"uart_edad_ms\":";
  json += uartTramasValidas > 0 ? String(millis() - ultimoUARTValido) : String(-1);
  json += ",";
  json += "\"pitch\":" + String(mpu6050.getAngleY()) + ",";
  json += "\"roll\":" + String(mpu6050.getAngleX()) + ",";
  json += "\"mz\":" + String(raw_mz) + ",";
  json += "\"jx\":" + String(j_x_val) + ",";
  json += "\"jy\":" + String(j_y_val) + ",";
  json += "\"acel\":" + String(aceleracionPct) + ",";
  json += "\"dir\":\"" + String(direccionLetra) + "\",";
  json += "\"m_izq\":" + String(pulsoMI) + ",";
  json += "\"m_der\":" + String(pulsoMD);
  json += "}";

  server.send(200, "application/json", json);
}

// === LECTURA DIRECTA DEL QMC5883L CON WIRE (Bus Unificado) ===
void leerMagnetometro() {
  Wire.beginTransmission(QMC_ADDR);
  Wire.write(0x00); // Registro inicial de datos
  Wire.endTransmission();

  Wire.requestFrom((uint16_t)QMC_ADDR, (uint8_t)6);
  if (Wire.available() == 6) {
    raw_mx = (int16_t)(Wire.read() | (Wire.read() << 8));
    raw_my = (int16_t)(Wire.read() | (Wire.read() << 8));
    raw_mz = (int16_t)(Wire.read() | (Wire.read() << 8));
  }
}

void setup() {
  Serial.begin(115200);

  // 1. Inicialización de Servos / Motores
  RMOT.attach(RMOT_PIN, 1000, 2000);
  LMOT.attach(LMOT_PIN, 1000, 2000);
  RMOT.writeMicroseconds(1500);
  LMOT.writeMicroseconds(1500);

  // 2. Bus I2C UNIFICADO para MPU-6050 y GY-271 (QMC5883L)
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(100000);
  
  // Iniciar MPU6050
  mpu6050.begin();
  mpu6050.calcGyroOffsets(true);

  // Inicialización de registros del QMC5883L en el bus principal
  Wire.beginTransmission(QMC_ADDR);
  Wire.write(0x0B); 
  Wire.write(0x01);
  Wire.endTransmission();

  Wire.beginTransmission(QMC_ADDR);
  Wire.write(0x09); 
  Wire.write(0x1D);
  Wire.endTransmission();

  // 3. Iniciar Punto de Acceso Wi-Fi
  WiFi.softAP(ssid, password);
  Serial.print("Punto de Acceso iniciado. IP: ");
  Serial.println(WiFi.softAPIP());

  // 4. Configurar Servidor Web
  server.on("/", handleRoot);
  server.on("/datos", handleDatos);
  server.on("/control", HTTP_POST, handleControl);
  server.on("/joystick", HTTP_GET, handleJoystick); // Nueva ruta para el mando virtual
  server.begin();

  // Iniciar despues de calibrar sensores para no acumular ordenes antiguas.
  Serial2.begin(115200, SERIAL_8N1, JOYSTICK_UART_RX_PIN, JOYSTICK_UART_TX_PIN);
}

void loop() {
  leerJoystickUART();

  // Atender peticiones HTTP
  server.handleClient();

  // Actualización periódica cada 20 ms (~50 Hz para control y sensores)
  if (millis() - ultimoMuestreo >= 20) {
    ultimoMuestreo = millis();

    // Actualizar Sensores
    mpu6050.update();
    leerMagnetometro();

    // FAILSAFE: sin datos del mando seleccionado por >500ms, volver a cero
    if (millis() - ultimaLecturaJoystick > 500) {
      j_x_val = 0;
      j_y_val = 0;
    }

    // X/Y llegan del joystick web original o de la conversion UART 
    // X va de -250 a 250 y Y va de -500 a 500
    int pulsoAceleracion = j_y_val; 
    int pulsoGiro        = j_x_val;

    // Pulsos con protección constrain
    pulsoMD = constrain(1500 + pulsoAceleracion + pulsoGiro, 1000, 2000);
    pulsoMI = constrain(1500 + pulsoAceleracion - pulsoGiro, 1000, 2000);

    // Escribir a los ESCs
    RMOT.writeMicroseconds(pulsoMD);
    LMOT.writeMicroseconds(pulsoMI);

    // Calcular datos visuales para la web
    aceleracionPct = map(pulsoAceleracion, -500, 500, -100, 100);

    if (pulsoGiro < 0) {
      direccionLetra = 'I'; // Izquierda
    } else if (pulsoGiro == 0) {
      direccionLetra = 'R'; // Recto (Reposo)
    } else {
      direccionLetra = 'D'; // Derecha
    }
  }
}