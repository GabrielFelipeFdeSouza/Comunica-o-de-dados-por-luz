/*
# * @file TX.ino
# *
# * Esse arquivo implementa um transmissor óptico de dados usando Arduino, capaz de codificar sinais
# * em modos NRZ-L e NRZ-I. O transmissor utiliza um LED para enviar variações de luz que representam
# * os bits a serem transmitidos. Ele também inclui mecanismos de controle de erros, como TMR 
# * (Triple Modular Redundancy) e código de Hamming (8,4), além de calcular o CRC-16 para garantir integridade.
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
//                                ESTRUTURA DO FRAME OPTICO MAC
//****************************************************************************************************
//
// O protocolo implementa um frame customizado para comunicacao simplex em meio otico livre.
// O sincronismo inter-bloco embutido previne o desvio de clock (Clock Drift) do LDR.
//
// COMPOSICAO DO PACOTE:
// [ PREAMBULO ]   -> 20 transicoes de clock. Acorda o receptor e limpa a inercia capacitiva.
// [ SINC MESTRE ] -> Assinatura fisica: 10 tempos de bit LOW + 4 tempos HIGH. Zera o PLL.
// [ SFD ]         -> 1 Byte (0xF0). Start Frame Delimiter, indica inicio real do cabecalho.
// [ TAMANHO ]     -> 1 Byte. Quantidade N de caracteres da mensagem original (Max 64).
// [ PAYLOAD ]     -> (N * 2) Bytes. Dados codificados em Hamming(8,4). Enviados em blocos.
//                    * A cada 8 bytes de payload, um [ SINC DE BLOCO ] identico ao mestre eh
//                      injetado fisicamente para manter o RX perfeitamente alinhado.
// [ CRC-16 ]      -> 2 Bytes. Verificacao de redundancia ciclica para integridade final.
//
//****************************************************************************************************
//

//Variavesi globais:
#define PINO_LED 8
#define TAMANHO_MAX_MSG 64
#define TAMANHO_BLOCO 8

enum ModoCodificacao {NRZL = 1, NRZI = 2}; //Enum para selecionar o modo de codificacao de linha 

//
//****************************************************************************************************
//                                CAMADA DE CODIFICACAO DE LINHA
//****************************************************************************************************
//

//Classe abstrata para codificacao de linha, que define a interface para enviar bits com um determinado tempo de bit:
class CodificadorLinha{
  public:
    virtual void enviarBit(bool bit, uint32_t tempoBitMs) = 0;
};

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//              CODIFICACAO NRZ-L
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
class CodigoNrzL : public CodificadorLinha{
  public:
    void enviarBit(bool bit, uint32_t tempoBitMs) override{
      digitalWrite(PINO_LED, bit ? HIGH : LOW);
      delay(tempoBitMs);
    }
};

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//              CODIFICACAO NRZ-I
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
class CodigoNrzI : public CodificadorLinha{
  private:
    bool estadoAtual = false; // Estado atual do sinal, que é invertido a cada bit 1 enviado, enquanto bits 0 mantêm o estado atual.

  public:
    void enviarBit(bool bit, uint32_t tempoBitMs) override{

      if (bit) estadoAtual = !estadoAtual;
      
      digitalWrite(PINO_LED, estadoAtual ? HIGH : LOW);
      delay(tempoBitMs);
    }
};

//
//****************************************************************************************************
//                                CONTROLE DE ERROS E ENCAPSULAMENTO
//****************************************************************************************************
//

class ControleDeErro{
  public:

    //Função que calcula o CRC-16 da mensagem, usando o polinomio 0x1021 e inicializando com 0xFFFF:
    static uint16_t calcularCrc16(const String& mensagem){
      uint16_t crc = 0xFFFF;
      for (size_t i = 0; i < mensagem.length(); i++){
        crc ^= ((uint16_t)mensagem[i]) << 8;
        for (uint8_t b = 0; b < 8; b++){
          crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
        }
      }
      return crc;
    }

    //Função que codifica um nibble usando o código de Hamming (8,4):
    static uint8_t codificarHamming84(uint8_t nibble){

      //Extrai os bits do nibble (4 bits de dados):
      uint8_t d0 = (nibble >> 0) & 1;
      uint8_t d1 = (nibble >> 1) & 1;
      uint8_t d2 = (nibble >> 2) & 1;
      uint8_t d3 = (nibble >> 3) & 1;
      
      //Calcula os bits de paridade (p1, p2, p3):
      uint8_t p1 = d0 ^ d1 ^ d3;
      uint8_t p2 = d0 ^ d2 ^ d3;
      uint8_t p3 = d1 ^ d2 ^ d3;
      
      uint8_t saida = (p1<<0) | (p2<<1) | (d0<<2) | (p3<<3) | (d1<<4) | (d2<<5) | (d3<<6); //Gera a saida
      uint8_t p4 = p1 ^ p2 ^ d0 ^ p3 ^ d1 ^ d2 ^ d3; //Calcula o bit de paridade global (p4)
      
      return saida | (p4 << 7); //Insere o bit de paridade global na posição 7 e retorna o byte codificado
    }

};

//
//****************************************************************************************************
//                                GERENCIADOR DE TRANSMISSAO
//****************************************************************************************************
//

class Transmissor{

  private:
    ModoCodificacao modoAtual;
    uint32_t tempoBitMs;
    CodificadorLinha* codificador;
    CodigoNrzL nrzl; 
    CodigoNrzI nrzi;

    //Essa função envia o mesmo bit 3 vezes para garantir a integridade do sinal no receptor. (TMR):
    void enviarBitTMR(bool bit){
      codificador->enviarBit(bit, tempoBitMs);
      codificador->enviarBit(bit, tempoBitMs);
      codificador->enviarBit(bit, tempoBitMs);
    }

    //Essa função envia um byte de forma simples, usando TMR:
    void enviarByteSimplesTMR(uint8_t valor){
      for (int i = 7; i >= 0; i--) enviarBitTMR((valor >> i) & 1);
    }

    //Essa função envia uma palavra de forma simples, usando TMR, para 2 bytes (geralmente usado para CRC):
    void enviarPalavraSimplesTMR(uint16_t valor, int bits){
      for (int i = bits - 1; i >= 0; i--){
        enviarBitTMR((valor >> i) & 1);
      }
    }

    //Essa função envia o sincronismo de bloco, que é a assinatura de hardware fora de banda para o receptor detectar o inicio de um novo bloco de dados (ressincronismo):
    void enviarSincronismoDeBloco(){
      digitalWrite(PINO_LED, LOW); 
      delay(tempoBitMs * 10);
      digitalWrite(PINO_LED, HIGH); 
      delay(tempoBitMs * 4);
    }

  public:

    //Construtor da classe Transmissor, inicializa o modo de codificacao e o tempo de bit padrao:
    Transmissor() : modoAtual(NRZL), tempoBitMs(40), codificador(&nrzl){
      pinMode(PINO_LED, OUTPUT); 
      digitalWrite(PINO_LED, LOW);
    }

    //---------------------------------------
    //SETERS:
    //---------------------------------------

    void setModo(ModoCodificacao modo){
      modoAtual = modo;
      if(modo == NRZL) codificador = &nrzl;
      else if(modo == NRZI) codificador = &nrzi;
    }
    
    void setTempoBit(uint32_t tempoMs){ 
      tempoBitMs = tempoMs >= 20 ? tempoMs : 20; //Tempo minimo de bit é 20ms para garantir a confiabilidade da transmissao
    }

    //Essa função envia o preambulo fisico, que é uma sequencia transicoes de clock para sincronizar o receptor e limpar a inercia capacitiva do LDR:
    void enviarPreambuloFisico(){
      for (int i = 0; i < 20; i++){
        digitalWrite(PINO_LED, HIGH); delay(tempoBitMs);
        digitalWrite(PINO_LED, LOW);  delay(tempoBitMs);
      }
    }

    //Função principal de transmissão, que encapsula a mensagem, codifica em Hamming, calcula o CRC e envia o pacote completo:
    void transmitirMensagem(String msg){

      //Calcula tamanho da msg e prepara os blocos de Hamming (gera seu vetor) e o CRC:
      uint8_t tamanho = msg.length();
      uint8_t blocosHamming[TAMANHO_MAX_MSG * 2];
      uint16_t crc = ControleDeErro::calcularCrc16(msg);

      //Prepara os blocos de Hamming para cada nibble da mensagem, sendo que cada char é dois nibles (dois pedaços codificados em Hamming(8,4)):
      for (uint8_t i = 0; i < tamanho; i++){
        uint8_t letra = msg[i];
        blocosHamming[i * 2]     = ControleDeErro::codificarHamming84(letra & 0x0F);
        blocosHamming[i * 2 + 1] = ControleDeErro::codificarHamming84((letra >> 4) & 0x0F);
      }

      enviarPreambuloFisico(); //Inicia o preambulo fisico para acordar o receptor

      enviarSincronismoDeBloco(); //Envia o sincronismo mestre para zerar o PLL do receptor (1º bloco)
      enviarByteSimplesTMR(0xF0); // SFD
      enviarByteSimplesTMR(tamanho); //Envia o tamanho da mensagem
      
      int qtdBlocos = (tamanho + TAMANHO_BLOCO - 1) / TAMANHO_BLOCO; //Calcula a quantidade de blocos de 8 bytes (ou menos) que serão enviados, arredondando para cima


      //Seleciona os blocos de 8 bytes (ou menos) e envia cada bit de cada coluna de todos os bytes do bloco por vez, respeitando o sincronismo entre bloco:
      for (int b = 0; b < qtdBlocos; b++){
        int indiceInicial = b * TAMANHO_BLOCO * 2; //Calcula o indice inicial do bloco atual (cada char é 2 blocos de Hamming)
        int bytesHammingNoBloco = min(TAMANHO_BLOCO * 2, (tamanho * 2) - indiceInicial); //Aqui trata blocos incompletos, caso a mensagem não seja múltipla de 8 bytes

        enviarSincronismoDeBloco(); //Envia o sincronismo de bloco para o receptor detectar o inicio do novo bloco de dados
        
        //Aqui enviamos cada bit de cada coluna de todos os bytes do bloco por vez:
        for (int bit = 7; bit >= 0; bit--){
          //Aqui vamos trocando o byte de cada bloco, enviando o mesmo bit de todos os bytes do bloco antes de passar para o próximo bit:
          for (int i = 0; i < bytesHammingNoBloco; i++){
            bool bitAtual = (blocosHamming[indiceInicial + i] >> bit) & 1;
            enviarBitTMR(bitAtual);
          }
        }
      }
      
      //Envia o CRC-16 no final da transmissão, para verificação de integridade no receptor:
      enviarPalavraSimplesTMR(crc, 16);
      digitalWrite(PINO_LED, LOW); //Apaga o LED no final da transmissão
    }

    //Função que imprime o menu de opções na serial, mostrando o modo atual, tempo de bit e instruções para o usuário:
    void imprimirMenu(){
      Serial.println("\n+-------------------------------------------------+");
      Serial.println("|          TRANSMISSOR DE DADOS OPTICOS           |");
      Serial.println("+-------------------------------------------------+");
      Serial.print("| MODO: "); 
      Serial.print((modoAtual == NRZL) ? "NRZ-L" : "NRZ-I");
      Serial.print(" | TEMPO BIT: "); Serial.print(tempoBitMs); Serial.println(" ms         |");
      Serial.println("+-------------------------------------------------+");
      Serial.println("| [ 1 ] Mudar para NRZ-L                          |");
      Serial.println("| [ 2 ] Mudar para NRZ-I                          |");
      Serial.println("| [ T<num> ] Ajustar Tempo Bit (Ex: T40)          |");
      Serial.println("| [ Texto ] Digite para transmitir               |");
      Serial.println("+-------------------------------------------------+\n");
    }

};

Transmissor tx; //Instancia global do transmissor optico

//
//****************************************************************************************************
//                                LOOP PRINCIPAL DA APLICACAO
//****************************************************************************************************
//

void setup(){ 
  Serial.begin(115200); //Confgura a serial
  tx.imprimirMenu(); //Imprime o menu inicial
}

void loop(){

  //Le comandos vindo da serial, executa a ação conforme:
  if (Serial.available()){
    String s = Serial.readStringUntil('\n');  //Remove a quebra de linha do final da string
    s.trim(); //Limpa espaços em branco no inicio e fim da string
    
    //Seleção do comando executar:
    if (s == "1"){ 
        tx.setModo(NRZL); 
        tx.imprimirMenu(); 
    }
    else if (s == "2"){ 
        tx.setModo(NRZI); 
        tx.imprimirMenu(); 
    }
    else if (s.startsWith("T") || s.startsWith("t")){ 
        tx.setTempoBit(s.substring(1).toInt()); 
        tx.imprimirMenu(); 
    } 
    else if (s.length() > 0){
      if (s.length() > TAMANHO_MAX_MSG) {
          Serial.println("\n[!] Erro: Maximo de caracteres excedido (64 max).");
      } else{ 
        Serial.print("\n[>>] Transmitindo: "); Serial.println(s);
        tx.transmitirMensagem(s); //Chama a funcao de transmissao do TX
        Serial.println("[OK] Transmissao Concluida.");
        tx.imprimirMenu();
      }
    }
  }

}