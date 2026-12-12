#!/bin/sh
# Haunting Ground (OpenHuey) -> PS Vita. Saida: out/hg.vpk
set -e
export VITASDK=/home/claude/vitasdk; export PATH=$VITASDK/bin:$PATH
OH=/tmp/oh/OpenHuey; V=/tmp/oh/vita; O=$V/obj; OUT=$V/out/rel
mkdir -p $O/game $O/plat $OUT
CF="-O2 -marm -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -fsigned-char -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -Wno-int-conversion -Wno-incompatible-pointer-types -Wno-implicit-function-declaration -DHG_NATIVE -DHG_DEFAULT_DATA=\"ux0:data/hg\" -I$V -I$OH/include -I$OH/src -I$OH/src/game -I$V/platform"
JOBS=$(nproc)
# codigo do jogo (descompilado): so recompila o que mudou
ls $OH/src/game/*.c $OH/src/game/rooms/*.c $OH/src/sdk/*.c | sed "s|^$OH/src/game/model.c$|$V/gamepatch/model.c|; s|^$OH/src/game/room.c$|$V/gamepatch/room.c|" > $O/game.list
# float -> unsigned: no ARM o vcvt.u32 satura negativos em 0; no PS2 (e no x86 do port de PC) o valor
# negativo "da a volta" (ex.: -1.0 -> 0xFFFF num u16). Troca por vcvt.s32, que faz como o PS2.
mkdir -p $O/patchinc/game/rooms; python3 -I $V/tools/safechar.py $OH/src/game/rooms/rooms.h $O/patchinc/game/rooms/rooms.h
cat > $O/cc_game.sh <<'EOS'
#!/bin/sh
f=$1; o=$2; shift 2
X=""
# (Vita) so o codigo de desenho do PC (pele/luz dos modelos, cenario): -O3 e matematica vetorial (NEON)
case $f in */model.c|*/room.c) X="-O3 -fno-math-errno";; esac
# (Vita) personagem que nao existe (0xFF) vira um objeto vazio em vez de crash
if grep -q "gCharacters\[[^]]*SlotOfId\|^s32 Items_Equipped(u8" $f; then python3 -I /tmp/oh/vita/tools/safechar.py $f $o.c; X="$X -I$(dirname $f)"; f=$o.c; fi
arm-vita-eabi-gcc "$@" $X -iquote /tmp/oh/vita/obj/patchinc -I/tmp/oh/OpenHuey/src/game/rooms -include /tmp/oh/vita/src/hgsafe.h -S $f -o $o.s || exit 255
rm -f $o.c
sed -i 's/vcvt\.u32\.f\(32\|64\)/vcvt.s32.f\1/g' $o.s
arm-vita-eabi-gcc "$@" -c $o.s -o $o || exit 255
rm -f $o.s
EOS
chmod +x $O/cc_game.sh
xargs -P $JOBS -I{} sh -c 'f={}; o='$O'/game/$(echo $f | sed "s|'$OH'/src/||; s|'$V'/gamepatch/|game/|; s|/|_|g; s|\.c$|.o|"); if [ ! -f $o ] || [ $f -nt $o ] || [ '$O'/cc_game.sh -nt $o ]; then '$O'/cc_game.sh $f $o '"$CF"' -w || exit 255; fi' < $O/game.list
# dados gerados, thunks, stubs
sed 's/@object/%object/' $OH/native/data/group1.c > $O/group1.c
[ -f $O/group1.o ] || arm-vita-eabi-gcc $CF -w -I$OH/native/data -c $O/group1.c -o $O/group1.o
[ -f $O/stubs.o ] || arm-vita-eabi-gcc $CF -w -c /tmp/ohgen/stubs.c -o $O/stubs.o
arm-vita-eabi-gcc $CF -w -c /tmp/ohgen_strip/slus.c -o $O/slus_gen_rel.o
arm-vita-eabi-as -mcpu=cortex-a9 $V/gen/thunks_arm.S -o $O/thunks.o
DATA=""
for d in sinit_ctors.data sinit_data.data 2AC800.data 34AD80.rodata 37B280.bss; do
  [ -f $O/rel_$d.o ] || arm-vita-eabi-as -mcpu=cortex-a9 $V/gen_rel/data/$d.S -o $O/rel_$d.o 2>/dev/null
  DATA="$DATA $O/rel_$d.o"
done
# plataforma (OpenHuey) + Vita
PLAT=""
for f in $V/platform/*.c; do
  b=$(basename $f .c)
  case $b in input|snd_mix|video|glr) continue;; esac
  X=""; [ $b = main ] && X="-Dmain=hg_main"
  $O/cc_game.sh $f $O/plat/$b.o $CF -Wall -Wno-unused-function -Wno-unused-variable $X
  PLAT="$PLAT $O/plat/$b.o"
done
for f in $V/src/*.c; do
  b=$(basename $f .c)
  arm-vita-eabi-gcc $CF -Wall -Wno-unused-function -I$V/src -I/home/claude/src/ffinst/include -c $f -o $O/plat/v_$b.o
  PLAT="$PLAT $O/plat/v_$b.o"
done
# (Vita) folga entre codigo e dados para o vita-elf-create: tenta tamanhos maiores se faltar espaco
PADOK=0
for PAD in 8192 10240 12288 14336 16384 20480 24576; do
  printf '.section .text.zzpad,"ax",%%progbits\n.space %d\n' $PAD > $O/pad.S
  arm-vita-eabi-as -mcpu=cortex-a9 $O/pad.S -o $O/pad.o
  arm-vita-eabi-g++ -Wl,-q -Wl,--wrap=RoomMesh_Draw -Wl,--wrap=PlacedMesh_Draw -Wl,--wrap=gl_gfm_part -Wl,--wrap=glr_strip -o $OUT/hg.elf $DATA $O/stubs.o $O/thunks.o $O/slus_gen_rel.o $O/game/*.o $PLAT $O/group1.o $O/pad.o \
    -L/home/claude/src/ffinst/lib -lavcodec -lavutil -lvitaGL -lvitashark -lSceShaccCg_stub -lmathneon -lSceKernelDmacMgr_stub -lSceGxm_stub -lSceDisplay_stub \
    -lSceCtrl_stub -lSceTouch_stub -lSceAudio_stub -lScePower_stub -lSceAppMgr_stub -lSceAppUtil_stub -lSceCommonDialog_stub -lSceSysmodule_stub -lSceIme_stub -lstdc++ -lm -lc
  if vita-elf-create $OUT/hg.elf $OUT/hg.velf >/dev/null 2>&1; then PADOK=1; break; fi
done
[ $PADOK = 1 ] || { echo "ERRO vita-elf-create"; exit 1; }
vita-make-fself -s -c $OUT/hg.velf $OUT/eboot.bin
vita-mksfoex -s TITLE_ID=HGRD00001 -d ATTRIBUTE2=12 "Haunting Ground" $OUT/param.sfo
vita-pack-vpk -s $OUT/param.sfo -b $OUT/eboot.bin -a $V/sce_sys/icon0.png=sce_sys/icon0.png -a $V/sce_sys/pic0.png=sce_sys/pic0.png -a $V/sce_sys/livearea/contents/bg.png=sce_sys/livearea/contents/bg.png -a $V/sce_sys/livearea/contents/startup.png=sce_sys/livearea/contents/startup.png -a $V/sce_sys/livearea/contents/template.xml=sce_sys/livearea/contents/template.xml -a $V/sce_sys/manual/001.png=sce_sys/manual/001.png $OUT/hg.vpk >/dev/null
ls -la $OUT/hg.vpk
