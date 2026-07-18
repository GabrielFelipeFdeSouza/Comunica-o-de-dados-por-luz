# 🔦 Projeto Comunicação de Dados por Luz

Projeto desenvolvido para a disciplina de **Comunicação de Dados (CDCO5A)** da **Universidade Tecnológica Federal do Paraná (UTFPR) - Campus Apucarana**, cujo objetivo é implementar um protocolo completo de comunicação óptica utilizando dois microcontroladores Arduino Uno.

O sistema realiza a transmissão de mensagens utilizando um **LED como transmissor** e um **LDR como receptor**, implementando sincronismo automático, diferentes técnicas de codificação de linha, detecção e correção de erros.

---

## 👨‍🏫 Disciplina

- **Disciplina:** Comunicação de Dados (CDCO5A)
- **Professor:** Prof. Luiz Fernando Carvalho
- **Universidade:** UTFPR - Campus Apucarana

---

# ✨ Funcionalidades

O protocolo implementado possui diversos recursos encontrados em protocolos reais de comunicação:

- Comunicação óptica utilizando LED e LDR;
- Transmissão de mensagens de até 64 caracteres;
- Seleção da codificação de linha:
  - NRZ-L
  - NRZ-I
- Sincronismo automático (detecção automática do BitTime);
- Préâmbulo para sincronização;
- Start Frame Delimiter (SFD);
- CRC-16 para detecção de erros;
- Código de Hamming (8,4);
- Triple Modular Redundancy (TMR);
- Correção automática de erros;
- Interface por menu Serial.

---

# 📦 Hardware

O projeto utiliza apenas componentes simples e de baixo custo.

## Transmissor (TX)

|   Componente    | Quantidade |
|-----------------|-----------:|
| Arduino Uno     | 1          |
| LED 5 mm        | 1          |
| Resistor 220 Ω  | 1          |

O LED conectado ao pino digital **D8** é responsável por transmitir toda a informação através de pulsos luminosos.

---

## Receptor (RX)

|    Componente    | Quantidade |
|------------------|-----------:|
| Arduino Uno      | 1          |
| LDR              | 1          |
| Resistor 10 kΩ   | 1          |

O resistor forma um divisor de tensão com o LDR, permitindo que o Arduino realize a leitura da intensidade luminosa.

---

# 🔧 Montagem

A montagem é extremamente simples.

## Passo 1

Monte o circuito transmissor utilizando o LED ligado ao pino **D8** através de um resistor de **220 Ω**.

---

## Passo 2

Monte o circuito receptor utilizando um **LDR** em conjunto com um resistor de **10 kΩ**, formando um divisor de tensão conectado à entrada analógica **A0**.

---

## Passo 3

Posicione o LED exatamente em frente ao LDR.

A distância recomendada é entre **5 cm e 20 cm**.

---

## Passo 4

Para obter maior estabilidade da comunicação recomenda-se utilizar um pequeno tubo, caixa ou qualquer estrutura que reduza a incidência de luz ambiente diretamente sobre o LDR.

Mesmo assim, durante os testes o protocolo apresentou funcionamento satisfatório mesmo sob iluminação ambiente devido aos mecanismos de sincronização e correção de erros implementados.

---

# ⚙️ Funcionamento

O protocolo desenvolvido transmite um frame contendo:

```
+-----------+-------------+------+----------+---------+--------+
| Préâmbulo | Sincronismo | SFD  | Tamanho  | Payload | CRC16 |
+-----------+-------------+------+----------+---------+--------+
```

Durante a comunicação ocorre:

1. envio do préâmbulo;
2. sincronização automática do receptor;
3. cálculo automático do BitTime;
4. identificação do SFD;
5. recepção do payload;
6. correção de erros por Hamming;
7. votação TMR;
8. validação do CRC;
9. entrega da mensagem ao usuário.

---

# 🧠 Arquitetura do Software

O código foi desenvolvido totalmente em **C++** utilizando os princípios de Programação Orientada a Objetos.

Principais classes:

```
Transmissor
│
├── enviaFrame()
├── enviaByte()
├── enviaBit()

Receptor
│
├── recebeFrame()
├── recebeByte()
├── recebeBit()

ControleDeErro
│
├── CRC16
├── Hamming(8,4)
└── TMR

CodificadorLinha
│
├── NRZ-L
└── NRZ-I
```

---

# 🔧 Compilação

## Linux

Clone o projeto:

```bash
git clone https://github.com/GabrielFelipeFdeSouza/Projeto-Comunicacao-Dados-Por-Luz
```

Instale o Arduino IDE ou utilize o PlatformIO.

Abra os arquivos:

```
TX.ino
RX.ino
```

Faça o upload para os respectivos Arduinos.

Abra dois Monitores Seriais.

Configure:

- Tipo de codificação
- BitTime

Digite a mensagem no transmissor.

O receptor realizará automaticamente toda a sincronização e exibirá a mensagem recebida.

---

# 📚 Tecnologias

- Arduino Uno
- C++
- Programação Orientada a Objetos
- Comunicação de Dados
- NRZ-L
- NRZ-I
- CRC-16
- Hamming (8,4)
- TMR
- PLL em Software
