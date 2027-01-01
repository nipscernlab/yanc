// ----------------------------------------------------------------------------
// PT/EN messages of vhdlcomp --------------------------------------------------
// ----------------------------------------------------------------------------
// usage:
//   printf(MSG_XXX, args...);   or   fatal(MSG_XXX, args...);  (an error)
// ----------------------------------------------------------------------------

#ifndef VHDL_MESSAGES_H
#define VHDL_MESSAGES_H

// 1 = English (default), 0 = Portuguese
extern int lang_en;

#define M(pt, en) (lang_en ? (en) : (pt))

#define MSG_VHDL_HELP                                                                              \
    M("vhdlcomp %s - o arquivo único de um processador do SAPHO, em VHDL\n"                        \
      "\n"                                                                                         \
      "Uso:\n"                                                                                     \
      "  vhdlcomp [opções] <pasta>/<nome>.v\n"                                                     \
      "\n"                                                                                         \
      "Lê o Verilog que o leancomp escreveu (<nome>_single.v ou <nome>_lean.v) e\n"                \
      "escreve o mesmo circuito em VHDL, em <nome>.vhd na mesma pasta. Só entende\n"               \
      "o Verilog que o YANC gera: o que não conhece é um erro, nunca um palpite.\n"                \
      "\n"                                                                                         \
      "Opções:\n"                                                                                  \
      "  --sarif <arq>    escreve também os erros em <arq>, como dados (SARIF 2.1.0)\n"            \
      "  --lang=en|pt     idioma das mensagens (padrão: en, ou YANC_LANG)\n"                       \
      "  -h, --help       mostra esta ajuda e sai\n"                                               \
      "  -V, --version    mostra a versão e sai\n",                                                \
      "vhdlcomp %s - the single file of a SAPHO processor, in VHDL\n"                              \
      "\n"                                                                                         \
      "Usage:\n"                                                                                   \
      "  vhdlcomp [options] <folder>/<name>.v\n"                                                   \
      "\n"                                                                                         \
      "Reads the Verilog leancomp wrote (<name>_single.v or <name>_lean.v) and\n"                  \
      "writes the same circuit in VHDL, to <name>.vhd in the same folder. It takes\n"              \
      "only the Verilog YANC generates: what it does not know is an error, never a\n"              \
      "guess.\n"                                                                                   \
      "\n"                                                                                         \
      "Options:\n"                                                                                 \
      "  --sarif <file>   also write the errors to <file>, as data (SARIF 2.1.0)\n"                \
      "  --lang=en|pt     message language (default: en, or YANC_LANG)\n"                          \
      "  -h, --help       show this help and exit\n"                                               \
      "  -V, --version    show the version and exit\n")

#define MSG_VHDL_ERR_OPTION                                                                        \
    M("vhdlcomp: opção desconhecida '%s'\n", "vhdlcomp: unknown option '%s'\n")
#define MSG_VHDL_ERR_OPEN M("Erro: não abri %s.\n", "Error: can't open %s.\n")
#define MSG_VHDL_ERR_EXT                                                                           \
    M("Erro: %s não é um arquivo .v nem .sv.\n", "Error: %s is not a .v or .sv file.\n")
#define MSG_VHDL_ERR_SYNTAX                                                                        \
    M("Erro: %s, linha %d: esperava %s e veio '%s'.\n",                                            \
      "Error: %s, line %d: expected %s, found '%s'.\n")
#define MSG_VHDL_ERR_UNSUP                                                                         \
    M("Erro: %s, linha %d: o vhdlcomp não traduz isto: %s.\n",                                     \
      "Error: %s, line %d: vhdlcomp does not translate this: %s.\n")
#define MSG_VHDL_ERR_NAME                                                                          \
    M("Erro: %s, linha %d: '%s' não foi declarado.\n",                                             \
      "Error: %s, line %d: '%s' is not declared.\n")
#define MSG_VHDL_DONE                                                                              \
    M("Circuito em VHDL: %s\n  entidade      %s\n  entidades     %d, geradas de %d módulos\n",     \
      "Circuit in VHDL: %s\n  entity        %s\n  entities      %d, from %d modules\n")

#endif
