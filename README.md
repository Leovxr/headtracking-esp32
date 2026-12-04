# Headtracking inalámbrico Pan-Tilt con ESP32

Sistema que captura la orientación de la cabeza del usuario y la replica en tiempo real sobre una plataforma pan-tilt con cámara. Proyecto final de la asignatura **Sistemas Embebidos (EIE507-1)**, Pontificia Universidad Católica de Valparaíso, primer semestre 2026.

**Autores:** Leonardo Vásquez Retamal y Anibal Silva Alegria

**Video del sistema funcionando:** https://youtube.com/shorts/MdnI9Q8ImPg?feature=share

![Montaje del transmisor en protoboard](docs/fotos/IMG_20260629_154309390.jpg)

## Funcionamiento

El sistema tiene dos módulos que se comunican por **ESP-NOW**, sin cables entre el usuario y el mecanismo:

- **Transmisor (ESP32 DevKit + MPU6050):** estima dos ángulos de la cabeza.
  - **Pitch** (inclinación vertical): filtro complementario entre acelerómetro y giroscopio (eje X), limitado a ±45°.
  - **Yaw** (giro horizontal): integración del giroscopio (eje Z), limitado a ±90°, con corrección de deriva (calibración del offset en reposo, sin integrar cuando la cabeza está quieta y recentrado suave hacia 0).
  - Botón de recentrado/calibración y tres LEDs de estado.
- **Receptor (ESP32-CAM):** recibe los ángulos y los convierte en señales PWM para dos servomotores, con suavizado del movimiento.
- **Video:** la ESP32-CAM transmite la imagen de la cámara por WiFi a un celular o computador. Es un programa independiente del control de movimiento.

Al principio se probó un magnetómetro (QMC5883L) para el yaw. Se descartó por problemas de alineación con el MPU6050 y por su sensibilidad a las distorsiones magnéticas del entorno. El detalle está en el informe (`docs/`).

## Hardware y pines

| Nodo | Pin | Función |
|---|---|---|
| Transmisor (DevKit) | SDA / SCL | MPU6050 por I2C |
| Transmisor (DevKit) | GPIO23 | Botón de recentrado (entre el pin y GND, pull-up interno) |
| Transmisor (DevKit) | GPIO25 | LED verde: estado del sistema |
| Transmisor (DevKit) | GPIO26 | LED amarillo: calibración |
| Transmisor (DevKit) | GPIO27 | LED rojo: enlace ESP-NOW perdido |
| Receptor (ESP32-CAM) | GPIO14 | Servo tilt (pitch) |
| Receptor (ESP32-CAM) | GPIO13 | Servo pan (yaw) |

Cada LED lleva una resistencia de 220–330 Ω en serie.

## Estructura del repositorio

```
transmisor_esp32_devkit/      Código final del transmisor (PlatformIO)
receptor_esp32_cam/           Código final del receptor (PlatformIO)
camara_video/                 Servidor de video de la ESP32-CAM (Arduino IDE)
historial (proceso codigos)/  Versiones intermedias, en orden, de cada módulo
docs/                         Informe, fotos, direcciones MAC y pinouts de referencia
```

La carpeta `historial (proceso codigos)/` guarda el proceso de desarrollo: obtener la dirección MAC, probar la conexión ESP-NOW, leer el sensor por I2C, las primeras versiones que funcionaban a medias y las versiones exitosas 1.0 y 2.0. La versión final del transmisor es la 2.0 más el botón y los LEDs de estado.

## Cómo compilar y cargar

**Transmisor y receptor** (VS Code + extensión PlatformIO):

1. Abrir la carpeta `transmisor_esp32_devkit/` o `receptor_esp32_cam/` como proyecto de PlatformIO.
2. PlatformIO descarga las librerías indicadas en `platformio.ini`.
3. Compilar y cargar. El monitor serie funciona a 115200 baudios.

**Dirección MAC:** el transmisor envía los datos a la MAC de la ESP32-CAM, definida en `macReceptora` dentro de `transmisor_esp32_devkit/src/main.cpp`. Si se usa otra placa, hay que obtener su MAC (ver `historial (proceso codigos)/receptor/1 obtencion direccion MAC.cpp`) y reemplazarla. Las direcciones usadas en el proyecto están en `docs/`.

**Servidor de video** (Arduino IDE):

1. Abrir `camara_video/EP32CAM_SERVER/EP32CAM_SERVER.ino` y seleccionar la placa *AI Thinker ESP32-CAM*.
2. Cambiar la clave de la red WiFi (`password`) por una propia, de al menos 8 caracteres.
3. Cargar el programa y conectarse a la red `ESP32-CAM`. El monitor serie muestra la dirección para ver el video en el navegador.

La ESP32-CAM no trae USB. Para cargarla se usa un convertidor USB-TTL (FT232); su pinout está en `docs/pinout/`.

## Notas

- Las imágenes de `docs/pinout/` son material de referencia de sus respectivos fabricantes y autores; no son de autoría propia.
- El código se desarrolló con apoyo de herramientas de inteligencia artificial. El diseño del sistema, el armado del hardware, las pruebas y los ajustes de funcionamiento (calibración, signos de los ejes, rangos y corrección de deriva) fueron hechos por los autores.
