# (Vita) gCharacters[SlotOfId(...)] -> HG_CHAR(...): se a personagem nao existe (0xFF), um objeto vazio
import sys
s = open(sys.argv[1]).read()
out = []; i = 0; key = "gCharacters["
while True:
    j = s.find(key, i)
    if j < 0: out.append(s[i:]); break
    k = j + len(key); depth = 1
    while depth:
        c = s[k]; depth += (c == '[') - (c == ']'); k += 1
    inner = s[j+len(key):k-1]
    out.append(s[i:j])
    out.append("HG_CHAR(%s)" % inner if "SlotOfId" in inner else s[j:k])
    i = k
res = "".join(out)
# (Vita) o PS2 chama esta funcao (pela tabela do submenu) as vezes sem o 2o argumento (lixo no registro):
# la o lixo era cortado em 8 bits dentro da funcao; aqui, slot fora de 0..3 = vazio
res = res.replace("s32 Items_Equipped(u8 *items, u8 slot) {\n", "s32 Items_Equipped(u8 *items, u8 slot_) {\n    u32 slot;\n\n    __asm__(\"and %0, %1, #255\" : \"=r\"(slot) : \"r\"(slot_));\n    if (slot > 3) {\n        return -1;\n    }\n")
open(sys.argv[2], "w").write(res)
