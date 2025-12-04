#include <WiFi.h>
#include <WebServer.h>
#include <SPIFFS.h>
#include <PubSubClient.h>   // <<< MQTT

// =====================================================================
// WiFi
// =====================================================================
const char* ssid     = "uaifai-tiradentes";
const char* password = "bemvindoaocesar";

// =====================================================================
// MQTT CONFIG
// =====================================================================
const char* mqtt_server = "192.168.1.100";   // <<< COLOQUE O IP DO BROKER
const int   mqtt_port   = 1883;              // porta padrão MQTT

const char* mqtt_user = "";                  // deixe vazio se não usar auth
const char* mqtt_pass = "";

WiFiClient espClient;
PubSubClient mqtt(espClient);

void mqttReconnect() {
  while (!mqtt.connected()) {
    Serial.print("Conectando ao MQTT... ");
    if (mqtt.connect("ESP32_Sensor", mqtt_user, mqtt_pass)) {
      Serial.println("Conectado!");
    } else {
      Serial.print("Falha. rc=");
      Serial.print(mqtt.state());
      Serial.println(" tentando em 2s...");
      delay(2000);
    }
  }
}

// =====================================================================
// Servidor HTTP
// =====================================================================
WebServer server(80);

// =====================================================================
// Sensores
// =====================================================================
const int PIN_MH = 27;
bool mhState = false;
bool mhLastState = false;
unsigned long lastMHDetection = 0;
const unsigned long mhCooldown = 3000;

const int PIN_PIR = 23;
bool pirState = false;
bool pirLastState = false;
unsigned long lastPIRDetection = 0;
const unsigned long pirCooldown = 3000;

const unsigned long pirBruscoMinHighTime = 200;
unsigned long pirHighStart = 0;
bool pirHighConfirmado = false;

const int PIN_LDR = 34;
int luminosidade = 0;

const int PIN_BUZZER = 15;

// =====================================================================
// Dashboard
// =====================================================================
int totalDeteccoes = 0;
int atividadesHoje = 0;
int totalMH = 0;
int totalPIR = 0;
int statusBateria = 87;

int detecPorDia[7]   = {0,0,0,0,0,0,0};
int detecPorTipo[3]  = {0,0,0};
const char* horarioPico = "18h-20h";

// =====================================================================
// Funções
// =====================================================================
void tocarBuzzer(int duracaoMs) {
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, HIGH);
  delay(duracaoMs);
  digitalWrite(PIN_BUZZER, LOW);
}

void registraDeteccao(const char* origem) {
  totalDeteccoes++;
  atividadesHoje++;
  detecPorDia[0]++;

  if (strcmp(origem, "MH") == 0) detecPorTipo[0]++;
  else if (strcmp(origem, "PIR") == 0) detecPorTipo[1]++;

  Serial.print("Detecção [");
  Serial.print(origem);
  Serial.print("] — Total: ");
  Serial.println(totalDeteccoes);

  tocarBuzzer(100);

  // ===================== MQTT SEND =====================
  String topic = String("esp32/sensores/") + origem;
  mqtt.publish(topic.c_str(), "1");
}

// MH ====================================================
void lerMH() {
  int raw = digitalRead(PIN_MH);
  mhState = (raw == HIGH);

  if (!mhLastState && mhState) {
    unsigned long now = millis();
    if (now - lastMHDetection > mhCooldown) {
      totalMH++;
      registraDeteccao("MH");
      lastMHDetection = now;
    }
  }
  mhLastState = mhState;
}

// PIR ===================================================
void lerPIR() {
  int raw = digitalRead(PIN_PIR);
  unsigned long now = millis();

  if (raw == HIGH) {
    if (pirHighStart == 0) pirHighStart = now;

    if (!pirHighConfirmado) {
      unsigned long tempoHigh = now - pirHighStart;

      if (tempoHigh >= pirBruscoMinHighTime) {
        if (now - lastPIRDetection > pirCooldown) {
          totalPIR++;
          registraDeteccao("PIR");
          lastPIRDetection = now;
        }

        pirHighConfirmado = true;
        pirState = true;
      }
    }
  } else {
    pirHighStart = 0;
    pirHighConfirmado = false;
    pirState = false;
  }

  pirLastState = pirState;
}

// LDR ===================================================
void lerLDR() {
  luminosidade = analogRead(PIN_LDR);

  // envia luminosidade continuamente (1x por loop)
  char buffer[16];
  sprintf(buffer, "%d", luminosidade);
  mqtt.publish("esp32/sensores/ldr", buffer);
}

// =====================================================================
// Dashboard JSON
// =====================================================================
void handleDashboardDados() {
  String json = "{";

  json += "\"totalDeteccoes\":" + String(totalDeteccoes) + ",";
  json += "\"atividadesHoje\":" + String(atividadesHoje) + ",";
  json += "\"statusBateria\":" + String(statusBateria) + ",";
  json += "\"totalMH\":" + String(totalMH) + ",";
  json += "\"totalPIR\":" + String(totalPIR) + ",";
  json += "\"luminosidade\":" + String(luminosidade) + ",";

  json += "\"detecPorDia\":[";
  for (int i = 0; i < 7; i++) {
    if (i > 0) json += ",";
    json += String(detecPorDia[i]);
  }
  json += "],";

  json += "\"detecPorTipo\":[";
  for (int i = 0; i < 3; i++) {
    if (i > 0) json += ",";
    json += String(detecPorTipo[i]);
  }
  json += "],";

  json += "\"horarioPico\":\"" + String(horarioPico) + "\"";

  json += "}";

  server.send(200, "application/json", json);
}

// =====================================================================
// HTML
// =====================================================================
void handleDashboardPage() {
  File file = SPIFFS.open("/dashboard.html", "r");
  if (!file) {
    server.send(500, "text/plain", "Erro ao carregar dashboard.html");
    return;
  }

  server.streamFile(file, "text/html");
  file.close();
}

// =====================================================================
// SETUP
// =====================================================================
void setup() {
  Serial.begin(115200);

  pinMode(PIN_MH, INPUT);
  pinMode(PIN_PIR, INPUT);

  if (!SPIFFS.begin(true)) {
    Serial.println("Erro ao iniciar SPIFFS");
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  Serial.print("Conectando ao WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
  }

  Serial.println("\nWiFi conectado");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());

  mqtt.setServer(mqtt_server, mqtt_port);

  server.on("/dashboard", handleDashboardPage);
  server.on("/dados", handleDashboardDados);

  server.begin();
  Serial.println("Servidor HTTP iniciado");
}

// =====================================================================
// LOOP
// =====================================================================
void loop() {
  if (!mqtt.connected()) mqttReconnect();
  mqtt.loop();

  server.handleClient();

  lerMH();
  lerPIR();
  lerLDR();
}
