# Autonomous Surface Vehicle (ASV) — Embedded Control and Communications

Academic research project involving an autonomous surface vehicle (ASV), with a distributed ESP32-based control system and a long-range radio link. The implementation documented here supports local remote control; autonomous navigation and live return telemetry are not demonstrated by this repository.

## System architecture

```mermaid
flowchart LR
    A[Web control interface] -->|Wi-Fi| B[ESP32 transmitter]
    B -->|LoRa 433 MHz| C[ESP32 receiver]
    C -->|UART| D[ESP32 motor controller]
    D --> E[Motors]
    F[Sensors] --> D
```

## Engineering focus

- Integration of microcontrollers, radio modules, sensors and motor-control hardware.
- ESP32, SX1278 LoRa, SPI and UART communications.
- Embedded firmware and a local web-based control interface.
- PlatformIO and Arduino IDE development workflows.

## Repository structure

| Module | Function |
| --- | --- |
| [Transmitter](emisor/) | Local web interface and LoRa transmission |
| [Receiver](receptor/) | LoRa reception and UART output |
| [Motor controller](motores/) | Motor control and sensor integration |

## Technical documentation (Spanish)

Sistema de control local: **página web → WiFi → ESP32 emisora → LoRa 433 MHz → ESP32 receptora → UART → ESP32 de motores**.

- [`emisor/`](emisor/): servidor web local, página de control y transmisión LoRa.
- [`receptor/`](receptor/): recepción LoRa y salida del joystick X/Y por UART2. No tiene salida I²C.
- [`motores/`](motores/): control de motores y sensores, con joystick web y entrada UART en GPIO15.

Emisor y receptor son proyectos independientes de PlatformIO para ESP32 Dev Module (`esp32dev`) y sus sketches también se pueden abrir con Arduino IDE. La carpeta de motores incluye el sketch de Arduino IDE con sus instrucciones y versiones de librerías. El emisor requiere además cargar los archivos web en LittleFS.

## Pines LoRa en ambas placas

| Señal | GPIO |
| --- | --- |
| SCK | 18 |
| MISO | 19 |
| MOSI | 23 |
| CS | 5 |
| RST | 14 |
| DIO0 | 26 |

Radio SX1278: 433 MHz, sync word `0x12`, SF7, ancho de banda 125 kHz y CRC. Ambas placas usan el protocolo ASV1. Ver instrucciones de compilación y carga en cada carpeta.

La página incluye geometría de Lago San Roque de OpenStreetMap contributors y conserva la atribución en el mapa. La telemetría real del barco todavía no se devuelve a la página.

## Enlace UART hacia motores

GPIO17 (TX) de la receptora LoRa → GPIO15 (RX) de motores, con GND comun. Texto `X,Y\n`, 115200 baudios, 8N1. Motores: derecho GPIO13 e izquierdo GPIO14. Seleccionar **UART / LoRa** en la pagina de motores para aplicar las ordenes recibidas.
