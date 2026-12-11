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

- **11 Expressões e Modos Procedurais (240×240 RGB565):**
  1. 😒 **Entediado (Clássico)** — esclera amarelo-creme com sombreamento 3D esférico, pupila quadrada preta, pálpebra cartoon com contorno e sombra projetada
  2. 🤨 **Desconfiado** — *squint* estreito assimétrico entre os dois olhos
  3. 😠 **Bravo** — pálpebras inclinadas (`\ /`), esclera avermelhada e micro-tremor
  4. 🍺 **Bêbado** — olhos com veias vermelhas, pálpebras pesadas assimétricas e pupilas desalinhadas
  5. 🤑 **Dinheiro (`$`)** — cifrões verdes pulsando
  6. 🌀 **Hipnotizado** — espiral psicodélica estilo *Hypnotoad* girando em tempo real nos dois olhos
  7. 🔴 **Kill All Humans** — modo scanner Exterminador com mira e radar HUD
  8. 🔥 **Fogo / Charuto** — simulação celular de chamas (*Doom fire*) refletida nos dois olhos + reflexo cintilando na pupila
  9. 🎵 **Música / Equalizador** — 10 barras de espectro neon estéreo com *peak-hold*, anel de grave pulsante e ajuste de **BPM (70–180)**
  10. 😱 **Assustado** — olhos arregalados 100% abertos com pupila minúscula tremendo
  11. 😴 **Dormindo** — pálpebras fechadas com respiração suave e `"Zzz"` flutuando
- **Física Orgânica de Olhar:**
  - Movimentos sacádicos com física de mola (*spring-damped*) e micro-oscilação
  - Piscada assimétrica natural (fecha rápido ~55 ms, abre suave ~130 ms) + piscada dupla ocasional
  - Olhos independentes (convergência sutil e expressões assimétricas)
- **⚡ Sensor Touch TTP223 (`GPIO 32` — Interrupção de Hardware):**
  - **Toque rápido:** avança para a próxima expressão (cicla todas as 11 animações sem precisar do celular!)
  - **Segurar (~0,85s):** dispara estática elétrica + raio nos olhos e entra em modo **Bravo**
  - Leitura via interrupção de hardware (`IRAM_ATTR`), nunca perde toques rápidos mesmo durante requisições Wi-Fi
  - Configurável pelo painel web (ação do toque e polaridade ativo-HIGH / ativo-LOW)
- **📱 Painel Web Mobile 100% Offline:**
  - Sobe ponto de acesso próprio **`Bender-WiFi`** (senha `bender123`, IP `http://192.168.4.1` + `http://bender.local` + Portal Cativo)
  - Opção para salvar o **Wi-Fi da casa** na Flash (NVS), mantendo o AP como reserva
  - Troca de expressões, **pad táctil para guiar o olhar ao vivo**, **Auto-Humor**, **BPM**, modo do TTP223, chave **Turbo 40 MHz / Seguro 24 MHz** e ajuste independente de **rotação (`0°/90°/180°/270°`)**, **inversão de cor IPS** e **troca Esq/Dir** salvos na Flash
- **Motor Gráfico v2.0 Turbo (Dual-Core FreeRTOS, zero bibliotecas externas!):**
  - **Core 1:** física dos olhos + renderização pré-swapped (`SPI.writeBytes` a `40 MHz`) com recorte circular e *dirty-strip skipping* — **~55–60 FPS** nas expressões clássicas!
  - **Core 0:** servidor Web Wi-Fi, portal cativo, leitura do TTP223 com debounce e comandos Serial
- **🔊 Hooks Prontos para Áudio:** pinos e ganchos preparados em `config.h` e `bender_state.h` para plugar **DFPlayer Mini (MP3/microSD)** ou **amplificador I2S MAX98357A**.

---

## 🛠️ Lista de Componentes (Hardware)

| Componente | Quantidade | Observação |
| :--- | :---: | :--- |
| **ESP32 DevKit v1** (30 ou 38 pinos) | 1 | Dual-Core 240 MHz (ESP32-WROOM-32) |
| **Display TFT Redondo 1.28" GC9A01** (`240×240` SPI) | 2 | Encaixe exato no `Screen_Mount` (`Ø 32,5 mm`) |
| **Jumpers / Fios curtos (< 15 cm)** | ~15 | Fios curtos garantem sinal SPI limpo |
| **Módulo Sensor Touch TTP223** | 1 | `VCC`→`3V3`, `GND`→`GND`, `I/O`→`GPIO 32` |
| **DFPlayer Mini** ou **MAX98357A + Falante 3W** *(futuro)* | 1 | Expansão de voz/frases do Bender |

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

| Periférico | Pino no Módulo | Pino no ESP32 | Status |
| :--- | :--- | :--- | :--- |
| **Sensor Touch TTP223** | `I/O` (`VCC` em `3V3`, `GND` em `GND`) | **`GPIO 32`** | Toque: próximo / Segurar: choque |
| **DFPlayer Mini** *(Opção A)* | `TX` / `RX` *(resistor 1 kΩ no RX)* | **`GPIO 16`** / **`GPIO 17`** | Preparado em `config.h` |
| **I2S MAX98357A** *(Opção B)* | `BCLK` / `LRC` / `DIN` | **`GPIO 26`** / **`25`** / **`27`** | Preparado em `config.h` |

---

## 🧪 PCB Caseira (Face Simples — Fenolite & Percloreto de Ferro)

Placa **100% face simples (1 camada de cobre)** desenhada em formato **redondo `Ø 82 mm`** para encaixar direto dentro da cabeça oca do Bender (`~90 mm` interno), com a porta USB-C voltada para o recorte traseiro e os conectores dos 2 displays na **ordem exata dos módulos GC9A01 (`GND, VCC, SCL, SDA, RES, DC, CS, BLK`)** — permitindo ligar cada tela com um **cabo flat DuPont de 8 vias reto, sem cruzar nenhum fio!**

<p align="center">
  <img src="pcb/Bender_PCB_Assembly_Guide.png" alt="Guia de Montagem da PCB Caseira ESP32 Bender Bot (Ø 82 mm)" width="460" />
</p>

### Arquivos prontos para corrosão caseira (`pcb/`)
- 📄 **[`pcb/Bender_PCB_Toner_Transfer_A4_1x1.pdf`](pcb/Bender_PCB_Toner_Transfer_A4_1x1.pdf)** — Folha **A4 em escala exata 1:1** pronta para imprimir em impressora a laser (contém **2 cópias espelhadas** do cobre, **régua de conferência de `100 mm`** e o **guia de montagem 1:1** para apoiar o ESP32 e o DFPlayer sobre o papel antes de corroer)
- 🖼️ **[`pcb/Bender_PCB_Copper_Mirrored_600DPI.png`](pcb/Bender_PCB_Copper_Mirrored_600DPI.png)** — Máscara de cobre espelhada em **600 DPI** (preto puro)
- 📐 **[`pcb/Bender_PCB_Toner_Mirrored.svg`](pcb/Bender_PCB_Toner_Mirrored.svg)** — Arte vetorial editável (Inkscape / Corel / KiCad)
- 🧭 **[`pcb/Bender_PCB_Assembly_Guide.png`](pcb/Bender_PCB_Assembly_Guide.png)** — Guia colorido de montagem (vista superior / lado dos componentes)

### Especificações amigáveis para confecção em casa
- **Dimensão:** disco `Ø 82 mm` com 4 furos de fixação **M3 (`Ø 3,2 mm`)**
- **Regras de corrosão:** trilhas grossas (`0,95 mm` sinais / `1,40 mm` energia `3V3`/`5V`/falante), ilhas largas (`1,95–2,50 mm`) com furos-guia centrais (`0,9 mm`), folga mínima verificada por DRC de **`0,59 mm`** (`0,75 mm` para o plano `GND`) e **plano de terra (`GND`) preenchido** (todos os 9 pads `GND` na mesma malha contínua — economiza ~70% de percloreto de ferro e blinda o barramento SPI de 40 MHz)
- **Pinagem direta das telas (`J1` Olho Esq `D5` e `J2` Olho Dir `D4`):** ordem física exata **`BLK, CS, DC, RES, SDA, SCL, VCC, GND`** (cabo flat reto saindo da traseira do GC9A01 sem cruzar fios!)
- **Apenas 1 jumper reto `JP1 (BLK)` (`7,62 mm`):** um pedacinho de terminal cortado do resistor `R1` (ou um resistor de `47–100 Ω` opcional) ligando `3V3 → BLK` (backlight); **todas as outras trilhas (`VCC`, `GND`, SPI, `TTP223`, `DFPlayer`, `5V`, falante) têm zero jumpers!**
- **Componentes na placa:** ESP32 DevKit v1 (30 pinos USB-C, espaçamento `25,4 mm`), `J1`/`J2` (2× GC9A01), `J3` (TTP223 em `GPIO 32`), soquete **DFPlayer Mini** + `R1` (`1 kΩ`), `J4` (Falante passo `5,08 mm`), `C1` (`100 µF` eletrolítico `5V`), `C2` (`100 nF` cerâmico `3V3`) e `JP1` (`BLK`)
- **Dica de impressão:** imprimir o PDF sempre em **100% / Tamanho Real** (nunca *"Ajustar à página"*), conferir se a régua mede exatamente **`100 mm`** e posicionar o ESP32 físico sobre o guia 1:1 antes de passar o ferro!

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
arduino-cli compile --upload -p COM25 --fqbn esp32:esp32:esp32 .\BenderEyes
```

### Comandos pelo Monitor Serial (`115200 baud`)
- `m0` até `m10` — troca direta de expressão (`m7` = Fogo/Charuto, `m8` = Equalizador)
- `b` — piscar
- `s` — simular toque/choque na antena
- `c` — recalibrar baseline do sensor touch (`GPIO 32`)
- `i` — retorna JSON com FPS, RAM livre, humor atual e leitura do touch

---

## 📁 Estrutura do Repositório

```text
Esp32-Bender-Bot/
├── BenderEyes/
│   ├── BenderEyes.ino    # Loop Dual-Core FreeRTOS, Wi-Fi AP/STA, Captive Portal, Touch, Serial
│   ├── config.h          # Pinagem completa, SPI e flags de áudio (DFPlayer / I2S)
│   ├── bender_state.h    # Presets das 11 expressões e física de sacadas/mola
│   ├── eye_renderer.h    # Motor gráfico 240x240 em faixas (SPI nativo + GC9A01 + LUT polar + Fogo + EQ)
│   └── web_ui.h          # Painel de controle web mobile embarcado em PROGMEM
├── docs/
│   ├── index.html            # Simulador interativo dos olhos (pronto para GitHub Pages)
│   └── bender_eyes_demo.gif  # Animação dos olhos exibida no topo do README
├── pcb/
│   ├── Bender_PCB_Toner_Transfer_A4_1x1.pdf  # Folha A4 1:1 (2x cobre espelhado + régua 100mm + guia 1:1)
│   ├── Bender_PCB_Copper_Mirrored_600DPI.png # Máscara de cobre espelhada em 600 DPI
│   ├── Bender_PCB_Toner_Mirrored.svg         # Arte vetorial espelhada
│   └── Bender_PCB_Assembly_Guide.png         # Guia colorido de montagem (vista superior)
├── .gitignore
└── README.md
```

---

## 🗺️ Próximos Passos / Roadmap
- [ ] Ativar frases icônicas do Bender via **DFPlayer Mini** ou **I2S MAX98357A** sincronizadas com as expressões e toque na antena
- [ ] Modificar STL da antena (`Aerial` + `Aerial_sphere`) com canal interno `Ø 3,5 mm` para passagem limpa do fio do touch capacitivo
- [ ] Adicionar LEDs na grade da boca sincronizados com a fala e/ou charuto com brasa em PWM
- [ ] Integração com sensor de presença para acordar o Bender automaticamente

---

## 🙏 Créditos
- Modelo 3D original: **MARE COSCI** (`@carlosdelolmo3d`) & **PrintsNCode** (MakerWorld).
- Firmware customizado em C++/ESP32, animações procedurais (Fogo, Equalizador, Física de Olhar, Painel Web) e Simulador Web desenvolvidos neste repositório.
