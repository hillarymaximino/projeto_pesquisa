#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"

///
#define PINO_DHT 15
#define TIPO_DHT DHT22
DHT dht(PINO_DHT, TIPO_DHT);
#define PINO_LDR 34
#define PINO_SOLO 35
///

///
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.hivemq.com";
const char* topico_telemetria = "ifpb/rover/telemetria";
const char* topico_comando = "ifpb/rover/comando";

WiFiClient espClient;
PubSubClient client(espClient);
///

///
unsigned long ultimoEnvio = 0;
int limite_critico_solo = 40;
String status_missao = "IDLE";
///

///
void processaComandos(char* topic, byte* payload, unsigned int length)
  {String mensagem = "";
  
  for (int i = 0; i <length; i ++) {
    mensagem += (char)payload[i];
  }

  Serial.print("\n[COMANDO RECEBIDO]: ");
  Serial.println(mensagem);

  if (mensagem == "START_MISSION") {
    status_missao = "EM_MISSAO";
    Serial.println("Robô ativo! Iniciando varredura de campo...");
  }

  else if (mensagem == "STOP_MISSION") {
    status_missao = "IDLE";
    Serial.println("Operação abortada. Retornando ao estado de espera.");
  }

  else if (mensagem.startsWith("SET_LIMIT:")) {
    String valorStr = mensagem.substring(10);
    limite_critico_solo = valorStr.toInt();
    Serial.print("Novo limite de umidade configurado para: ");
    Serial.print(limite_critico_solo);
    Serial.println("%");
  }
}
///

///
void setup_wifi() {
  delay(10);
  Serial.print("\nA ligar à rede Wi-Fi: ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWi-Fi Conectado com sucesso!");
  Serial.print("Endereço IP do Robô: ");
  Serial.println(WiFi.localIP());
}

void reconnect() {
  while(!client.connected()) {
    Serial.print("Tentando conexão MQTT...");

    String clientId = "RoverIFPB-" + String(random(0,1000));

    if(client.connect(clientId.c_str())) {
      Serial.println("Conectado ao Broker!");

      client.subscribe(topico_comando);
    }

    else {
      Serial.print("Falhou. Código de erro: ");
      Serial.print(client.state());
      Serial.println(" Tentando novamente em 5 segundos...");
      delay(5000);
    }
  }
}
///

///
void setup() {
  Serial.begin(115200);
  dht.begin();

  pinMode(PINO_LDR, INPUT);
  pinMode(PINO_SOLO, INPUT);

  setup_wifi();
  client.setServer(mqtt_server, 1883);
  client.setCallback(processaComandos);
}

void loop() {
  if (!client.connected()) {
    reconnect();
  }

  client.loop();

  unsigned long agora = millis();
  if (agora - ultimoEnvio > 1000) {
    ultimoEnvio = agora;

    float umidade_ar = dht.readHumidity();
    float temperatura = dht.readTemperature();

    int leitura_luz_bruta = analogRead(PINO_LDR);
    
    float voltagem = leitura_luz_bruta * 3.3 / 4095.0;
    float resistencia = 10000 * voltagem / (3.3 - voltagem);
    int lux = 0;
    if (voltagem < 3.3) {
      lux = pow(50 * 1e3 * pow(10, 0.7) / resistencia, (1 / 0.7));
    }

    long soma_solo = 0;
    for (int i = 0; i < 10; i++) {
      soma_solo += analogRead(PINO_SOLO);
      delay(10); // Pequena pausa para estabilizar o ADC
    }
    int leitura_solo_bruta = soma_solo / 10; // Média das 10 leituras
    int porcentagem_solo = map(leitura_solo_bruta, 0, 4095, 0, 100);

    if(isnan(umidade_ar) || isnan(temperatura)) {
      Serial.println("Erro ao ler o sensor DHT22.");
      return;
    }

    String alerta_solo = "ESTAVEL";
    if(porcentagem_solo < limite_critico_solo) {
      alerta_solo = "CRITICO_SECO";
    }

    String payload = "{";
    payload += "\"temperatura\":" + String(temperatura) + ",";
    payload += "\"umidade_ar\":" + String(umidade_ar) + ",";
    payload += "\"luminosidade\":" + String(lux) + ",";
    payload += "\"umidade_solo\":" + String(porcentagem_solo) + ",";
    payload += "\"limite_configurado\":" + String(limite_critico_solo) + ",";
    payload += "\"status_missao\":\"" + status_missao + "\",";
    payload += "\"alerta_solo\":\"" + alerta_solo + "\"";
    payload += "}";

    Serial.print("Transmitindo para o Node-RED: ");
    Serial.println(payload);

    client.publish(topico_telemetria, payload.c_str());
  }
}
///



