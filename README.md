# Haunting Ground — PS Vita (port não oficial, baseado no OpenHuey)

Port experimental (beta) de Haunting Ground (PS2) para o PS Vita, feito sobre o
[OpenHuey](https://github.com/ArnautDaniel/OpenHuey) (GPL-3). **Nenhum dado do jogo vem junto**:
você precisa da sua própria cópia do jogo (versão americana, SLUS-21075).

## O que você precisa (do seu próprio disco)

Copie para `ux0:data/hg/`:

- `DATA.CVM`: o arquivo de dados do disco.
- `SLUS_210.75`: o programa do jogo, da raiz do disco. A build pública não traz os dados do
  executável do PS2; ela os lê desse arquivo ao iniciar.

Depois instale o `.vpk` no Vita (VitaShell).

## Estado

Jogável do início, com problemas conhecidos:

- Algumas salas e efeitos ficam entre 20 e 27 fps.
- Pequenos defeitos visuais, como os cílios.
- O painel FX do lado direito liga e desliga efeitos.

O arquivo `ux0:data/hg/log.txt` ajuda a relatar problemas.

## Compilar

Requer VitaSDK, vitaGL e FFmpeg (libavcodec/libavutil) compilados para o Vita, e uma cópia do
repositório OpenHuey no commit indicado em `OPENHUEY_COMMIT.txt`, com
`openhuey-changes.diff` aplicado.

1. `python3 tools/native_gen.py --strip -o /tmp/ohgen_strip` (no repositório OpenHuey). Isso
   gera os dados sem o conteúdo do jogo.
2. Copie `/tmp/ohgen_strip/data/*.S` para `gen_rel/data/`, trocando `@object`, `@nobits`,
   `@progbits` e `@function` por `%...` (sintaxe ARM).
3. `bash build_rel.sh`. A saída fica em `out/rel/hg.vpk`.

`build.sh` é a versão de desenvolvimento (com os dados embutidos, só para uso pessoal; não
distribua o resultado).

## Licença

GPL-3, como o OpenHuey (veja `LICENSE`). Haunting Ground é © Capcom. Este projeto não tem
relação com a Capcom nem com a Sony.

---

**English (short):** unofficial, beta PS Vita port of Haunting Ground built on OpenHuey (GPL-3).
No game data included. Put your own `DATA.CVM` and `SLUS_210.75` (USA disc) in `ux0:data/hg/`,
then install the VPK.
