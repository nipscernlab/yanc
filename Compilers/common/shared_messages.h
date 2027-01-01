// shared_messages -- what the code shared by the three compilers prints: the
// passes of asm_share.c, which cmmcomp, cppcomp and asmcomp run on an .asm,
// xstr.c's allocation failure and the log of sarif.c. Each text in both
// languages, as CONTRIBUTING.md asks of every message a user sees; MSG_WHY_*
// are the reasons asm_depth gives, which a compiler's own message prints.

#ifndef SHARED_MESSAGES_H
#define SHARED_MESSAGES_H

#include "yanc_lang.h"

#define M(pt, en) (yanc_lang_en ? (en) : (pt))

#define MSG_ERR_OUT_OF_MEMORY M("Erro: memória insuficiente.\n", "Error: out of memory.\n")
#define MSG_ERR_SARIF_WRITE                                                                        \
    M("%s: erro: não foi possível escrever '%s'\n", "%s: error: cannot write '%s'\n")
#define MSG_ERR_SARIF_SOURCE                                                                       \
    M("%s: erro: '%s' é o fonte, e o --sarif escreveria por cima dele\n",                          \
      "%s: error: '%s' is the source, and --sarif would write over it\n")
#define MSG_ERR_SARIF_STOPPED                                                                      \
    M("a compilação parou antes do fim, por um motivo que só está na saída de erro",               \
      "the compilation stopped before the end, for a reason that is only on the standard error")
#define MSG_INFO_SHARED_WORDS                                                                      \
    M("Info: %d variáveis dividem %d palavras de dados (%d economizadas)\n",                       \
      "Info: %d variables share %d data words (%d saved)\n")
#define MSG_INFO_UNREACHABLE                                                                       \
    M("Info: %d instruções inalcançáveis removidas\n",                                             \
      "Info: %d unreachable instructions removed\n")
#define MSG_INFO_NEXT_JUMPS                                                                        \
    M("Info: %d saltos para a instrução seguinte removidos\n",                                     \
      "Info: %d jumps to the next instruction removed\n")
#define MSG_INFO_DIV_WORDS                                                                         \
    M("Info: %d divisões, %d palavras cada em DIV/MOD e %d em F_DIV (%d a mais)\n",                \
      "Info: %d divisions, %d words each for DIV/MOD and %d for F_DIV (%d added)\n")
#define MSG_INFO_PIPELN_SLOTS                                                                      \
    M("Info: %d esperas depois de um MLT ou de uma operação float normalizada recebem a "          \
      "instrução de antes, %d NOP acrescentado(s) (#PIPELN %d)\n",                                 \
      "Info: %d slots after an MLT or a normalised float operation take the instruction before "   \
      "them, %d NOP added (#PIPELN %d)\n")
#define MSG_INFO_NORM_NOP                                                                          \
    M("Info: %d NOP inserido(s) entre uma operação float e o JIZ/JNZ/LDI/ILI logo depois dela\n",  \
      "Info: %d NOP inserted between a float operation and the JIZ/JNZ/LDI/ILI after it\n")
#define MSG_INFO_PIPELN_NOP                                                                        \
    M("Info: %d NOP inserido(s) antes de um JIZ/JNZ/LDI/ILI cujo operando ainda não está pronto "  \
      "(#PIPELN %d)\n",                                                                            \
      "Info: %d NOP inserted before a JIZ/JNZ/LDI/ILI whose operand is not ready yet (#PIPELN "    \
      "%d)\n")
#define MSG_WHY_RECURSION                                                                          \
    M("uma rotina chama a si mesma (recursão)", "a routine calls itself back (recursion)")
#define MSG_WHY_OFF_END M("o código passa do fim", "the code runs off the end")
#define MSG_WHY_TWO_DEPTHS                                                                         \
    M("dois caminhos chegam a uma instrução com profundidades diferentes",                         \
      "two paths reach one instruction with different stack depths")
#define MSG_WHY_TWO_RETS                                                                           \
    M("dois RET de uma rotina deixam profundidades diferentes",                                    \
      "two RETs of one routine leave different stack depths")
#define MSG_WHY_UNKNOWN_INS                                                                        \
    M("uma instrução que ele não conhece", "an instruction it does not know")
#define MSG_WHY_NO_LABEL                                                                           \
    M("um salto para um rótulo que não existe", "a jump to a label that is not there")
#define MSG_INFO_DIVK_KEPT                                                                         \
    M("Info: %d divisões por constante mantidas: o divisor float é necessário de qualquer "        \
      "forma\n",                                                                                   \
      "Info: %d divisions by a constant kept: the float divider is needed anyway\n")
#define MSG_INFO_DIVK_RECIPROCAL                                                                   \
    M("Info: %d divisões por constante viraram produtos pelo inverso: sem divisor float\n",        \
      "Info: %d divisions by a constant became products by the reciprocal: no float divider\n")
#define MSG_INFO_UNREAD_VARS                                                                       \
    M("Info: %d variáveis escritas e nunca lidas removidas (%d instruções)\n",                     \
      "Info: %d variables written and never read removed (%d instructions)\n")
#define MSG_INFO_UNREAD_ARG                                                                        \
    M("Info: %d instruções que calculavam um argumento nunca lido removidas\n",                    \
      "Info: %d instructions computing an argument never read removed\n")
#define MSG_INFO_UNREAD_VALUE                                                                      \
    M("Info: %d instruções que calculavam um valor nunca lido removidas\n",                        \
      "Info: %d instructions computing a value never read removed\n")
#define MSG_INFO_FUSED                                                                             \
    M("Info: %d pares de instruções fundidos em uma\n",                                            \
      "Info: %d pairs of instructions fused into one\n")
#define MSG_INFO_TAIL_CALLS                                                                        \
    M("Info: %d chamadas no fim de uma função viraram saltos\n",                                   \
      "Info: %d calls that end a function made jumps\n")
#define MSG_INFO_JNZ                                                                               \
    M("Info: %d pares JIZ + JMP viraram um JNZ cada\n",                                            \
      "Info: %d JIZ + JMP pairs made one JNZ each\n")
#define MSG_INFO_INC                                                                               \
    M("Info: %d incrementos viraram um INC cada\n", "Info: %d increments made one INC each\n")
#define MSG_INFO_DIV_SLOT                                                                          \
    M("Info: %d divisões levam uma palavra a menos: o SET ou PSH antes de cada uma roda no "       \
      "primeiro espaço dela\n",                                                                    \
      "Info: %d divisions take one word less: the SET or PSH before each runs in its first "       \
      "slot\n")

#endif
