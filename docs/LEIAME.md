> Medições históricas do SoC anterior; os números atuais estão no README e na página da extensão.

# Xphasorh: resumo em português

O Xphasorh ("Xphasor-H") é uma extensão RISC-V para a entrada de sinais da proteção diferencial
de transformadores. Uma instrução por canal e por amostra atualiza, de forma exata, os fasores
de um ciclo de três ordens harmônicas: por padrão a fundamental, a 2ª harmônica (corrente de
energização, *inrush*) e a 5ª harmônica (sobre-excitação). Com isso, um núcleo pequeno avalia o
elemento diferencial com restrição harmônica com poucas leituras e comparações inteiras.

É irmão do Xphasor (sincrofasores), não uma versão ampliada: o Xphasor calcula uma ordem com a
janela de dois ciclos da PMU; o Xphasorh calcula três ordens com a janela de um ciclo do relé.

## Instruções

CUSTOM-0, `funct7 = 0000011`.

- `phh.push rd, rs1, rs2`: amostra `rs1` do canal `rs2`; atualiza as três DFTs deslizantes exatas;
  devolve a amostra que saiu da janela.
- `phh.tick rd`: fim do período de amostragem.
- `phh.rd rd, rs1, rs2`: lê um fasor (48 bits, parte baixa ou alta, real ou imaginária) ou uma
  palavra de informação.
- `phh.sync rd, rs1`: define as três ordens (0 = 1, 2, 5) e zera o estado.

Detalhes em `docs/spec.md`.

## Resultados

Medido no NEORV32 v1.13.8.2 em simulação (GHDL), relé de transformador de 2 enrolamentos
(6 correntes de terminal, 3 correntes diferenciais com fundamental, 2ª e 5ª), 80 amostras por ciclo:

| | ciclos por amostra | CPU a 60 Hz, 100 MHz |
|---|---:|---:|
| C puro (15 DFTs deslizantes exatas) | 3.095 | 14,9 % |
| **Xphasorh** | **354** | **1,7 %** |

Essa conta mede só o laço por amostra. A chamada inteira, medida no servidor da ExtenSilica, fica
**3,7× mais rápida** em tempo. Com a avaliação da restrição 8 vezes por ciclo (1,95 % nos
dois casos), o total cai de 16,8 % para 3,6 %. Antes do hardware existir, estimamos cerca de
286 ciclos por amostra; o valor medido é 354, porque as correntes diferenciais e o laço continuam em software.

Área (ECP5, dentro do SoC NEORV32): +996 LUT4, +1.123 FF, +5 blocos de RAM, +6 multiplicadores;
frequência máxima de 78–82 MHz contra 81–83 MHz sem a extensão.

## Verificação

- Modelo de referência em Python, bit a bit, com autoverificações (inclusive contra a DFT direta).
- RTL: 5.227 + 707 vetores em duas configurações; 6 codificações reservadas rejeitadas;
  8 defeitos plantados no RTL, todos detectados.
- NEORV32: 917 verificações, 0 erros; a demonstração do relé (energização, falta interna,
  sobre-excitação) sai idêntica no processador e no modelo de software.

## Limites

- Só simulação e síntese: nada foi medido em placa FPGA ou em silício, e não há medida de consumo.
- Com amostragem fixa e frequência longe de 60 Hz, a janela de um ciclo vaza: até 7 % de 2ª
  harmônica falsa a 57 ou 63 Hz. Relés reais acompanham a frequência; isso fica fora da unidade.
- O método (restrição harmônica, DFT de um ciclo) é clássico. A novidade é só a forma de instrução
  de processador, uma evolução do Xphasor.
- Não é um relé e não dá ajustes de proteção: os 15 % e 35 % da demonstração são valores ilustrativos.
