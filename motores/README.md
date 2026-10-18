# ESP32 de motores

Codigo actual: [`motor_uart/motor_uart.ino`](motor_uart/motor_uart.ino). Es una copia exacta del sketch usado en la ESP32 de motores, con recepcion UART en GPIO15 y selector de mando Web / UART. Conserva las librerias, los sensores, la calibracion y la mezcla de motores del codigo original.

## Pines

| Funcion | GPIO de motores |
| --- | --- |
| Motor derecho (RMOT) | 13 |
| Motor izquierdo (LMOT) | 14 |
| RX UART2 desde la receptora LoRa | 15 |
| TX UART2 (no hace falta conectarlo) | 17 |
| SDA: MPU6050 y QMC5883L | 25 |
| SCL: MPU6050 y QMC5883L | 26 |

Conectar **GPIO17 (TX) de la ESP32 receptora LoRa → GPIO15 (RX) de la ESP32 de motores**, mas **GND comun**. UART a **115200 baudios, 8N1**, con niveles de 3,3 V. La entrada espera texto `X,Y` terminado en salto de linea (`\n`), por ejemplo `2048,2048\n`.

Los ejes van de 0 a 4095, con centro en 2048. X se convierte a -250..250 e Y a 500..-500 (Y bajo = avance). Los pulsos de los ESC se limitan a 1000–2000 us, con neutro en 1500 us. Sin comandos validos de la fuente seleccionada durante 500 ms, vuelve a neutro.

GPIO15 tambien es un pin de configuracion de arranque del ESP32 clasico. Un nivel bajo durante reset puede silenciar los mensajes de la ROM; la UART2 se configura en ese pin al finalizar setup.

## Compilar y cargar con Arduino IDE

1. Abrir `motor_uart/motor_uart.ino`, conservando su carpeta del mismo nombre.
2. Seleccionar **ESP32 Dev Module** y el puerto USB real de la ESP de motores.
3. Seleccionar velocidad de carga **115200** y cargar el sketch.

Bibliotecas y versiones usadas para compilar la version actual:

- Paquete **esp32 de Espressif: 3.3.12** (incluye WiFi, WebServer y Wire).
- **MPU6050_tockn: 1.5.2**.
- **ESP32Servo: 3.2.1**.

No se sustituyeron las librerias del sketch original. `sketch.yaml` fija la placa y velocidad para Arduino CLI; el puerto se elige en cada computadora.

Desde la raiz del repositorio, con Arduino CLI disponible:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32:UploadSpeed=115200 --upload --port PUERTO_USB motores/motor_uart
```

Reemplazar `PUERTO_USB` por el puerto de la ESP de motores.

## Usar el mando

Al arrancar crea la red **ESP32_Dron_Control**, clave **password123**. Abrir **http://192.168.4.1/**.

El selector **Mando**, debajo de Control de Vuelo, permite elegir **Joystick de esta pagina** o **UART / LoRa**. El arranque siempre vuelve a Web; para manejar desde el emisor ASV-San-Roque, seleccionar **UART / LoRa** en la pagina de motores. Cambiar de fuente lleva el control a neutro hasta recibir una orden nueva.

La pagina muestra los ejes, pulsos de motores y sensores. El diagnostico UART muestra bytes, tramas validas/invalidas y los ultimos 64 bytes en texto y hexadecimal, incluso en modo Web sin aplicar esas ordenes.

- **Sin bytes UART en RX15:** comprobar alimentacion del receptor, TX17 → RX15 y GND comun.
- **Bytes sin tramas X,Y validas:** revisar formato, velocidad y muestra del texto recibido.
- **UART valido: llega neutro (2048,2048):** el enlace UART funciona; el control puede estar centrado, desarmado o sin paquetes LoRa recientes.

La ESP receptora debe llevar la version UART de [`receptor/`](../receptor/); la version anterior con salida I2C no transmite X/Y por GPIO17.
