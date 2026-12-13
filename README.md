# 🤖 ESP32 Bender Bot

<p align="center">
  <a href="https://leonardo-781.github.io/Esp32-Bender-Bot/" title="Clique para abrir o Simulador Interativo">
    <img src="docs/bender_eyes_demo.gif" alt="ESP32 Bender Bot — Animação dos Olhos 2x GC9A01" width="520" />
  </a>
</p>

<p align="center">
  <b>Clique nos olhos acima para testar o <a href="https://leonardo-781.github.io/Esp32-Bender-Bot/">Simulador Interativo ao vivo (GitHub Pages)</a></b><br />
  <sub>(Ou abra <a href="docs/index.html"><code>docs/index.html</code></a> localmente direto no navegador)</sub>
</p>

Cabeça animatrônica interativa do **Bender Bending Rodríguez** (*Futurama*) impressa em 3D e controlada por um **ESP32 DevKit v1**, com **dois displays redondos TFT 1.28" GC9A01 (240×240)** para olhos animados em tempo real, **painel web Wi-Fi**, **antena sensível ao toque** e suporte preparado para **áudio/falas**.

---

## ✨ Funcionalidades do Firmware (`BenderEyes`)

- **20 Expressões e Modos Procedurais (240×240 RGB565):**
  1. 😒 **Entediado (Clássico)** — esclera amarelo-creme com sombreamento 3D esférico, pupila quadrada preta com brilho especular, pálpebra cartoon e **micro-expressões espontâneas** (revirar os olhos, olhada desconfiada, convergência de foco e piscadela breve)
  2. 🤨 **Desconfiado** — *squint* estreito assimétrico entre os dois olhos
  3. 😠 **Bravo** — pálpebras inclinadas (`\ /`), esclera avermelhada e micro-tremor
  4. 🍺 **Bêbado** — olhos com veias vermelhas, pálpebras pesadas assimétricas e pupilas desalinhadas
  5. 🤑 **Dinheiro (`$`)** — cifrões verdes pulsando
  6. 🌀 **Hipnotizado** — espiral psicodélica estilo *Hypnotoad* girando em tempo real nos dois olhos
  7. 🔴 **Kill All Humans** — modo scanner Exterminador com mira e radar HUD
  8. 🔥 **Fogo / Charuto** — simulação celular de chamas (*Doom fire*) refletida nos dois olhos + reflexo cintilando na pupila
  9. 🎵 **Música / Equalizador** — 10 barras de espectro neon estéreo com *peak-hold*, anel de grave pulsante e reação ao áudio real do SD
  10. 😱 **Assustado** — olhos arregalados 100% abertos com pupila minúscula tremendo
  11. 😴 **Dormindo** — pálpebras fechadas com respiração suave e `"Zzz"` flutuando
  12. 😄 **Feliz / Rindo** — arcos felizes `^ ^` sorridentes com pulo rindo
  13. 😍 **Apaixonado** — corações vermelhos pulsando em batimento cardíaco duplo (*tum-tum*)
  14. 😎 **Deal With It** — óculos escuros pixelados descendo sobre os olhos com reflexo diagonal branco
  15. 😏 **Piscadela** — olho esquerdo fechado em arco piscando e direito arqueado sarcástico
  16. 😵 **Tonto / Nocaute** — **`X X`** girando em sentidos opostos com estrelinhas orbitando
  17. 💻 **Matrix** — chuva de código verde caindo em tempo real nos dois olhos
  18. ⏳ **Carregando** — anel giratório ciano (*spinner* de cérebro pensando)
  19. ⚠️ **Erro / Glitch** — interferência RGB, barras horizontais e `"ERR"` piscando
  20. 💡 **Agora eu Entendi! (Show 22s)** — coreografia completa sincronizada segundo a segundo com o monólogo clássico do Bender!
- **Física Orgânica de Olhar v3.0 ("Olhos Vivos"):**
  - **Acoplamento Pálpebra ↔ Olhar (*Eyelid Tracking*):** pálpebras acompanham suavemente quando o Bender olha para cima/baixo
  - **Piscada acoplada ao olhar:** saltos horizontais grandes disparam piscada natural automática + piscada dupla ocasional
  - **Olhos reagindo à voz:** pálpebras e pupilas fazem micro-expressões sincronizadas com a energia real da fala (`audioLiveLevel`)
  - **Pupila viva com respiração orgânica** + brilho especular 3D + movimentos sacádicos com física de mola (*spring-damped*)
- **⚡ Antena Touch Duplo Modo (`GPIO 32` — Fio Capacitivo Direto OU TTP223):**
  - **Modo padrão (sem módulo!):** apenas **1 fio de cobre esmaltado** (~15–20 cm) ligado direto no `GPIO 32` (`touchRead` nativo do ESP32 com auto-calibração, filtro mediana-de-3 e histerese proporcional de `4%`)
  - **Toque rápido:** avança para a próxima expressão + toca frase/efeito do modo
  - **Segurar (~0,85s):** dispara estática elétrica + raio nos olhos + áudio de choque e entra em modo **Bravo**
  - Chave no painel web para alternar entre **Fio Capacitivo Direto** e **Módulo TTP223 Digital** (com ajuste de sensibilidade e botão *Calibrar*)
- **🔊 Áudio Real via MAX98357A (I2S) + Leitor MicroSD (HSPI):**
  - **Múltiplas frases aleatórias por expressão:** salve variações como `angry.wav`, `angry_1.wav`, `angry_2.wav` em `/bender/` no MicroSD — o Bender sorteia sem repetir a mesma frase seguida!
  - **Equalizador reagindo ao áudio real:** quando uma música/fala `.wav` toca no modo `Música / EQ`, as 10 barras neon dançam sincronizadas com a energia real do som!
  - **Auto-Mute I2S (zero chiado em repouso)** + **Boost digital com limitador suave** + botão **🎲 Falar** e modo **🗣️ Tagarela** opcional no painel web
  - **Efeitos sintéticos embutidos** de reserva caso algum modo não tenha `.wav` no cartão SD
  - **Upload de Áudios direto pelo Wi-Fi (sem tirar o cartão SD!):** envie `.mp3`, `.m4a`, `.ogg`, `.flac` ou `.wav` direto do celular ou PC pela página do Bender — o próprio navegador converte para WAV 22 kHz Mono normalizado (100% offline, com opção de filtro **🤖 Voz Robô**!), auto-numera para múltiplas frases (`angry_2.wav`, `angry_3.wav`) e permite apagar arquivos com 1 clique!
  - **Conversor 1-clique MP3 → WAV para PC incluso:** arraste seus `.mp3` para [`Converter_MP3_para_WAV.bat`](Converter_MP3_para_WAV.bat) (ou jogue em `audios_mp3/`) — converte nativamente no Windows sem instalar `ffmpeg` e já copia para o MicroSD!
- **📱 Painel Web Mobile 100% Offline + OTA sem Fio:**
  - Sobe ponto de acesso próprio **`Bender-WiFi`** (senha `bender123`, IP `http://192.168.4.1` + `http://bender.local` + Portal Cativo)
  - Opção para salvar o **Wi-Fi da casa** na Flash (NVS), mantendo o AP como reserva
  - Troca de expressões, **pad táctil para guiar o olhar ao vivo**, **Auto-Humor**, **gerenciador de áudios SD via Wi-Fi**, **controle de volume / Tagarela**, **BPM**, modo da Antena Touch, **atualização de firmware via Wi-Fi (OTA `.bin`)** e calibração das telas salvos na Flash
- **Motor Gráfico v3.0 Turbo Dual-CS (Dual-Core FreeRTOS, zero bibliotecas externas!):**
  - **Core 1:** física natural dos olhos + renderização pré-swapped (`SPI.writeBytes` a `40 MHz`) com recorte circular, *dirty-strip skipping* (**~45–60 FPS** modos clássicos) e **broadcast simultâneo Dual-CS** (**~24–35 FPS** no Hipnotizado, Fogo, Equalizador, Matrix, Loading e Glitch!)
  - **Core 0:** streaming `.wav` via I2S DMA + leitura/gravação MicroSD (`HSPI` separado), servidor Web Wi-Fi + Upload SD + OTA, portal cativo, leitura do Touch e comandos Serial

---

## 🛠️ Lista de Componentes (Hardware)

| Componente | Quantidade | Observação |
| :--- | :---: | :--- |
| **ESP32 DevKit v1** (30 ou 38 pinos) | 1 | Dual-Core 240 MHz (ESP32-WROOM-32) |
| **Display TFT Redondo 1.28" GC9A01** (`240×240` SPI) | 2 | Encaixe exato no `Screen_Mount` (`Ø 32,5 mm`) |
| **Amplificador I2S MAX98357A + Falante 3W (4–8 Ω)** | 1 | `LRC=D25`, `BCLK=D26`, `DIN=D27` (`VIN=5V`) |
| **Módulo Leitor MicroSD SPI (6 pinos)** + Cartão FAT32 | 1 | HSPI seguro: `SCK=D14`, `MOSI=D13`, `MISO=D16`, `CS=D17` |
| **Fio de cobre esmaltado (~18 cm)** *(ou TTP223)* | 1 | Ligado direto no `GPIO 32` (antena touch interna!) |
| **Capacitores anti-ruído** (`220–470 µF` + `2× 100 nF`) | 3 | Filtragem no `5V`/`3V3` para áudio limpo sem chiado |
| **Jumpers / Fios curtos (< 15 cm)** | ~15 | Fios curtos garantem sinal SPI limpo |

---

## 🔌 Pinagem (ESP32 DevKit v1)

> Os pinos das telas evitam pinos de *boot strapping* (`0, 2, 12, 15`) e evitam o `GPIO 19` (MISO nativo do VSPI), usando **`D5`** e **`D4`** para os `CS` independentes.

| Pino no Display GC9A01 | Pino no ESP32 DevKit v1 | Ligação |
| :--- | :--- | :--- |
| **`VCC`** | **`3V3`** | Compartilhado nos 2 displays |
| **`GND`** | **`GND`** | Compartilhado nos 2 displays |
| **`SCL`** *(ou `CLK`)* | **`D18`** (`GPIO 18`) | Compartilhado (VSPI SCLK) |
| **`SDA`** *(ou `DIN` / `MOSI`)* | **`D23`** (`GPIO 23`) | Compartilhado (VSPI MOSI) |
| **`DC`** | **`D21`** (`GPIO 21`) | Compartilhado |
| **`RES`** *(ou `RST`)* | **`D22`** (`GPIO 22`) | Compartilhado (reset único no boot) |
| **`CS`** *(Olho Esquerdo)* | **`D5`** (`GPIO 5`) | **Somente** display esquerdo |
| **`CS`** *(Olho Direito)* | **`D4`** (`GPIO 4`) | **Somente** display direito |
| **`BLK`** *(se módulo de 8 pinos)* | **`3V3`** | Backlight sempre ligado |

### Periféricos Extras

| Periférico | Pino no Módulo | Pino no ESP32 | Observação |
| :--- | :--- | :--- | :--- |
| **Antena Touch** *(Fio ou TTP223)* | Fio de cobre 15–20 cm *(ou `I/O` do TTP223)* | **`D32`** (`GPIO 32`) | Toque: próximo / Segurar: choque |
| **Amplificador MAX98357A (I2S)** | `LRC` / `BCLK` / `DIN` (`VIN`=`5V`, `GND`=`GND`) | **`D25`** / **`D26`** / **`D27`** | Falante `3W` (`4–8 Ω`) + cap `220 µF` no `5V` |
| **Leitor MicroSD (HSPI)** | `SCK` / `MOSI` / `MISO` / `CS` (`VCC`=`5V`) | **`D14`** / **`D13`** / **`D16`** / **`D17`** | 100% seguro no boot *(evita `D12`!)* |
| **DFPlayer Mini** *(Alternativa PCB v1)* | `TX` / `RX` *(resistor 1 kΩ no RX)* | **`D16`** / **`D17`** | Suportado na PCB v1 (`ENABLE_DFPLAYER`) |

---

## 🧪 PCBs Caseiras (Face Simples — Fenolite & Percloreto de Ferro)

Duas versões completas **100% face simples (1 camada de cobre)** em formato **redondo `Ø 82 mm`** para encaixar dentro da cabeça do Bender (`~90 mm` interno), ambas com **pinagem reta exata dos displays GC9A01 (`BLK, CS, DC, RES, SDA, SCL, VCC, GND`)** para usar cabo flat DuPont de 8 vias sem cruzar nenhum fio!

### ⭐ PCB v2 — MAX98357A + Leitor MicroSD + Antena Touch *(Recomendada / Ativa)*

<p align="center">
  <img src="pcb/Bender_PCB_MAX98357A_SD_Assembly_Guide.png" alt="Guia de Montagem PCB v2 MAX98357A + MicroSD (Ø 82 mm)" width="460" />
</p>

- 📄 **[`pcb/Bender_PCB_MAX98357A_SD_A4_1x1.pdf`](pcb/Bender_PCB_MAX98357A_SD_A4_1x1.pdf)** — Folha **A4 1:1** (2 cópias espelhadas + régua `100 mm` + guia 1:1)
- 🖼️ **[`pcb/Bender_PCB_MAX98357A_SD_Copper_Mirrored_600DPI.png`](pcb/Bender_PCB_MAX98357A_SD_Copper_Mirrored_600DPI.png)** — Máscara de cobre espelhada (600 DPI)
- 📐 **[`pcb/Bender_PCB_MAX98357A_SD_Toner_Mirrored.svg`](pcb/Bender_PCB_MAX98357A_SD_Toner_Mirrored.svg)** — Arte vetorial espelhada
- 🧭 **[`pcb/Bender_PCB_MAX98357A_SD_Assembly_Guide.png`](pcb/Bender_PCB_MAX98357A_SD_Assembly_Guide.png)** — Guia colorido de montagem
- **Destaques:** conectores diretos para **MAX98357A** (`LRC-BCLK-DIN-GAIN-SD-GND-VIN`), **MicroSD** (`GND-VCC-MISO-MOSI-SCK-CS`), **Antena/TTP223** (`GPIO 32`), filtros anti-ruído **`C1` (`220–470 µF`)** + **`C2`/`C3` (`100 nF`)**, 3 jumpers retos (`JP1 BLK`, `JP2 5V`, `JP3 GND`) e folga DRC `0,59 mm`.

### 📻 PCB v1 — Versão DFPlayer Mini + TTP223 *(Alternativa)*

<p align="center">
  <img src="pcb/Bender_PCB_Assembly_Guide.png" alt="Guia de Montagem PCB v1 DFPlayer Mini (Ø 82 mm)" width="380" />
</p>

- 📄 **[`pcb/Bender_PCB_Toner_Transfer_A4_1x1.pdf`](pcb/Bender_PCB_Toner_Transfer_A4_1x1.pdf)** — Folha **A4 1:1** (2 cópias espelhadas + régua `100 mm` + guia 1:1)
- 🖼️ **[`pcb/Bender_PCB_Copper_Mirrored_600DPI.png`](pcb/Bender_PCB_Copper_Mirrored_600DPI.png)** | 📐 **[`pcb/Bender_PCB_Toner_Mirrored.svg`](pcb/Bender_PCB_Toner_Mirrored.svg)** | 🧭 **[`pcb/Bender_PCB_Assembly_Guide.png`](pcb/Bender_PCB_Assembly_Guide.png)**
- **Destaques:** soquete direto para **DFPlayer Mini** + `R1` (`1 kΩ`) + borne falante + `C1`/`C2`, apenas 1 jumper reto `JP1 (BLK)`.

> 🖨️ **Dica de impressão (ambas as PCBs):** imprima sempre em **100% / Tamanho Real** (nunca *"Ajustar à página"*) em impressora a laser, confira a régua de **`100 mm`** e apoie o ESP32 físico sobre o guia 1:1 antes de transferir o toner! Brocas: **`0,9 mm`** (pads) e **`3,2 mm`** (4 furos M3).

---

## 🖨️ Modelo 3D e Impressão (Sem AMS)

O modelo 3D base da cabeça do Bender é criação de **MARE COSCI** em colaboração com **PrintsNCode** no MakerWorld (não redistribuído neste repositório por respeito à licença padrão do MakerWorld):

- **Download oficial dos arquivos 3D:** [BENDER – Animated Eyes & Printable Version (MakerWorld)](https://makerworld.com/pt/models/3613604-bender-_-animated-eyes-printable-version)

### Configuração recomendada de impressão
- **Material:** PLA | **Camada:** `0,20 mm` | **Paredes:** `2` | **Preenchimento:** `15%` | **Bico:** `0,4 mm`
- **Espaço interno medido:** cilindro oco de `~90 mm` de diâmetro interno, topo encaixável (`Aerial`), abertura traseira para cabo USB (`14 × 6 mm`) + 3 fendas traseiras (ventilação / som) e aberturas dos olhos `Ø 32,5 mm` (espaçadas `42 mm` centro-a-centro).

### As 11 peças para imprimir (Versão Eletrônica sem AMS)
Ao separar o `Bender.obj` em objetos individuais, imprima por cor:
- **Prata / Cinza:** `Head`, `Aerial` (topo + haste da antena)
- **Preto:** `Viewfinder_Component` (visor), `Screen_Mount` (suporte dos 2× GC9A01), `Left_Eye_Attachment`, `Right_Eye_Attachment`, `Boca_rejilla_negra` (grade da boca)
- **Amarelo / Dourado:** `Aerial_sphere` (esfera da antena), `Left_Ear`, `Rigth_Ear`, `Boca_fondo_amarillo` (fundo dos dentes)
- *(Ignorar `Mouth_multicolor`, `Eye__base`, `Eye_Top_` e `Eye_Down`, que são para AMS ou versão sem telas).*

---

## 🚀 Como Compilar e Gravar

### Bibliotecas necessárias
- Apenas o core **ESP32 by Espressif Systems** (testado na versão `3.3.11`) — **zero bibliotecas externas necessárias!**

### Via Arduino IDE
1. Abra [`BenderEyes/BenderEyes.ino`](BenderEyes/BenderEyes.ino).
2. Selecione a placa **ESP32 Dev Module** (`esp32:esp32:esp32`) e a porta COM do seu ESP32.
3. Clique em **Carregar (Upload)**.

### Via `arduino-cli`
```powershell
# Substitua COM3 pela porta serial do seu ESP32
arduino-cli compile --upload -p COM3 --fqbn esp32:esp32:esp32 .\BenderEyes
```

### Comandos pelo Monitor Serial (`115200 baud`)
- `m0` até `m19` — troca direta de expressão (`m7` = Fogo, `m8` = Equalizador, `m19` = Show 22s *Agora eu Entendi!*)
- `n` — próxima expressão | `b` — piscar | `s` — choque elétrico na antena
- `r` — tocar frase aleatória do SD | `a` — testar falante | `v0..100` — ajustar volume
- `sd` — remontar e listar arquivos do MicroSD | `d` — diagnóstico completo SD + MAX98357A
- `t` — leitura ao vivo da antena touch | `c` — recalibrar baseline do touch (`GPIO 32`)
- `i` — retorna JSON com FPS, RAM livre, humor atual, status SD/I2S e leitura do touch

---

## 📁 Estrutura do Repositório

```text
Esp32-Bender-Bot/
├── BenderEyes/
│   ├── BenderEyes.ino    # Loop Dual-Core FreeRTOS, Física Viva v3.0, Show Eureka, Wi-Fi AP/STA, SD Upload & OTA
│   ├── config.h          # Pinagem completa (GC9A01, MAX98357A, MicroSD HSPI, Antena Touch)
│   ├── bender_state.h    # Presets das 20 expressões, estado de áudio e física orgânica de olhos
│   ├── audio_sd.h        # Motor I2S DMA + MicroSD WAV multi-frase aleatória + Auto-Mute + Upload/Delete + Synth
│   ├── eye_renderer.h    # Motor gráfico 240x240 Dual-CS Turbo (60 FPS clássico / 25-35 FPS FX + EQ reativo)
│   └── web_ui.h          # Painel web mobile offline com conversor MP3->WAV no navegador, Gerenciador SD e OTA
├── pcb/
│   ├── Bender_PCB_MAX98357A_SD_*.*          # PCB v2: MAX98357A + MicroSD + Antena Touch (A4 1:1, PNG, SVG, Guia)
│   └── Bender_PCB_Toner_Transfer_A4_1x1.*   # PCB v1: DFPlayer Mini + TTP223 (A4 1:1, PNG, SVG, Guia)
├── tools/
│   └── converter_mp3_para_wav.ps1           # Conversor nativo Windows MP3 -> WAV 22050Hz 16-bit + cópia p/ SD
├── Converter_MP3_para_WAV.bat               # Atalho 1-clique / arrastar-e-soltar para converter áudios
├── audios_mp3/LEIA_ME_NOMES.txt             # Guia completo de nomes dos 20 modos para múltiplas frases aleatórias
├── docs/
│   ├── index.html            # Simulador interativo dos olhos (pronto para GitHub Pages)
│   └── bender_eyes_demo.gif  # Animação dos olhos exibida no topo do README
├── .gitignore
└── README.md
```

---

## 🗺️ Próximos Passos / Roadmap
- [x] Áudio real via **I2S MAX98357A + MicroSD** com múltiplas frases aleatórias, Auto-Mute, Equalizador reativo e Show sincronizado
- [x] Upload e exclusão de áudios no cartão SD direto pelo **Wi-Fi** (com conversão MP3→WAV offline no navegador) + **OTA sem fio**
- [x] **20 expressões** + física natural de olhos (acompanhamento de pálpebras, micro-expressões e reação à voz)
- [ ] Adicionar fita LED RGB **WS2812B** (`GPIO 33`) atrás da grade da boca sincronizada com a voz (`audioLiveLevel`)
- [ ] Integração com sensor de presença para acordar o Bender automaticamente

---

## 🙏 Créditos
- Modelo 3D original: **MARE COSCI** (`@carlosdelolmo3d`) & **PrintsNCode** (MakerWorld).
- Firmware customizado em C++/ESP32, animações procedurais (Fogo, Equalizador, Física de Olhar, Painel Web) e Simulador Web desenvolvidos neste repositório.
