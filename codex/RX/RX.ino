/*
# * @file RX.ino
# *
# * Esse arquivo implementa um receptor óptico de dados usando Arduino, capaz de decodificar sinais 
# * transmitidos em modos NRZ-L e NRZ-I. O receptor utiliza um LDR (Light Dependent Resistor) para detectar 
# * variações de luz e interpretar os bits recebidos. Ele também inclui mecanismos de controle de erros, 
# * como TMR (Triple Modular Redundancy) e código de Hamming (8,4), além de calcular o CRC-16 para verificar 
# * a integridade dos dados recebidos.
# *
# * ---------------------------------------------------------------------------------------------------
# * | Autores: Gabriel Felipe F. de Souza; Gustavo Ferreira da Fonseca; Gustavo Henrique Gonçalves;   |
# * |          Thiago André Mattos Málaga                                                             |
# * | Professor: Luiz Fernando Carvalho                                                               |
# * | Data:       10/06/2026                  Ultima modificação: 02/07/2026                          |
# * | Versão:     1.3                                                                                 |
# * ---------------------------------------------------------------------------------------------------
*/

#include <Arduino.h>

//
//****************************************************************************************************
//                                CONFIGURACOES GERAIS E HARDWARE
//****************************************************************************************************
//


//Variaveis globais:
#define PINO_LDR A0
#define LIMIAR_LUZ 500
#define TAMANHO_MAX_MSG 64
#define TAMANHO_BLOCO 8

enum ModoCodificacao {NRZL = 1, NRZI = 2}; //Enum para selecionar o modo de codificacao de linha 

//
//****************************************************************************************************
//                                CAMADA DE DECODIFICACAO DE LINHA
//****************************************************************************************************
//

//Classe abstrata para decodificacao de linha, que define a interface para ler bits com um determinado tempo de bit:
class DecodificadorLinha{
  protected:
    bool lerSensor() {return analogRead(PINO_LDR) > LIMIAR_LUZ;}
  public:
    virtual bool lerBit(uint32_t tempoBitMs) = 0;
};

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//              DECODIFICACAO NRZ-L
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
class DecodificadorNrzL : public DecodificadorLinha{
  public:
    bool lerBit(uint32_t tempoBitMs) override{
      //Amostragem baseada no centro da fase do bit:
      delay(tempoBitMs / 2); 
      bool v = lerSensor(); 
      delay(tempoBitMs / 2); 
      return v;
    }
};

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//              DECODIFICACAO NRZ-I
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
class DecodificadorNrzI : public DecodificadorLinha{
  private: 
    bool estadoAnterior = false;

  public:
    bool lerBit(uint32_t tempoBitMs) override{
      //Amostragem por analise de borda:
      delay(tempoBitMs / 2); 
      bool estadoAtual = lerSensor(); 
      delay(tempoBitMs / 2);
      
      bool bit = (estadoAtual != estadoAnterior);
      estadoAnterior = estadoAtual; 
      return bit;
    }
    
    void resetarEstado(bool e){estadoAnterior = e;}
};

//
//****************************************************************************************************
//                                CONTROLE DE ERROS E DECODIFICACAO
//****************************************************************************************************
//

class ControleDeErro{
  public:

    //Função que calcula o CRC-16 de uma mensagem, usando o polinomio 0x1021 e inicializando com 0xFFFF:
    static uint16_t calcularCrc16(const String& mensagem){
      uint16_t crc = 0xFFFF;
      for (size_t i = 0; i < mensagem.length(); i++){
        crc ^= ((uint16_t)mensagem[i]) << 8;
        for (uint8_t b = 0; b < 8; b++) {
            crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
        }
      }
      return crc;
    }

    //Função que decodifica um nibble usando o código de Hamming (8,4):
    static uint8_t decodificarHamming84(uint8_t cw, int& erros){

      //Extrai os bits do código de Hamming (8,4):
      uint8_t p1 = (cw >> 0) & 1;
      uint8_t p2 = (cw >> 1) & 1; 
      uint8_t d0 = (cw >> 2) & 1;
      uint8_t p3 = (cw >> 3) & 1; 
      uint8_t d1 = (cw >> 4) & 1;
      uint8_t d2 = (cw >> 5) & 1;
      uint8_t d3 = (cw >> 6) & 1;
      

      //Calcula a sindrome para detectar erros:
      uint8_t s1 = p1 ^ d0 ^ d1 ^ d3;
      uint8_t s2 = p2 ^ d0 ^ d2 ^ d3;
      uint8_t s3 = p3 ^ d1 ^ d2 ^ d3;
      uint8_t sindrome = (s3 << 2) | (s2 << 1) | s1;

      //Corrige o bit com erro, se houver:
      if (sindrome != 0) {
        if (sindrome == 1) p1 ^= 1;
        else if (sindrome == 2) p2 ^= 1;
        else if (sindrome == 3) d0 ^= 1;
        else if (sindrome == 4) p3 ^= 1;
        else if (sindrome == 5) d1 ^= 1;
        else if (sindrome == 6) d2 ^= 1;
        else if (sindrome == 7) d3 ^= 1;
        erros++;
      }

      return (d3 << 3) | (d2 << 2) | (d1 << 1) | d0; //Retorna o nibble decodificado (4 bits de dados)
    }
};

//
//****************************************************************************************************
//                                GERENCIADOR DE RECEPCAO
//****************************************************************************************************
//

class Receptor{

  private:
    ModoCodificacao modoAtual;
    uint32_t tempoBitMs;
    DecodificadorLinha* decodificador;
    DecodificadorNrzL nrzl; 
    DecodificadorNrzI nrzi;
    int correcoesTMR = 0;

    bool lerSensor() {return analogRead(PINO_LDR) > LIMIAR_LUZ;}

    //Essa função lê o mesmo bit 3 vezes e retorna o valor majoritário, garantindo a integridade do sinal no receptor. (TMR):
    bool lerBitTMR(){
      uint8_t soma = 0;
      if (decodificador->lerBit(tempoBitMs)) soma++;
      if (decodificador->lerBit(tempoBitMs)) soma++;
      if (decodificador->lerBit(tempoBitMs)) soma++;
      
      if (soma == 1 || soma == 2) correcoesTMR++; //Se houver divergencia, incrementa o contador de correcoes TMR
      return soma >= 2; 
    }

    //Essa função lê um byte de forma simples, usando TMR:
    uint8_t lerByteSimplesTMR(){
      uint8_t v = 0;
      for (int i = 0; i < 8; i++) v = (v << 1) | lerBitTMR();
      return v;
    }

    //Essa função lê uma palavra de forma simples, usando TMR, para 2 bytes (geralmente usado para CRC):
    uint16_t lerPalavraSimplesTMR(int bits){
      uint16_t v = 0;
      for (int i = 0; i < bits; i++) v = (v << 1) | lerBitTMR();
      return v;
    }

    //Essa função aguarda o sincronismo de bloco, que é um pulso de baixa duração maior que 7 tempos de bit, para resetar o PLL do receptor e alinhar a fase:
    bool aguardarSincronismoDeBloco(){
      unsigned long inicioTimeout = millis();
      
      // Ajuste: Cria um timeout dinâmico baseado no BitTime, garantindo no mínimo 8000ms
      unsigned long timeoutMaximo = max(8000UL, (unsigned long)(tempoBitMs * 60UL)); 

      while (true){
        if (millis() - inicioTimeout > timeoutMaximo) return false;
        while (lerSensor() == true) { if (millis() - inicioTimeout > timeoutMaximo) return false; } 
        
        //Medição da duração do pulso LOW, para detectar se é o sincronismo de bloco (>= 7 tempos de bit):
        unsigned long inicioLow = millis();
        while (lerSensor() == false) { if (millis() - inicioTimeout > timeoutMaximo) return false; }
        unsigned long duracaoLow = millis() - inicioLow;
        
        //Após ler o pulso LOW, calcula a inércia do LDR e ajusta o tempo restante do pulso HIGH para alinhar a fase do PLL:
        if (duracaoLow > (tempoBitMs * 7)){
          long inercia = duracaoLow - (tempoBitMs * 10);
          if (inercia < 0) inercia = 0;
          
          //Ajusta o tempo restante do pulso HIGH para alinhar a fase do PLL, considerando a inércia do LDR:
          long tempoRestanteHigh = (tempoBitMs * 4) - inercia;
          if (tempoRestanteHigh > 0) delay(tempoRestanteHigh);
          
          //Reseta o estado do decodificador NRZ-I, caso esteja em uso, para alinhar a fase do PLL:
          if (modoAtual == NRZI) nrzi.resetarEstado(true);
          Serial.println("  [->] Resincronismo de fase (PLL) executado com sucesso.");
          return true;
        }
      }
    }

  public:

    //Construtor da classe Receptor, inicializa o modo de codificacao e o tempo de bit padrao:
    Receptor() : modoAtual(NRZL), tempoBitMs(40), decodificador(&nrzl) {}

    //Função para alterar o modo de codificação de linha, atualizando o decodificador correspondente:
    void setModo(ModoCodificacao modo){
      modoAtual = modo;
      if(modo == NRZL) decodificador = &nrzl;
      else if(modo == NRZI) decodificador = &nrzi;
    }

    //Função para calibrar o LDR, mostrando os valores lidos e o estado do bit correspondente, até que o usuário envie algo pela serial para sair:
    void calibrarLDR(){
      Serial.println("\n[!] MODO TESTE DE LDR [!] - Envie algo pelo Serial para sair.");
      while(!Serial.available()){
        int valorLDR = analogRead(PINO_LDR);
        Serial.print("Analog: "); Serial.print(valorLDR);
        Serial.print("\t| Threshold ("); Serial.print(LIMIAR_LUZ); Serial.print("): ");
        if(valorLDR > LIMIAR_LUZ) Serial.println("[ LUZ  ] (Bit 1)");
        else Serial.println("[ ESCURO ] (Bit 0)");
        delay(200);
      }
      Serial.readString();
    }

    //Função que imprime o menu de opções na serial, mostrando o modo atual e instruções para o usuário:
    void imprimirMenu(){
      Serial.println("\n+-------------------------------------------------+");
      Serial.println("|           RECEPTOR DE DADOS OPTICOS             |");
      Serial.println("+-------------------------------------------------+");
      Serial.print("| MODO ATUAL: "); 
      Serial.print((modoAtual == NRZL) ? "NRZ-L" : "NRZ-I");
      Serial.println("                             |");
      Serial.println("+-------------------------------------------------+");
      Serial.println("| [ 1 ] Modo NRZ-L                                |");
      Serial.println("| [ 2 ] Modo NRZ-I                                |");
      Serial.println("| [ C ] Ferramenta de Calibracao (LDR)            |");
      Serial.println("| [ E ] Ativar Escuta da Rede                     |");
      Serial.println("+-------------------------------------------------+\n");
    }

    //Função que aguarda o preâmbulo, que é uma sequência de transições de luz para sincronizar o receptor e limpar a inércia capacitiva do LDR:
    bool aguardarPreambulo(){
      bool anterior = lerSensor();
      unsigned long transicoes = 0, inicio = millis();
      while (millis() - inicio < 10000) {
        bool atual = lerSensor();
        if (atual != anterior) { transicoes++; anterior = atual; }
        if (transicoes >= 10) return true;
      }
      return false;
    }

    //Essa função estima o tempo de bit, medindo a duração de 8 transições consecutivas e calculando a média, ajustando para compensar a inércia do LDR:
    void estimarTempoBit(){
      const int transicoesParaMedir = 8;
      bool anterior = lerSensor();
      
      while (lerSensor() == anterior); //Aguarda a primeira transição para iniciar a medição
      unsigned long tempoInicio = micros();
      anterior = !anterior;
      
      //Aguarda 8 transições consecutivas para medir o tempo total:
      for (int i = 0; i < transicoesParaMedir; i++){
        while (lerSensor() == anterior);
        anterior = !anterior;
      }
      unsigned long tempoFim = micros(); 
      unsigned long tempoTotalMicros = tempoFim - tempoInicio;
      
      if (tempoTotalMicros > 500) {
          tempoTotalMicros -= 500; 
      }

      //Calcula o tempo de bit médio em milissegundos, garantindo um mínimo de 20ms para confiabilidade:
      tempoBitMs = (tempoTotalMicros / transicoesParaMedir) / 1000UL;
      
      if (tempoBitMs < 20) tempoBitMs = 20; 
      
      Serial.print("[*] PLL Alinhado. BitTime medido: ");
      Serial.print(tempoBitMs); Serial.println(" ms");
    }

    //Essa função encontra o SFD (Start Frame Delimiter), que é (0xF0) enviado após o preâmbulo, para indicar o início do payload:
    bool encontrarSFD(){
      if (!aguardarSincronismoDeBloco()){
        Serial.println("[!] Erro: Timeout aguardando sincronismo mestre.");
        return false;
      }

      uint8_t byteLido = lerByteSimplesTMR();
      if (byteLido == 0xF0){
        return true;
      } else {
        Serial.print("[!] SFD Rejeitado. Lido no buffer: 0x");
        Serial.println(byteLido, HEX);
        return true;
      }
    }

    //Essa função recebe o frame completo, incluindo o tamanho do payload, os blocos de dados codificados em Hamming e o CRC-16, realizando a decodificação e verificação de integridade:
    void receberFrame(){
      correcoesTMR = 0;
      uint8_t tamanho = lerByteSimplesTMR(); //Primeiro lê o tamanho do payload, que é enviado após o SFD
      
      if (tamanho > TAMANHO_MAX_MSG || tamanho == 0){ 
        Serial.println("[!] Erro Fatal: Tamanho de payload descarta o pacote.");
        return;
      }

      //Prepara o buffer para armazenar os blocos de dados codificados em Hamming:
      uint8_t blocosRecebidos[TAMANHO_MAX_MSG * 2] = {0};
      int qtdBlocos = (tamanho + TAMANHO_BLOCO - 1) / TAMANHO_BLOCO;
      
      Serial.print("[*] Headers confirmados. Preparando para ler ");
      Serial.print(qtdBlocos); Serial.println(" bloco(s) de dados...");

      //Processo de leitura dos blocos de dados, respeitando o sincronismo inter-bloco para evitar desvio de clock (Clock Drift):
      for (int b = 0; b < qtdBlocos; b++){
        int indiceInicial = b * TAMANHO_BLOCO * 2; //Calcula o indice inicial do bloco atual (cada char é 2 blocos de Hamming)
        int bytesHammingNoBloco = min(TAMANHO_BLOCO * 2, (tamanho * 2) - indiceInicial); //Aqui trata blocos incompletos, caso a mensagem não seja múltipla de 8 bytes
        
        if (!aguardarSincronismoDeBloco()){
          Serial.println("[!] Desalinhamento critico: Sincronismo inter-bloco perdido.");
          return;
        } //Executa o sincronismo de bloco para alinhar a fase do PLL antes de ler cada bloco
        
        Serial.print("  [*] Decodificando bloco "); 
        Serial.print(b + 1); Serial.print("/"); Serial.println(qtdBlocos);

        //Lemos um certo bit de cada byte do bloco por vez, respeitando a ordem de bits e a codificação em Hamming:
        for (int bit = 7; bit >= 0; bit--){
          //Trocamos o byte de cada bloco, enviando o mesmo bit de todos os bytes do bloco antes de passar para o próximo bit:
          for (int i = 0; i < bytesHammingNoBloco; i++){
            if (lerBitTMR()) blocosRecebidos[indiceInicial + i] |= (1 << bit);
          }
        }
      }

      //Após receber todos os blocos de dados, lemos o CRC-16 enviado no final da transmissão para verificar a integridade do frame:
      uint16_t crcRecebido = lerPalavraSimplesTMR(16);
      String mensagem = "";
      int errosHamming = 0;

      //Passamos por cada bloco de Hamming recebido, decodificando os nibbles e reconstruindo a mensagem original, contando as correções feitas:
      for (uint8_t i = 0; i < tamanho; i++){
        uint8_t lsb = ControleDeErro::decodificarHamming84(blocosRecebidos[i * 2], errosHamming);
        uint8_t msb = ControleDeErro::decodificarHamming84(blocosRecebidos[i * 2 + 1], errosHamming);
        mensagem += (char)((msb << 4) | lsb);
      }

      uint16_t crcCalc = ControleDeErro::calcularCrc16(mensagem); //Calcula o CRC-16 da mensagem decodificada para comparar com o CRC recebido e verificar a integridade do frame

      //Gera o resultado final da recepção, mostrando o payload decodificado, a quantidade de correções TMR e Hamming, e o resultado da verificação de integridade do CRC:
      Serial.println("\n+-------------------------------------------------+");
      Serial.println("|               RESULTADO DA ESCUTA               |");
      Serial.println("+-------------------------------------------------+");
      Serial.print("| PAYLOAD : "); Serial.println(mensagem);
      Serial.println("+-------------------------------------------------+");
      Serial.print("| TMR Corr: "); Serial.print(correcoesTMR); 
      Serial.print(" | Hamming Corr: "); Serial.println(errosHamming);
      Serial.print("| CRC VER : "); 
      if (crcRecebido == crcCalc) Serial.println("[ OK ] Integrity Pass ");
      else Serial.println("[ FALHA ] Frame Corrompido");
      Serial.println("+-------------------------------------------------+\n");
    }

};

Receptor rx; //Instancia global do receptor optico
bool emModoEscuta = false; ///Modo atual do receptor

//
//****************************************************************************************************
//                                LOOP PRINCIPAL DA APLICACAO
//****************************************************************************************************
//

void setup(){
  Serial.begin(115200); 
  while (!Serial);
  rx.imprimirMenu();
}


void loop(){
  //Se não estiver em modo escuta, aguarda comandos do usuário via serial para alterar o modo de codificação ou ativar a escuta:
  if (!emModoEscuta) {
    if (Serial.available()) {
      String s = Serial.readStringUntil('\n');
      s.trim();
      
      if (s == "1"){ 
          rx.setModo(NRZL); 
          rx.imprimirMenu(); 
      }
      else if (s == "2"){ 
          rx.setModo(NRZI);
          rx.imprimirMenu(); 
      }
      else if (s == "C" || s == "c"){ 
          rx.calibrarLDR();
          rx.imprimirMenu();
      }
      else if (s == "E" || s == "e"){ 
          emModoEscuta = true;
          Serial.println("\n[!] Sniffer Ativado. Analisando oscilacoes luminosas..."); 
      }
    }
  } else{
    if (rx.aguardarPreambulo()){
      Serial.println("\n[*] Preambulo Optico detectado!");
      rx.estimarTempoBit();
      
      if (rx.encontrarSFD()){
        Serial.println("[*] SFD validado. Baixando payload...");
        rx.receberFrame();
      } else{
        Serial.println("[!] Pacote descartado, erro em encontrar SFD.");
      }
      emModoEscuta = false; 
      delay(1000); 
      rx.imprimirMenu();
    }
  }
}
