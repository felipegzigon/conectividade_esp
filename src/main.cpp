#include <Arduino.h>
#include <ConectividadeESP32.h>
#include <ArduinoJson.h>
#include <time.h>

// --- Portal ---
#define NOME_PORTAL "Portal_Felipe"         // Nome da rede para configurar o WiFi
#define SENHA_PORTAL nullptr                // Ponteiro vazio sem senha
const uint8_t QNT_FALHAS_ABRIR_PORTAL = 3;  // Quantidade de tentativas de conexão para abrir o portal automaticamente
const uint32_t TEMPO_PORTAL_SEG = 120;      // Portal aberto pelo botão fecha após 2 min

void iniciarConexao();
void aoSalvarPortal(const String& ssid);
void aoConectarWiFi();
void aoDesconectarWiFi();
void verificarBotao();
void aoConectarMQTT();
void aoDesconectarMQTT();
void enviarTelemetria();
void aoReceberMensagemMQTT(const char* topico, const String& mensagem);
void confirmarRecebimentoMensagem(const char* id, bool ok, const String& texto);
time_t tempoAgora_posix();

// --- Broker MQTT ---
#define BROKER "test.mosquitto.org"
#define PORTA_BROKER 1883
#define CLIENT_ID "esp32-felipe-15325"
#define BASE_TOPICO "senai134/felipegz"
const uint32_t INTERVALO_ENVIO_MS = 5000LU;

// --- Relógio ---
#define FUSO_HORARIO "<-03>3"
#define SERVIDOR_NTP_1 "pool.ntp.org"
#define SERVIDOR_NTP_2 "time.google"
const time_t TS_MINIMO = 1767225600LL; //* 1.767.225.600 -> 01/01/2026 00:00

// --- Tópicos Globais (a biblioteca só guarda o endereço) ---
const char* TOPICO_PUB[] = 
{
  BASE_TOPICO "/telemetria", //* indice 0 -> envia os dados
  BASE_TOPICO "/resposta"   //* indice 1 -> confirma o comando
};

const char* TOPICO_SUB[] = 
{
  BASE_TOPICO "/comando"    //* Indice 0 -> recebe o comando 
};

//* Informa a biblioteca sobre onde estão os tópicos e suas quantidades
ConfigTopicos topicos = { TOPICO_PUB, 2, TOPICO_SUB, 1 };

// --- Hardware ---
const int PINO_BOOT = 0;
const uint32_t TEMPO_BOTAO_ABRIR_PORTAL_MS = 3000; // QUando o botão for apertado por 3s abre o portal

void setup() 
{
  Serial.begin(115200);
  pinMode(PINO_BOOT, INPUT_PULLUP);
  iniciarConexao();

}

void loop() 
{
  conectividade.update();
  verificarBotao();

  static uint32_t ultimoEnvio_ms = 0;
  if(millis() - ultimoEnvio_ms > INTERVALO_ENVIO_MS)
  {
    ultimoEnvio_ms = millis();
    enviarTelemetria();
  }
}

void iniciarConexao()
{
  // Diz para a biblioteca quando abrir o portal sozinha e com que nome e senha
  // Conectividade.definirPortalAutomatico(ativo, nome, senha, falhas)
  // ativo -> Liga ou desliga a abertura automática por falhas (Obrigatório)
  // nome -> Nome da rede do portal
  // senha -> Senha do portal. Use nullptr para rede aberta
  // falhas -> Quantas tentativas seguidas sem sucesso antes de abrir o portal
  conectividade.definirPortalAutomatico(true, NOME_PORTAL, SENHA_PORTAL, QNT_FALHAS_ABRIR_PORTAL);

  // Registra a função que a biblioteca chama quando alguém clica em "Salvar e conectar" na página do portal
  conectividade.registrarCallbackPortalSalvo(aoSalvarPortal);

  // Registra a função chamada toda vez que o WiFi conecta
  conectividade.registrarCallbackWiFiConectado(aoConectarWiFi);

  // Registra a função chamada quando a conexão que existia cai
  conectividade.registrarCallbackWiFiDesconectado(aoDesconectarWiFi);

  // Registra a função chamada quando o MQTT é conectado
  conectividade.registrarCallbackMQTTConectado(aoConectarMQTT);

  // Registra a função chamada quando o MQTT é desconectado
  conectividade.registrarCallbackMQTTDesconectado(aoDesconectarMQTT);

  conectividade.configurarStatus(BASE_TOPICO "/status");

  conectividade.registrarCallbackMensagem(aoReceberMensagemMQTT);

  // Função que dá a partida na conexão. Ela só liga o WiFi e precisa do parâmetro qual rede usar
  conectividade.beginSimples(WIFI_SALVO, {BROKER, PORTA_BROKER, CLIENT_ID, "", ""}, topicos);
                                                                    //!USUARIO, SENHA
}

void aoSalvarPortal(const String& ssid)
{
  Serial.printf("Rede selecionada: %s\n\r", ssid.c_str());
}

void aoConectarWiFi()
{
  Serial.printf("Conectado a %s - IP %s\n\r", conectividade.ssidAtual().c_str(), WiFi.localIP().toString().c_str());
  configTzTime(FUSO_HORARIO, SERVIDOR_NTP_1, SERVIDOR_NTP_2);
}

void aoDesconectarWiFi()
{
  Serial.printf("WiFi desconectado - Tentando reconectador...");
}

void aoConectarMQTT()
{
  Serial.printf("Conectado ao broker %s:%d como %s", BROKER, PORTA_BROKER, CLIENT_ID);
}

void aoDesconectarMQTT()
{
  Serial.println("Broker desconectado - as mensagens vão ser salvas em fila");
}

void enviarTelemetria()
{
  static uint16_t sequencia = 0;
  JsonDocument doc;
  doc["dispositivo"] = CLIENT_ID;
  doc["seq"] = sequencia++;
  doc["temp"] = 35.4;
  doc["rssi"] = WiFi.RSSI(); //* Sinal da rede WiFi do ESP32
  doc["timestamp"] = (uint32_t)tempoAgora_posix();

  String json;
  serializeJson(doc, json);

  bool enviou = conectividade.publicar(0, json); //* publica no tópico do indice 0
  Serial.printf("Telemetria %s: %s\n", enviou ? "enviada" : "na fila", json.c_str());
}

void aoReceberMensagemMQTT(const char* topico, const String& mensagem)
{
  Serial.printf("Recebido em %s: %s\n\r", topico, mensagem.c_str());
}

time_t tempoAgora_posix()
{
  time_t agora = time(nullptr);

  //* Guarda: Não retorna hora que for menor que o minimo
  if(agora < TS_MINIMO) return 0;

  return agora;
}

void verificarBotao()
{
  static uint32_t tempoInicioAperto_ms = 0;
  bool estadoBotaoBoot = digitalRead(PINO_BOOT);

  //* Guarda 1: botão solto zera a contagem e sai
  if(estadoBotaoBoot == HIGH)
  {
    tempoInicioAperto_ms = 0;
    return;
  }

  if(tempoInicioAperto_ms == 0) tempoInicioAperto_ms = millis();

  uint32_t duracaoAperto = millis() - tempoInicioAperto_ms;
  //* Guarda 2: ainda não deu o tempo necessário para executar a ação  
  if(duracaoAperto < TEMPO_BOTAO_ABRIR_PORTAL_MS) return;

  //* Guarda 3: portal já está aberto
  if(conectividade.portalAtivo()) return;

  conectividade.iniciarPortalConfiguracao(NOME_PORTAL, SENHA_PORTAL, TEMPO_PORTAL_SEG);

}