#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <ESP32Servo.h> // Asegúrate de tener esta en tu platformio.ini

// Definimos los servos
Servo servoX;
Servo servoY;

// Pines donde conectarás la señal (cable amarillo/naranja) de los servos
// GPIO 12 y 13 interfieren con la cámara - usar pins seguros
const int pinServoX = 2;   // GPIO2 (seguro)
const int pinServoY = 14;  // GPIO14 (seguro)

typedef struct struct_message {
    int anguloX; 
    int anguloY; 
} struct_message;

struct_message myData;

void OnDataRecv(const uint8_t * mac, const uint8_t *incomingData, int len) {
  memcpy(&myData, incomingData, sizeof(myData));
  
  // --- CORRECCIÓN DE EJES (INVERSIÓN) ---
  // Restamos 180 al valor original para que el motor gire hacia el lado contrario.
  // Si notas que solo un eje (ej. solo el cabeceo) está al revés, 
  // puedes quitar el "180 - " de la variable que no necesites invertir.
  int anguloX_Corregido = 90 - myData.anguloX;
  int anguloY_Corregido = 90 - myData.anguloY;
  
  // Movemos los servos usando los valores corregidos
  servoX.write(constrain(anguloX_Corregido, 0, 180));
  servoY.write(constrain(anguloY_Corregido, 0, 180));
  
  // Imprimimos para ver la diferencia en la pantalla
  Serial.print("Recibido -> X: "); Serial.print(myData.anguloX);
  Serial.print(" | Y: "); Serial.print(myData.anguloY);
  Serial.print("  ===>  Motores -> X: "); Serial.print(anguloX_Corregido);
  Serial.print(" | Y: "); Serial.println(anguloY_Corregido);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n╔═══════════════════════════════════╗");
  Serial.println("║  RECEPTOR SERVOS - ESP32-CAM     ║");
  Serial.println("╚═══════════════════════════════════╝\n");
  
  // *** PASO 1: ASIGNAR TIMERS PWM (OBLIGATORIO para ESP32Servo) ***
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  
  // *** PASO 2: CONFIGURAR FRECUENCIA PWM ***
  servoX.setPeriodHertz(50);
  servoY.setPeriodHertz(50);
  
  // *** PASO 3: ADJUNTAR SERVOS CON CALIBRACIÓN CORRECTA ***
  servoX.attach(pinServoX, 500, 2400);  // 500-2400 microsegundos (rango estándar)
  servoY.attach(pinServoY, 500, 2400);
  
  // *** PASO 4: INICIALIZAR A POSICIÓN CENTRAL ***
  servoX.write(90);
  servoY.write(90);
  delay(500);
  
  Serial.println("✓ ServoX inicializado en GPIO" + String(pinServoX));
  Serial.println("✓ ServoY inicializado en GPIO" + String(pinServoY));
  Serial.println("✓ Ambos servos en posición 90° (centro)\n");
  
  WiFi.mode(WIFI_MODE_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("✗ Error inicializando ESP-NOW");
    return;
  }
  
  Serial.println("✓ ESP-NOW inicializado");
  Serial.println("✓ Esperando datos...\n");
  
  esp_now_register_recv_cb(esp_now_recv_cb_t(OnDataRecv));
}

void loop() {
  // Todo sucede en la función OnDataRecv
}