/* (Vita) gCharacters[x] com x = 0xFF (personagem ausente): devolve um objeto vazio em vez de cair */
void *hg_char_at(unsigned i);
#define HG_CHAR(i) ((__typeof__(gCharacters[0]))hg_char_at((unsigned)(i)))
