#include <WiFi.h>
#include <WebServer.h>
#include <SPIFFS.h>   // <<< importante

const char* ssid     = "uaifai-tiradentes";
const char* password = "bemvindoaocesar";

WebServer server(80);

// ===================== CONFIGURAÇÃO DOS SENSORES ======================

// MH Sensor Series (movimento 1)
const int PIN_MH = 27;
bool mhState = false;
bool mhLastState = false;
unsigned long lastMHDetection = 0;
const unsigned long mhCooldown = 3000;  

// PIR tradicional (movimento 2)
const int PIN_PIR = 23;
bool pirState = false;       // estado lógico "detecção confirmada"
bool pirLastState = false;   // não está mais sendo usado para o disparo brusco em si
unsigned long lastPIRDetection = 0;
const unsigned long pirCooldown = 3000;

// Parâmetros para "movimento brusco" no PIR
const unsigned long pirBruscoMinHighTime = 200; // em ms: tempo mínimo em HIGH p/ considerar movimento brusco
unsigned long pirHighStart = 0;                 // quando o sinal HIGH começou
bool pirHighConfirmado = false;                 // se já confirmamos esse pulso HIGH como detecção

// Sensor de luminosidade (LDR)
const int PIN_LDR = 34;      // somente analógico
int luminosidade = 0;        // valor em 0–4095 (ADC)

// Buzzer
const int PIN_BUZZER = 15; // Defina o pino do buzzer

// ===================== DADOS DO DASHBOARD ======================

int totalDeteccoes = 0;
int atividadesHoje = 0;
int totalMH = 0;             // detecções do sensor MH
int totalPIR = 0;            // detecções do PIR
int statusBateria = 87;

int detecPorDia[7]   = {0, 0, 0, 0, 0, 0, 0};
int detecPorTipo[3]  = {0, 0, 0};
const char* horarioPico = "18h-20h";


// ===================== REGISTRO DE DETECÇÃO ======================

void registraDeteccao(const char* origem) {
  totalDeteccoes++;
  atividadesHoje++;
  detecPorDia[0]++;

  // Aqui você pode diferenciar o tipo se quiser
  if (strcmp(origem, "MH") == 0) {
    detecPorTipo[0]++;  // por exemplo, índice 0 para MH
  } else if (strcmp(origem, "PIR") == 0) {
    detecPorTipo[1]++;  // índice 1 para PIR
  }

  Serial.print("Detecção [");
  Serial.print(origem);
  Serial.print("] — Total: ");
  Serial.println(totalDeteccoes);
  tocarBuzzer(100); // toca o buzzer por 100 ms
}

// ===================== TOCAR BUZZER ======================

void tocarBuzzer(int duracaoMs) {
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, HIGH);
  delay(duracaoMs);
  digitalWrite(PIN_BUZZER, LOW);
}



// ===================== LEITURA DO SENSOR MH ======================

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


// ===================== LEITURA DO SENSOR PIR (APENAS MOVIMENTO BRUSCO) ======================

void lerPIR() {
  int raw = digitalRead(PIN_PIR);
  unsigned long now = millis();

  if (raw == HIGH) {
    // Se acabou de ficar HIGH, marca o início
    if (pirHighStart == 0) {
      pirHighStart = now;
    }

    // Se ainda não confirmamos esse HIGH como detecção
    if (!pirHighConfirmado) {
      unsigned long tempoHigh = now - pirHighStart;

      // "Movimento brusco": o sinal ficou HIGH por pelo menos pirBruscoMinHighTime
      if (tempoHigh >= pirBruscoMinHighTime) {
        // Respeita o cooldown entre detecções
        if (now - lastPIRDetection > pirCooldown) {
          totalPIR++;
          registraDeteccao("PIR");
          lastPIRDetection = now;
        }

        pirHighConfirmado = true;  // já contamos esse pulso
        pirState = true;
      }
    }
  } else {
    // Sinal LOW: reseta estado para próxima possível detecção
    pirHighStart = 0;
    pirHighConfirmado = false;
    pirState = false;
  }

  pirLastState = pirState;
}


// ===================== LEITURA DO SENSOR DE LUMINOSIDADE (LDR) ======================

void lerLDR() {
  luminosidade = analogRead(PIN_LDR); // 0 a 4095
  // você pode normalizar ou converter para lux depois
}


// ===================== DASHBOARD JSON (rota /dados) ======================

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


// ===================== DASHBOARD HTML (rota /dashboard) ======================

void handleDashboardPage() {
  // tenta abrir /dashboard.html dentro do SPIFFS
  File file = SPIFFS.open("/dashboard.html", "r");
  if (!file) {
    Serial.println("Falha ao abrir /dashboard.html");
    server.send(500, "text/plain", "Erro ao carregar dashboard.html");
    return;
  }

  // envia o arquivo como resposta HTTP
  server.streamFile(file, "text/html");
  file.close();
}


// ===================== SETUP ======================

void setup() {
  Serial.begin(115200);

  pinMode(PIN_MH, INPUT);  // se precisar, mude para INPUT_PULLUP
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_LDR, INPUT); // analógico

  // Inicia SPIFFS
  if (!SPIFFS.begin(true)) {
    Serial.println("Falha ao montar SPIFFS");
  } else {
    Serial.println("SPIFFS montado com sucesso");
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  Serial.printf("Conectando ao WiFi %s", ssid);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nConectado!");
  Serial.print("IP da ESP32: ");
  Serial.println(WiFi.localIP());

  // Rotas
  server.on("/dashboard", handleDashboardPage);  // HTML
  server.on("/dados", handleDashboardDados);     // JSON

  server.begin();
  Serial.println("Servidor HTTP iniciado");
}


// ===================== LOOP ======================

void loop() {
  server.handleClient();

  lerMH();
  lerPIR();
  lerLDR();
}
