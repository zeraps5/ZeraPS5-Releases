# libSceAgc: registradores a partir de fontes públicas

Estado da b1238. O ZeraPS5 usa a AGC integrada se a biblioteca externa estiver ausente
e a HLE cobrir todos os imports estáticos do jogo. O argumento de teste
`--hle libSceAgc` seleciona a AGC integrada. Os padrões de registradores são públicos.

## O que mudou

O build padrão do HLE (`src/hle/lib_agc.c`) não inclui mais `agc_regdefs.inc` (gerado do `libSceAgc.sprx`
do console) nem usa endereços do módulo como índice. Tudo isso passou para `src/hle/agc_regdefs_public.c`:

- tabelas `{registrador, valor}` de contexto, shader e uconfig, cada linha com a origem do valor;
- os registradores que a biblioteca procura pelo nome, por um id simbólico (`AGC_N_...`);
- a imagem que o jogo percorre (descritor de 0x40 bytes, listas de ponteiros, tabela de hashes de 12 bytes);
- oito shaders internos nossos, mínimos (um `S_ENDPGM`);
- um diagnóstico dos hashes de nome que o jogo pede e que a imagem **não responde**, com o motivo.

## Fontes e licenças

| Fonte | Uso | Licença e aviso (copiado do cabeçalho do arquivo) |
|---|---|---|
| Linux `drivers/gpu/drm/amd/amdgpu/clearstate_gfx10.h` | valores de contexto que o CLEAR_STATE carrega (614 registradores) | MIT/X11, Copyright 2019 Advanced Micro Devices, Inc. |
| Linux `drivers/gpu/drm/amd/include/asic_reg/gc/gc_10_3_0_offset.h`, `gc_10_3_0_sh_mask.h` | números dos registradores e máscaras de campo | MIT/X11, Copyright (C) 2019 Advanced Micro Devices, Inc. |
| Linux `amdgpu/nvd.h`, `amdgpu/gfx_v10_0.c` | só consulta: bases dos espaços (contexto 0xA000, shader 0x2C00, uconfig 0xC000); nenhum texto ou tabela copiado | MIT/X11, Advanced Micro Devices, Inc. |
| Mesa `src/amd/common/ac_cmdbuf.c` (preâmbulo gfx10) | valores de shader e uconfig, fórmulas das máscaras de unidades de computação | MIT, Copyright 2012 Advanced Micro Devices, Inc., Copyright 2024 Valve Corporation |
| Mesa `src/amd/common/ac_shader_util.c` | só consulta (late alloc, que as linhas de GS **não** aplicam) | MIT, Copyright 2012 Advanced Micro Devices, Inc. |
| AMD "RDNA 2 Instruction Set Architecture", seção 13.1.5 (SOPP) | codificação do `S_ENDPGM` (0xBF810000) | documentação pública; só o fato |
| KAGE (PPSA20450) `eboot.bin`, análise estática | hashes que o jogo pede, formato da imagem, cabeçalhos de shader, numeração dos estágios | binário do jogo; só fatos observados |

O aviso MIT/X11 completo está no cabeçalho de `src/hle/agc_regdefs_public.c` e, para o pacote binário, em
`dist/licenses/MIT-amdgpu-mesa.txt` (com uma linha em `dist/CREDITS.txt`). `tools/agc_public/SOURCES.txt`
guarda a URL, a data em que cada fonte foi baixada (2026-12-05; o commit não foi anotado) e a linha de
copyright conferida. A planilha com a URL de cada valor é `tools/agc_public/public_regs.csv`;
`tools/agc_public/gen_cx_table.py` gera `src/hle/agc_regdefs_public_cx.inc` a partir dela. Nada foi lido do
`libSceAgc.sprx`, de `system/`, dos valores de `agc_regdefs.inc` nem das tabelas despejadas dos concorrentes.

`ac_gpu_info.c` (Mesa) **não** foi arquivado e não pôde ser lido na conferência; nenhuma linha o cita mais.

## Conjuntos

| Conjunto | Contexto | Shader | Uconfig | 4ª tabela |
|---|---|---|---|---|
| `sceAgcGetRegisterDefaults2` | 615: 614 do CLEAR_STATE + `PA_CL_VRS_CNTL` (0x212, só existe no gfx10.3, valor 0) | 41: endereços de programa e RSRC1/2 por estágio, `COMPUTE_RESOURCE_LIMITS` e `COMPUTE_TMPRING_SIZE` (0, escritos depois); `SPI_SHADER_REQ_CTRL_*`, `*_USER_ACCUM_*`, `COMPUTE_DISPATCH_TUNNEL` (preâmbulo Mesa) | 10: preâmbulo Mesa + `VGT_PRIMITIVE_TYPE` | vazia |
| `...Internal` | vazia | 11: `SPI_SHADER_PGM_RSRC3/4_*` e `COMPUTE_STATIC_THREAD_MGMT_SE0..3` | vazia | vazia |

Origem de cada linha (`agc_pub_src`): `CLEAR_STATE` (kernel), `MESA_PREAMBLE` (constante do preâmbulo),
`WRITTEN_LATER` (só o número é público; valor 0 porque shader, draw, dispatch ou a biblioteca grava antes do
uso) e `MESA_DERIVED` (**hipótese**: fórmula do Mesa com entradas que o console não publica).

Hipóteses marcadas `MESA_DERIVED` no conjunto Internal:

- A lista de registradores é a dos `CU_EN` que o preâmbulo gfx10 do Mesa grava; não vem da biblioteca.
- Todas as unidades de computação habilitadas (`CU_EN` todo em 1). O Mesa usa a contagem do chip
  (`ac_gfx103_get_cu_mask_ps`, `spi_cu_en`), que o console não publica. Vale para `RSRC3/RSRC4_PS` também.
- **Dois shader engines**: `COMPUTE_STATIC_THREAD_MGMT_SE0/SE1 = 0xFFFFFFFF`, `SE2/SE3 = 0` (regra
  `i < max_se` do Mesa; é o que a planilha já registrava). A primeira versão usava 0xFFFFFFFF nos quatro;
  foi trocada porque essa escolha não tinha fonte. A contagem real fica para o teste em jogo.
- GS sem late alloc: `RSRC3_GS = 0x003FFFFF`, `RSRC4_GS = 0x0000FFFF`.

Tipos de fila 11 ou mais recebem `DB_EQAA.HIGH_QUALITY_INTERSECTIONS` (bit 16), como antes. As famílias por
chip e os valores de PS5 Pro da biblioteca do console **não** foram reproduzidos: há uma família só. A
divisão entre os dois conjuntos é escolha nossa (o HLE junta os dois); a do console não é pública.

## Registradores com nome

Cada entrada tem **duas** associações, com origens separadas:

1. **papel -> registrador** (coluna "Evidência"): vem só da evidência indicada (jogo ou campos públicos).
2. **hash -> papel**: os valores dos hashes são constantes do jogo, mas *qual hash nomeia qual papel* vem,
   para as entradas do HLE, da tabela que o `lib_agc.c` já tinha, ou seja, da **linhagem do HLE (estudo da
   biblioteca do console)**. Nenhum jogo demonstra esse elo: o KAGE procura esses hashes e nunca lê as cópias.

Regra aplicada: **só entra na imagem o hash cujo uso o próprio jogo demonstra**. Os demais continuam
servindo ao HLE pelo id (o HLE não consulta por hash) e aparecem no diagnóstico marcados com `+`.
Para publicar também os de linhagem do HLE basta compilar com `AGC_PUB_PUBLISH_HLE_LINKS=1`
(`agc_regdefs_public.c`); é uma decisão do dono do projeto e não muda valor nenhum.

| Id | Hash | Registrador | Evidência do registrador | Elo hash -> papel | Na imagem |
|---|---|---|---|---|---|
| `AGC_N_PRIM_UC` | 9ebfab10 | uconfig 0x242 `VGT_PRIMITIVE_TYPE` | derivado: o setter do jogo (eboot 0x3a6b72, via `sceAgcDcbSetUcRegistersIndirect`) troca os 5 bits baixos pelo tipo de primitiva | **jogo** | **sim** |
| `AGC_N_SPI_TMPRING_SIZE` | 9890d9fa | contexto 0x1ba `SPI_TMPRING_SIZE` | derivado: o setter do jogo (eboot 0x3a6443, via `sceAgcDcbSetCxRegistersIndirect`) preenche WAVES (12 bits) e WAVESIZE (13 bits no bit 12); único registrador de contexto com esses campos | **jogo** | **sim** |
| `AGC_N_COMPUTE_TMPRING_SIZE` | dc484f18 | shader 0x218 `COMPUTE_TMPRING_SIZE` | derivado: o mesmo setter no espaço de shader (eboot 0x3a64c3, via `sceAgcDcbSetShRegistersIndirect`) | **jogo** | **sim** |
| `AGC_N_CB_COLOR0` (16 pares) | 38e92c91 | contexto 0x318, 0x31b-0x31f, 0x321, 0x323-0x325, 0x390, 0x398, 0x3a0, 0x3a8, 0x3b0, 0x3b8 (`CB_COLOR0_BASE` .. `CB_COLOR0_ATTRIB3`) | derivado: o setter 0x3a6780 desloca os pares 0-9 em 15 × alvo e 10-15 em 1 × alvo (strides públicos); o construtor 0x3b43a0 preenche cada campo no layout público; sem o bloco o primeiro clear lê 0x18 (eboot 0x149c81c) | **jogo** | **sim** |
| `AGC_N_CB_TARGET_MASK` | 9e5ad592 | contexto 0x08e `CB_TARGET_MASK` | derivado: o setter 0x3a6510 recebe 4 bits por alvo logo após ligar o alvo (0xf no alvo 0, 0xf0000000 no alvo 7) | **jogo** | **sim** |
| `AGC_N_VIEWPORT0` (10 pares) | 7690af6f | contexto 0x10f, 0x111, 0x113, 0x110, 0x112, 0x114, 0x094, 0x095, 0x0b4, 0x0b5 (escalas, deslocamentos, scissor TL/BR e ZMIN/ZMAX do viewport 0) | derivado: o setter 0x3a7e20 desloca os pares 0-5 em 6 × viewport e 6-9 em 2 × viewport; o construtor 0x3ba160 grava 0,5·w, −0,5·h, 1,0, x + w/2, y + h/2, 0 e o retângulo de 15 bits | **jogo** | **sim** |
| `AGC_N_CB_BLEND0` | ef550356 | contexto 0x1e0 `CB_BLEND0_CONTROL` | derivado: o setter 0x3a65c0 soma o índice do alvo (0-7) ao registrador e grava fatores e funções de blend | **jogo** | **sim** |
| `AGC_N_CB_BLEND0_FIRST` | a6d12629 | contexto 0x1e0 `CB_BLEND0_CONTROL` (alvo 0) | derivado, Little Nightmares (eboot 0xff23b1..0xff2635): o construtor de blend preenche 8 pares seguidos, o primeiro com esta cópia e os alvos 1-7 com a de ef550356 + índice; todos recebem os mesmos campos de blend (fatores, funções, 0x60000000 = SEPARATE_ALPHA_BLEND + ENABLE) | **jogo** (LN1) | **sim** |
| `AGC_N_CB_COLOR_CONTROL` | e24f806d | contexto 0x202 `CB_COLOR_CONTROL` | derivado, Little Nightmares (eboot 0xff2676..0xff26aa): valor & 0xff00ff8f + 0xcc0000 (ROP3 = 0xCC, cópia) + 0x10 (MODE = 1, normal) quando algum alvo é escrito; KAGE 0x3a66db usa a mesma máscara | **jogo** | **sim** |
| `AGC_N_SAMPLE_LOCS` | 569f7444 | contexto 0x2fe `PA_SC_AA_SAMPLE_LOCS_PIXEL_X0Y0_0` (o jogo gera 0x2fe..0x30d) | derivado, KAGE 0x3a8b00/0x3a8bc0: o construtor de multiamostragem transforma o par em 16 registradores seguidos (reg + 0..15) com 64 posições de 4 bits (0x3a8d30 converte float em X/Y de 4 bits) | **jogo** | **sim** |
| `AGC_N_PGM_STAGE0` (compute) | c918df3e | 0x20c/0x20d `COMPUTE_PGM_LO/HI` | jogo: os 482 cabeçalhos de estágio 0 do eboot trazem esse par | linhagem do HLE | não |
| `AGC_N_PGM_STAGE1` (pixel) | c9e01b31 | 0x008/0x009 `SPI_SHADER_PGM_LO/HI_PS` | jogo: os 14 cabeçalhos de estágio 1 | linhagem do HLE | não |
| `AGC_N_PGM_STAGE2` (vértice/geometria fundida) | c9751c9c | 0x0c8/0x0c9 `SPI_SHADER_PGM_LO/HI_ES` | jogo: os 3 cabeçalhos de estágio 2 | linhagem do HLE | não |
| `AGC_N_PGM_STAGE6` (2ª metade de geometria) | c97ef77a | 0x088/0x089 `SPI_SHADER_PGM_LO/HI_GS` | derivado: o cabeçalho de estágio 6 traz 0x0c8 e 0x088; a fusão 4+6 grava o código da 1ª metade em 0x0c8 | linhagem do HLE | não |
| `AGC_N_PS_INPUT_CNTL_0` | 48531062 | contexto 0x191 `SPI_PS_INPUT_CNTL_0` | derivado: 32 registradores seguidos com OFFSET, DEFAULT_VAL e FLAT_SHADE nos bits públicos | linhagem do HLE | não |
| `AGC_N_PRIM_CX` | 5f5a3e7b | contexto 0x29b `VGT_GS_OUT_PRIM_TYPE` | derivado: os 3 bits baixos recebem a classe de saída do tipo de primitiva | linhagem do HLE | não |
| `AGC_N_FUSE_RSRC1_GS` | 5da8bca3 | 0x08a `SPI_SHADER_PGM_RSRC1_GS` | derivado: VGPRS e GS_VGPR_COMP_CNT (bits 29-30); presente nos cabeçalhos 2/4/6 do jogo | linhagem do HLE | não |
| `AGC_N_FUSE_RSRC2_GS` | 57efa0be | 0x08b `SPI_SHADER_PGM_RSRC2_GS` | derivado: USER_SGPR, USER_SGPR_MSB, ES_VGPR_COMP_CNT, OC_LDS_EN, SHARED_VGPR_CNT | linhagem do HLE | não |
| `AGC_N_PGM_STAGE3` (hull fundido) | c92a1ec5 | 0x148 `SPI_SHADER_PGM_LO_LS` | **só analogia** com o estágio 2 | linhagem do HLE | não |
| `AGC_N_PGM_STAGE7` (2ª metade de tesselação) | c927c6b9 | 0x108 `SPI_SHADER_PGM_LO_HS` | **só analogia** com o estágio 6 | linhagem do HLE | não |
| `AGC_N_FUSE_RSRC1_HS` / `RSRC2_HS` | 5ca726d8 / 502363d5 | 0x10a / 0x10b `SPI_SHADER_PGM_RSRC1/2_HS` | **só analogia** com os de GS (o casamento de máscara apoia-se só na lógica do HLE) | linhagem do HLE | não |
| `AGC_N_UC_TAIL` | 4cc673a0 | sem correspondência | oito registradores uconfig que o reset da fila recarrega à parte | linhagem do HLE | não |
| `AGC_N_FUSE_USERDATA_HS` | 0c4a80ef | sem correspondência | só existe em tesselação | linhagem do HLE | não |
| `AGC_N_GS_*` (7 ids) | 60289246, e27f8fe6, 1b1658df, 700e23c3, a7fbef3f, 51a1d306, 6f104b72 | sem correspondência | `sceAgcGetGsOversubscription` (o KAGE não importa); a função agora devolve erro em vez de dois pares 0xFFFFFFFF | linhagem do HLE | não |
| `AGC_N_MEMSET_TAIL_0/1` | 6ac156ef, 6ac15610 | sem correspondência | `sceAgcCbMemsetExclusive` (o KAGE não importa) | linhagem do HLE | não |

Estágios 3 e 7 e os dois registradores de fusão de tesselação só serão confirmados com um jogo que use
tesselação. Quando `sceAgcCreateShader` ou `sceAgcFuseShaderHalves` não acham no shader o registrador de um
papel que é só analogia, o HLE registra uma vez (`LOG_W`) o estágio e **todos os registradores do cabeçalho**:
o primeiro shader de tesselação visto vira a evidência, em vez de um erro mudo (0x8A6C0005).

Numeração de estágios (dos cabeçalhos do jogo): 0 = compute, 1 = pixel, 2 = vértice/primitive shader,
4 = primeira metade de geometria (sem endereço de programa próprio), 6 = segunda metade. 3, 5 e 7
(tesselação) não aparecem no KAGE.

## Shaders internos

Sete "shaders de tabela" (endereços publicados no static buffer 0) e o shader de preenchimento do
`sceAgcCbMemsetExclusive`. Os nossos são cabeçalhos válidos para `sceAgcCreateShader` (magic 0x34333231,
versão 0x18, estágio 0, lista com o par `COMPUTE_PGM_LO/HI`) e código de uma instrução, `S_ENDPGM`.
Nenhuma função que o KAGE importa os executa. Se aparecer um consumidor: os de tabela precisam do kernel
real (finalidade desconhecida); o de preenchimento precisa gravar um valor de 16 bytes num buffer em blocos
de 64 KiB e de uma tabela de user data no cabeçalho (hoje a função devolve 0 e avisa uma vez).

## Diagnóstico (lista de hashes sem resposta)

Dos 160 hashes que o KAGE pede no início (135 em `GetRegisterDefaults2`, 25 em `...Internal`), a imagem
responde **10**. Ficam **150** sem resposta:

- **36 são lidos pelo código do KAGE** (dos 45 usados, estão mapeados 9ebfab10, 9890d9fa, dc484f18, 38e92c91,
  9e5ad592, 7690af6f, ef550356, e24f806d e 569f7444; a6d12629 o KAGE não lê, o Little Nightmares sim);
- 12 têm registrador que o HLE usa pelo id (8 com evidência, 4 só por analogia), mas o elo do hash é
  linhagem do HLE (marcados `+`; nenhum é lido pelo código do KAGE);
- 4 têm **candidato** anotado e **não aplicado**, porque falta a demonstração (marcados `?`).

`sceAgcInit` registra a lista uma vez (`LOG_W`; `*` = lido pelo jogo) e uma linha por candidato lido pelo
jogo. `agc_pub_unmapped()` devolve a lista com o endereço da consulta e de um uso no eboot
(`src/hle/agc_regdefs_public_kage.inc`); `agc_pub_hash_note()` devolve o motivo.

Candidatos (texto completo em `k_candidates`, `agc_regdefs_public.c`):

| Hash | Leitores | Candidato | O que falta |
|---|---|---|---|
| **b2609506** | 168 | shader 0x210 `COMPUTE_DISPATCH_SCRATCH_BASE_LO`: o jogo emite `{reg + 3, valor & ~0x7f \| 7 bits}` com `sceAgcCbSetShRegistersDirect` (eboot 0x437271, 0x43bacb, 0x43d3e6); +3 daria 0x213 `COMPUTE_PGM_RSRC2`; o caminho grava `COMPUTE_USER_DATA_0` (helper 0x3ae230) e segue para `sceAgcDcbDispatchIndirect` (0x43d466). A leitura anterior (PGM_LO de um estágio gráfico) foi descartada | confirmar a leitura de compute no jogo. **Prioridade 1**: enquanto faltar, o jogo grava no registrador de shader 0xFFFFFFFF + 3 = 0x002 |
| 367d63cf | 5 | contexto 0x2f8 `PA_SC_AA_CONFIG` (máscara 0xff8e1ff8) | mostrar que o casamento de máscara é único |
| 918106bb | 2 | par TL/BR de scissor: `PA_SC_WINDOW_SCISSOR` 0x081, `PA_SC_GENERIC_SCISSOR` 0x090 ou `PA_SC_VPORT_SCISSOR_0` 0x094 (mesmo valor padrão nos três) | escolher o registrador |
| 15051fa3 | 2 | contexto 0x201 `DB_EQAA` (o jogo limpa o bit 16) | 20 registradores de contexto têm campo no bit 16 |

## Limitações da AGC integrada

Quando um jogo usa a AGC integrada:

1. 150 dos 160 hashes catalogados no KAGE ficam sem resposta. Um jogo que dependa deles pode falhar ou apresentar defeitos gráficos.
2. `AGC_N_UC_TAIL` sem registrador deixa `uc_tail = 0`: a operação 0x800 sozinha do reset da fila emite
   `LOAD_UCONFIG` com zero pares (não alterado nesta etapa).
3. `sceAgcCbMemsetExclusive` devolve 0: o shader de preenchimento próprio não foi escrito. Antes de liberar
   para outros jogos é preciso escrevê-lo ou fazer o preenchimento no HLE.
4. Os valores por chip e de PS5 Pro (`k_regdefs_patch`) sumiram; há uma família só. Em modo PS5 Pro o
   `new_slot` ainda grava `PA_CL_VRS_CNTL = 0x2400` (a linha 0x212 agora existe na tabela).
5. `sceAgcGetGsOversubscription` devolve erro (0x8A6C0001) em vez de sucesso com pares inválidos.
6. Shaders de tesselação (estágios 3 e 7) dependem de registradores por analogia; um erro agora vem com o
   log descrito acima.

## O que continua aberto

1. **Função de hash dos nomes: não identificada.** Sem ela cada hash é mapeado consumidor a consumidor.
2. Enquanto os 42 hashes lidos pelo jogo não forem resolvidos, **o KAGE não deve abrir corretamente** com o
   build padrão sem a libSceAgc do console. Não foi testado em execução (nem jogo, nem GPU).
3. Valores: o CLEAR_STATE do kernel é o do gfx10.1 (o kernel usa a mesma tabela no 10.3); os padrões que a
   Sony entrega podem diferir (ex.: os que o preâmbulo do Mesa muda no contexto, listados na planilha como
   `mesa_preamble`, não foram aplicados). Das linhas só-gfx10.3 entrou apenas `PA_CL_VRS_CNTL`.
4. Contagem de unidades de computação e de shader engines do console: hipóteses (ver "Conjuntos").
5. Terceiro dword das entradas de hash: o KAGE não lê; o valor do console é desconhecido, gravamos 0.
6. **Linhagem da lógica do HLE.** O `lib_agc.c` foi escrito a partir do estudo da biblioteca; esta branch
   tira os **dados** do console, não reescreve a **lógica**. Continuam no build padrão, sem origem pública:
   a regra "tipo >= 11 liga `DB_EQAA` bit 16" (só o nome do campo é público), o rearranjo da cauda uconfig,
   a constante 0x4bfac do user data do memset, o elo hash -> papel descrito acima e comentários que citam
   endereços do módulo (`module 0x46100`, `0x460ac`, `0x8150`). Limpar esses comentários fica para um commit
   separado; reescrever a lógica é outra tarefa.

## Testes

- `tests/unit/test_agc_regdefs_public.c`: tabelas, imagem percorrida como o jogo e como o HLE, evidências,
  diagnóstico da cobertura dos hashes catalogados, shaders internos.
- `tests/unit/test_agc_init_public.c`: executa o caminho real
  `sceAgcInit_0090 -> named_fill_all -> new_slot -> build_sh_packet -> make_lib_shaders -> first_app_init`
  sem biblioteca do console, depois `GetRegisterDefaults2/Internal`, a busca por hash do jogo,
  `sceAgcCreateShader` nos 8 estágios, o erro do `GetGsOversubscription` e um segundo init.

## Como os quatro registradores do KAGE foram achados (2026-12-05)

Na build com as tabelas do console (`PS5C_AGC_CONSOLE_TABLES=ON`), um diagnóstico local (não incluído)
apagava da tabela de hashes todos os nomes menos uma lista, para o jogo errar a busca como na imagem
pública. Uma bisseção sobre os 170 hashes, rodando o KAGE isolado (`--modules` vazio, sem libSceAgc
externa), mostrou quais faltas mudam o resultado: 38e92c91 (falha em 0x149c81c), 9e5ad592, 7690af6f e
ef550356 (tela preta). Só **quais hashes** saíram desse teste; o registrador de cada um veio do código do
jogo e dos cabeçalhos públicos (tabela acima), sem ler os valores do console.

## Padrões do Mesa no conjunto de contexto

CLEAR_STATE deixa em 0 registradores que desligam a renderização quando o jogo não os grava
(`CB_COLOR_CONTROL` = cor desligada, `PA_CL_VTE_CNTL` = sem transformação de viewport, escalas Z = 0...).
Esses registradores (33 linhas, `CXM` em `agc_regdefs_public_cx.inc`) recebem o valor que o Mesa
(radeonsi/radv, MIT) programa no preâmbulo gfx10 ou para um pipeline neutro, com arquivo, função e linha em
`tools/agc_public/mesa_defaults.csv`. Ficaram de fora os que dependem do chip (`PA_SC_MODE_CNTL_1`,
`PA_SC_BINNER_CNTL_0/1`) e as escalas X/Y do viewport, que não têm padrão público constante.

Resultado: KAGE abre com a AGC integrada, sem libSceAgc externa, e mostra a abertura do jogo.

## Little Nightmares Enhanced Edition (2026-12-05)

O LN1 (PPSA10737 01.004.000) traz `fakelib/libSceAgc.sprx`; os testes da b1238 usam `--hle libSceAgc` para impedir o
carregamento da libSceAgc externa (nenhuma linha "loaded module 'libSceAgc'" no log), e `--modules` numa pasta
vazia. Com os 7 hashes anteriores a tela-título saía com metade de cada passada de tela cheia desenhada (corte
na diagonal). A mesma bisseção, no LN1, mostrou três faltas: e24f806d (a diagonal), 569f7444 (sem ele o jogo
grava os registradores 0x0..0xe, o bloco de profundidade, e a tela fica preta) e a6d12629 (o logo sai em
caixas brancas: o alvo 0 nunca faz blend). Os registradores vieram do código do LN1 e do KAGE (tabela acima)
e os valores do CLEAR_STATE / Mesa (`CB_COLOR_CONTROL` 0x00cc0010). Com os 10 hashes o LN1 mostra a
tela-título e o KAGE segue abrindo.
