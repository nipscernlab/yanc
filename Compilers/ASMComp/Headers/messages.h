// ----------------------------------------------------------------------------
// PT/EN bilingual support for asmcomp messages -------------------------------
// ----------------------------------------------------------------------------
// usage:
//   printf(MSG_XXX, args...);   or   fatal(MSG_XXX, args...);  (an error)
// to see both versions of the string, just search for MSG_XXX below.
// ----------------------------------------------------------------------------

#ifndef MESSAGES_H
#define MESSAGES_H

// 1 = English (default), 0 = Portuguese
extern int lang_en;

// string-selection macro. takes PT and EN and picks one based on lang_en
#define M(pt, en) (lang_en ? (en) : (pt))

// --lang=en|pt (and YANC_LANG): sets lang_en, takes the option out of argv
void parse_lang_flag(int *argc, char **argv);

// an error that stops asmcomp: the message on stderr, then exit(EXIT_FAILURE).
// Every one goes through here (#99), as cmmcomp's do through its fatal()
// the file being read, for the problems that go to the log of --sarif: the .asm
// once the command line is good, and a data file while an array is filled.
// Returns the one before.
const char *msg_source(const char *path);

#if defined(__GNUC__)
void fatal(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
void warn(const char *fmt, ...) __attribute__((format(printf, 1, 2))); // a warning, on stdout
#else
void fatal(const char *fmt, ...);
void warn(const char *fmt, ...);
#endif

// ----------------------------------------------------------------------------
// message catalog ------------------------------------------------------------
// ----------------------------------------------------------------------------

// general errors ------------------------------------------------------------

#define MSG_ERR_NO_INSTRUCTIONS                                                                    \
    M("Erro: o programa não tem nenhuma instrução, então não há processador pra gerar.\n",         \
      "Error: the program has no instruction, so there is no processor to make.\n")

#define MSG_ERR_ONE_INSTRUCTION                                                                    \
    M("Erro: o programa tem uma instrução só. A memória de instruções precisa de pelo menos 2 "    \
      "palavras (o endereço dela teria 0 bits); um programa de uma instrução não faz nada, e os "  \
      "compiladores sempre começam com um NOP no endereço 0.\n",                                   \
      "Error: the program has a single instruction. The instruction memory needs at least 2 "      \
      "words (its address would have 0 bits); a one-instruction program does nothing, and the "    \
      "compilers always start with a NOP at address 0.\n")

#define MSG_ERR_FILE_WHERE                                                                         \
    M("Erro: cadê o arquivo %s?\n", "Error: where the heck is the file %s?\n")

#define MSG_ERR_CANT_OPEN_FILE                                                                     \
    M("Erro: não rolou de abrir o arquivo '%s'!!\n",                                               \
      "Error: couldn't open the file '%s' for the life of me!!\n")

#define MSG_ERR_CANT_WRITE_FILE                                                                    \
    M("Erro: não consegui escrever o arquivo '%s'.\n", "Error: could not write the file '%s'.\n")

// the first pass (pass1.c, which was appcomp) ---------------------------------

#define MSG_ERR_CANT_CREATE_LOG                                                                    \
    M("Erro: não deu pra criar o arquivo %s/app_log.txt.\n",                                       \
      "Error: couldn't create the file %s/app_log.txt.\n")

// #arrayo <name> <type> <size> <base> <offset> (pass1.c): an array in the words
// of another (cmmcomp's __ovl, #234)
#define MSG_ERR_ARRAYO_BASE                                                                        \
    M("Erro no #arrayo de '%s': '%s' não é um array declarado antes dele.\n",                      \
      "Error in the #arrayo of '%s': '%s' is not an array declared before it.\n")

#define MSG_ERR_ARRAYO_PAST                                                                        \
    M("Erro no #arrayo de '%s': as palavras %d a %d passam do fim de '%s', que tem %d.\n",         \
      "Error in the #arrayo of '%s': words %d to %d run past the end of '%s', which has %d.\n")

#define MSG_ERR_ARRAYO_TWICE                                                                       \
    M("Erro no #arrayo de '%s': esse nome já foi declarado.\n",                                    \
      "Error in the #arrayo of '%s': that name was already declared.\n")

#define MSG_ERR_PIPELN_RANGE                                                                       \
    M("Erro: #PIPELN %d está fora da faixa: o #PIPELN soma as opções 1, 2 e 4, de 0 a 7.\n",       \
      "Error: #PIPELN %d is out of range: #PIPELN adds up the options 1, 2 and 4, from 0 to 7.\n")

#define MSG_ERR_CKSTEP_RANGE                                                                       \
    M("Erro: #CKSTEP %d está fora da faixa: um passo leva 1 clock, ou de 3 a 16.\n",               \
      "Error: #CKSTEP %d is out of range: a step takes 1 clock, or 3 to 16.\n")

#define MSG_ERR_UNKNOWN_WORD                                                                       \
    M("Erro na linha %d: '%s' não é uma instrução do SAPHO, e a instrução antes dela não leva "    \
      "operando (ou já tem o dela). Confira o mnemônico na tabela de instruções.\n",               \
      "Error on line %d: '%s' is not a SAPHO instruction, and the instruction before it takes no " \
      "operand (or already has its own). Check the mnemonic in the instruction table.\n")

#define MSG_INFO_ITR_HANDLING                                                                      \
    M("Info: implementando tratamento de interrupção\n",                                           \
      "Info: implementing interruption handling\n")

#define MSG_INFO_INS_VAR_FOUND                                                                     \
    M("Info: foram encontradas %d instruções e %d variáveis\n",                                    \
      "Info: %d instructions and %d variables were found\n")

#define MSG_INFO_STACK_DEPTHS                                                                      \
    M("Info: profundidade das pilhas pelo programa: SDEPTH %d, NDSTAC %d\n",                       \
      "Info: stack depths from the program: SDEPTH %d, NDSTAC %d\n")

// the processor generated, at the end of a run (eval_summary, #57) -----------

#define MSG_SUM_HEAD M("Processador %s\n", "Processor %s\n")

#define MSG_SUM_WORD M("  palavra       %d bits\n", "  word          %d bits\n")

#define MSG_SUM_FLOAT                                                                              \
    M("  float         %d bits de mantissa e %d de expoente\n",                                    \
      "  float         %d mantissa and %d exponent bits\n")

#define MSG_SUM_NO_FLOAT M("  float         não\n", "  float         no\n")

#define MSG_SUM_UNITS M("  multiplicador %s; divisor %s\n", "  multiplier    %s; divider %s\n")

#define MSG_SUM_DSTACK                                                                             \
    M("  pilha de dados    %d palavras (%s)\n", "  data stack    %d words (%s)\n")

#define MSG_SUM_SSTACK                                                                             \
    M("  pilha de chamadas %d palavras (%s)\n", "  call stack    %d words (%s)\n")

#define MSG_SUM_MEMORY                                                                             \
    M("  memórias      %d instruções, %d palavras de dados\n",                                     \
      "  memories      %d instructions, %d data words\n")

#define MSG_WORD_NO M("não", "no")
#define MSG_WORD_INT M("inteiro", "int")
#define MSG_WORD_FLOAT M("float", "float")
#define MSG_WORD_INT_FLOAT M("inteiro e float", "int and float")
#define MSG_WORD_DEPTH_WORKED M("calculada pelo programa", "worked out from the program")
#define MSG_WORD_DEPTH_DEFAULT                                                                     \
    M("o padrão: não deu para calcular", "the default: it could not be worked out")
#define MSG_WORD_DEPTH_SET M("fixada por %s", "set by %s")

#define MSG_WARN_STACK_DEFAULT                                                                     \
    M("Atenção: as profundidades das pilhas não saem do programa (%s); cada pilha que ele não "    \
      "fixa fica com %d palavras, o que pode ser boa parte do processador. #SDEPTH e #NDSTAC (em " \
      "C++, #pragma yanc sdepth e ndstac) as fixam.\n",                                            \
      "Warning: the stack depths cannot be worked out from the program (%s); each stack it does "  \
      "not set keeps %d words, which can be much of the processor. #SDEPTH and #NDSTAC (in C++, "  \
      "#pragma yanc sdepth and ndstac) set them.\n")

#define MSG_ERR_BAD_FLOAT                                                                          \
    M("Erro: a constante '%s' não é um número.\n", "Error: the constant '%s' is not a number.\n")

#define MSG_ERR_FLOAT_OVERFLOW                                                                     \
    M("Erro: a constante %s não cabe no ponto flutuante do processador (NBMANT %d, NBEXPO %d): o " \
      "expoente passa do máximo.\n",                                                               \
      "Error: the constant %s does not fit the processor's float (NBMANT %d, NBEXPO %d): its "     \
      "exponent is past the maximum.\n")

#define MSG_ERR_NUGAIN_RANGE                                                                       \
    M("Erro: #NUGAIN %d não cabe numa palavra de %d bits com sinal (no máximo %d): norm(x), que "  \
      "é x / NUGAIN, dividiria por um número negativo. Use um #NUGAIN menor.\n",                   \
      "Error: #NUGAIN %d does not fit a signed %d-bit word (at most %d): norm(x), which is x / "   \
      "NUGAIN, would divide by a negative number. Use a smaller #NUGAIN.\n")

#define MSG_ERR_NUGAIN_POW2                                                                        \
    M("Erro: #NUGAIN %d não é potência de dois. norm(x) é x / NUGAIN em hardware: potência de "    \
      "dois vira um deslocamento (~12 níveis de LUT); qualquer outro valor vira um divisor por "   \
      "constante (38 a 70 níveis, medido), o caminho crítico da ALU inteira.\n",                   \
      "Error: #NUGAIN %d is not a power of two. norm(x) is x / NUGAIN in hardware: a power of "    \
      "two becomes a shift (~12 LUT levels); anything else becomes a constant divider (38 to 70 "  \
      "levels, measured), the critical path of the whole ALU.\n")

#define MSG_ERR_FP_INCONSISTENT                                                                    \
    M("Erro: inconsistência no ponto flutuante. Tem que ser NUBITS = NBMANT + NBEXPO + 1 (NUBITS " \
      "%d, NBMANT %d, NBEXPO %d somam %d). Um programa sem float não precisa de #NBMANT nem "      \
      "#NBEXPO.\n",                                                                                \
      "Error: floating-point setup doesn't add up. You gotta have NUBITS = NBMANT + NBEXPO + 1 "   \
      "(NUBITS %d, NBMANT %d, NBEXPO %d add up to %d). A program without float needs no #NBMANT "  \
      "or #NBEXPO.\n")

#define MSG_ERR_FP_EXPO_SHORT                                                                      \
    M("Erro: o expoente é curto demais para a mantissa (NBMANT %d, NBEXPO %d). Tem que ser "       \
      "NBMANT < 2^(NBEXPO-1): sem bit escondido, 1.0 é 2^(NBMANT-1) x 2^-(NBMANT-1), e esse "      \
      "expoente precisa caber. Aumente NBEXPO ou diminua NBMANT.\n",                               \
      "Error: the exponent is too short for the mantissa (NBMANT %d, NBEXPO %d). You need NBMANT " \
      "< 2^(NBEXPO-1): with no hidden bit, 1.0 is 2^(NBMANT-1) x 2^-(NBMANT-1), and that "         \
      "exponent has to fit. Widen NBEXPO or narrow NBMANT.\n")
/* the float multiplier at #FROUND 2 keeps a guard, a round and a sticky bit
   below the mantissa, and the float divider halves it: under these widths
   their Verilog does not elaborate (#191) */
#define MSG_ERR_FP_MANT_FMLT                                                                       \
    M("Erro: o multiplicador de float com #FROUND 2 precisa de pelo menos 4 bits de mantissa, e "  \
      "o programa tem NBMANT %d. Aumente NBMANT ou use #FROUND 0 ou 1.\n",                         \
      "Error: the float multiplier at #FROUND 2 needs at least 4 mantissa bits, and the program "  \
      "has NBMANT %d. Widen NBMANT or use #FROUND 0 or 1.\n")
#define MSG_ERR_FP_MANT_FDIV                                                                       \
    M("Erro: o divisor de float precisa de pelo menos 2 bits de mantissa, e o programa tem "       \
      "NBMANT %d. Aumente NBMANT.\n",                                                              \
      "Error: the float divider needs at least 2 mantissa bits, and the program has NBMANT %d. "   \
      "Widen NBMANT.\n")

#define MSG_ERR_FFTSIZ_RANGE                                                                       \
    M("Erro: #FFTSIZ %d está fora da faixa. v[k) inverte de 1 a 30 bits baixos do índice.\n",      \
      "Error: #FFTSIZ %d is out of range. v[k) reverses 1 to 30 low bits of the index.\n")

#define MSG_ERR_FFTSIZ_MEM                                                                         \
    M("Erro: #FFTSIZ %d inverte %d bits do índice em v[k), mas a memória de dados tem %d "         \
      "palavras (%d bits de endereço). O vetor de uma FFT de 2^%d pontos tem 2^%d palavras: "      \
      "aumente o vetor ou diminua #FFTSIZ.\n",                                                     \
      "Error: #FFTSIZ %d reverses %d bits of the index in v[k), but the data memory has %d words " \
      "(%d address bits). The array of a 2^%d-point FFT has 2^%d words: make the array longer or " \
      "#FFTSIZ smaller.\n")

#define MSG_ERR_ITRAD_DATA                                                                         \
    M("Erro: a pilha de dados guarda %d palavra(s) logo antes do ponto #ITRAD (o #PRACA do C±). "  \
      "O pulso de itr esvazia as duas pilhas, e o código depois desse ponto perderia essas "       \
      "palavras: ponha o #PRACA onde a pilha de dados está vazia, entre dois comandos.\n",         \
      "Error: the data stack holds %d word(s) right before the #ITRAD point (C±'s #PRACA). The "   \
      "itr pulse empties both stacks, and the code after that point would lose those words: put "  \
      "#PRACA where the data stack is empty, between two statements.\n")

#define MSG_ERR_ITRAD_CALL                                                                         \
    M("Erro: o ponto #ITRAD (o #PRACA do C±) está numa rotina que um CAL chama, e a pilha de "     \
      "chamadas guarda o endereço de retorno dela ali. O pulso de itr esvazia as duas pilhas: o "  \
      "ponto #ITRAD fica no código que o endereço 0 alcança sem CAL (em C±, na main).\n",          \
      "Error: the #ITRAD point (C±'s #PRACA) is in a routine a CAL enters, and the call stack "    \
      "holds its return address there. The itr pulse empties both stacks: the #ITRAD point goes "  \
      "in the code address 0 reaches without a CAL (in C±, in main).\n")

#define MSG_WARN_ITRAD_UNCHECKED                                                                   \
    M("Atenção: não foi possível ver se as pilhas estão vazias no ponto #ITRAD (%s). O pulso de "  \
      "itr esvazia as duas pilhas, e o que estiver nelas se perde.\n",                             \
      "Warning: whether the stacks are empty at the #ITRAD point could not be checked (%s). The "  \
      "itr pulse empties both stacks, and whatever they hold is lost.\n")

#define MSG_ERR_NUBITS_WIDE                                                                        \
    M("Erro: #NUBITS %d passa de 64. A palavra do SAPHO tem no máximo 64 bits.\n",                 \
      "Error: #NUBITS %d is past 64. A SAPHO word is at most 64 bits.\n")

#define MSG_ERR_NUBITS_FLOAT                                                                       \
    M("Erro: o programa usa ponto flutuante e #NUBITS é %d. Com float a palavra tem no máximo 32 " \
      "bits; acima disso, só int.\n",                                                              \
      "Error: the program uses floating point and #NUBITS is %d. With float a word is at most 32 " \
      "bits; past that, int only.\n")

#define MSG_ERR_IND_BASE_INT                                                                       \
    M("Erro: %s %s: o operando de LDI/ILI/STI/ISI é o nome de um array ou um endereço base "       \
      "inteiro.\n",                                                                                \
      "Error: %s %s: the operand of LDI/ILI/STI/ISI is an array name or an integer base "          \
      "address.\n")

#define MSG_ERR_DIV_SEQ                                                                            \
    M("Erro: %s leva %d palavras, e a última é a leitura do resultado (esperava %s, achei %s). "   \
      "Os compiladores escrevem a sequência; num .asm feito à mão, escreva-a.\n",                  \
      "Error: %s takes %d words, and the last one reads its result (expected %s, found %s). The "  \
      "compilers write the sequence; in a hand-written .asm, write it out.\n")
#define MSG_ERR_DIV_SLOT                                                                           \
    M("Erro: %s está entre %s e a leitura do resultado. Ali só cabe uma instrução que não "        \
      "desvie, não espere no lugar (TOM, CAD, BOT, BIN) e não comece nem leia uma divisão: NOP, "  \
      "SET, PSH...\n",                                                                             \
      "Error: %s stands between %s and the read of its result. Only an instruction that does not " \
      "jump, wait in place (TOM, CAD, BOT, BIN) or start or read a division fits there: NOP, "     \
      "SET, PSH...\n")

#define MSG_ERR_PORT_NUM                                                                           \
    M("Erro: o operando de %s é o número da porta, um inteiro a partir de 0 (achei '%s').\n",      \
      "Error: the operand of %s is the port number, an integer from 0 (found '%s').\n")
#define MSG_ERR_IN_PORT                                                                            \
    M("Erro: %s %d, mas #NUIOIN é %d: as portas de entrada são as de número abaixo dele, a "       \
      "partir de 0. Aumente o #NUIOIN ou corrija a porta.\n",                                      \
      "Error: %s %d, but #NUIOIN is %d: the input ports are those numbered below it, from 0. "     \
      "Raise #NUIOIN or fix the port.\n")
#define MSG_ERR_OUT_PORT                                                                           \
    M("Erro: %s %d, mas #NUIOOU é %d: as portas de saída são as de número abaixo dele, a partir "  \
      "de 0. Aumente o #NUIOOU ou corrija a porta.\n",                                             \
      "Error: %s %d, but #NUIOOU is %d: the output ports are those numbered below it, from 0. "    \
      "Raise #NUIOOU or fix the port.\n")

#define MSG_ERR_LINK_NUM                                                                           \
    M("Erro: o operando de %s é o número do link, um inteiro de 0 a %d (achei '%s').\n",           \
      "Error: the operand of %s is the link number, an integer from 0 to %d (found '%s').\n")
#define MSG_ERR_LINK_SYNC                                                                          \
    M("Erro: #LKSYNC %d, mas o programa não tem TOM nem CAD no link %d.\n",                        \
      "Error: #LKSYNC %d, but the program has no TOM or CAD on link %d.\n")

#define MSG_ERR_INC_WRITE                                                                          \
    M("Erro: %s %s escreve a palavra no ciclo seguinte, e a instrução logo depois dela (%s) "      \
      "também escreve na memória de dados, que tem uma porta de escrita só. Ponha outra "          \
      "instrução entre as duas.\n",                                                                \
      "Error: %s %s writes its word the cycle after, and the instruction right after it (%s) "     \
      "also writes the data memory, which has one write port. Put another instruction between "    \
      "them.\n")

#define MSG_ERR_INC_READ                                                                           \
    M("Erro: %s %s escreve a palavra no ciclo seguinte, e a instrução logo depois dela (%s %s) "   \
      "lê essa palavra antes da escrita. Ponha outra instrução entre as duas.\n",                  \
      "Error: %s %s writes its word the cycle after, and the instruction right after it (%s %s) "  \
      "reads that word before the write. Put another instruction between them.\n")

#define MSG_ERR_DIV_SEQ_END                                                                        \
    M("Erro: o programa termina no meio da sequência de %s (falta a leitura do resultado, %s).\n", \
      "Error: the program ends inside the sequence of %s (the read of its result, %s, is "         \
      "missing).\n")

#define MSG_ERR_FROUND_RANGE                                                                       \
    M("Erro: #FROUND só aceita 0 (legado), 1 (truncamento + saturação) ou 2 (arredondamento ao "   \
      "par).\n",                                                                                   \
      "Error: #FROUND only takes 0 (legacy), 1 (truncation + saturation) or 2 (round to nearest "  \
      "even).\n")

// errors when reading array initialization files ----------------------------

#define MSG_ERR_EMPTY_LINE                                                                         \
    M("Erro: a linha %d do arquivo '%s' tá vazia! Aí fica difícil.\n",                             \
      "Error: line %d of file '%s' is empty! Kinda hard to work with that.\n")

#define MSG_ERR_INVALID_INT                                                                        \
    M("Erro: a linha %d do arquivo '%s' não é um inteiro válido!\n",                               \
      "Error: line %d of file '%s' isn't a valid integer!\n")

#define MSG_ERR_INT_OVER                                                                           \
    M("Erro: a linha %d do arquivo '%s' é maior que o limite de %lld!\n",                          \
      "Error: line %d of file '%s' busts the upper limit of %lld!\n")

#define MSG_ERR_INT_UNDER                                                                          \
    M("Erro: a linha %d do arquivo '%s' é menor que o limite de %lld!\n",                          \
      "Error: line %d of file '%s' is below the lower limit of %lld!\n")

#define MSG_ERR_INVALID_FLOAT                                                                      \
    M("Erro: a linha %d do arquivo '%s' não é um float válido!\n",                                 \
      "Error: line %d of file '%s' isn't a valid float!\n")

#define MSG_ERR_FLOAT_OVER                                                                         \
    M("Erro: a linha %d do arquivo '%s' é maior que o limite de %g!\n",                            \
      "Error: line %d of file '%s' busts the upper limit of %g!\n")

#define MSG_ERR_FLOAT_UNDER                                                                        \
    M("Erro: a linha %d do arquivo '%s' é menor que o limite de %g!\n",                            \
      "Error: line %d of file '%s' is below the lower limit of %g!\n")

#define MSG_ERR_BAD_FORMAT M("Formato inválido!\n", "Bad format!\n")

#define MSG_ERR_INVALID_COMP                                                                       \
    M("Erro: a linha %d do arquivo '%s' não é um comp válido!\n",                                  \
      "Error: line %d of file '%s' isn't a valid comp!\n")

#define MSG_ERR_COMP_REAL_OVER                                                                     \
    M("Erro: parte real da linha %d do arquivo '%s' é maior que o limite de %g!\n",                \
      "Error: real part of line %d of file '%s' busts the upper limit of %g!\n")

#define MSG_ERR_COMP_REAL_UNDER                                                                    \
    M("Erro: parte real da linha %d do arquivo '%s' é menor que o limite de %g!\n",                \
      "Error: real part of line %d of file '%s' is below the lower limit of %g!\n")

#define MSG_ERR_COMP_IMAG_OVER                                                                     \
    M("Erro: parte imaginária da linha %d do arquivo '%s' é maior que o limite de %g!\n",          \
      "Error: imaginary part of line %d of file '%s' busts the upper limit of %g!\n")

#define MSG_ERR_COMP_IMAG_UNDER                                                                    \
    M("Erro: parte imaginária da linha %d do arquivo '%s' é menor que o limite de %g!\n",          \
      "Error: imaginary part of line %d of file '%s' is below the lower limit of %g!\n")

#define MSG_ERR_MISSING_LINES                                                                      \
    M("Erro: tá faltando %d linhas no arquivo '%s'!\n",                                            \
      "Error: you're %d lines short in file '%s'!\n")

// warning messages ----------------------------------------------------------

#define MSG_WARN_EXTRA_LINES                                                                       \
    M("Atenção: tá sobrando %d linhas no arquivo '%s'!\n",                                         \
      "Heads up: there's %d extra lines hanging around in file '%s'!\n")

#define MSG_WARN_UNUSED_IN_PORT                                                                    \
    M("Atenção: porta de entrada %d não está sendo usada. Gastando hardware à toa!\n",             \
      "Heads up: input port %d isn't being used. Burning hardware for nothing!\n")

#define MSG_WARN_UNUSED_OUT_PORT                                                                   \
    M("Atenção: porta de saída %d não está sendo usada. Gastando hardware à toa!\n",               \
      "Heads up: output port %d isn't being used. Burning hardware for nothing!\n")

// info messages for resource usage ------------------------------------------

#define MSG_INFO_FILL_ARRAY                                                                        \
    M("Info: enchendo array com %d valores lidos do arquivo %s\n",                                 \
      "Info: filling array with %d values read from file %s\n")

#define MSG_INFO_APPROX_ERR                                                                        \
    M("Info: maior erro de aproximação no arquivo '%s' é %.14f na linha %d\n",                     \
      "Info: largest approximation error in file '%s' is %.14f on line %d\n")

#define MSG_INFO_APPROX_ERR_REAL                                                                   \
    M("Info: maior erro de aproximação, na parte real, no arquivo '%s', é %.14f na linha %d\n",    \
      "Info: largest approximation error, for real part, in file '%s', is %.14f on line %d\n")

#define MSG_INFO_APPROX_ERR_IMAG                                                                   \
    M("Info: maior erro de aproximação, na parte imaginária, no arquivo '%s', é %.14f na linha "   \
      "%d\n",                                                                                      \
      "Info: largest approximation error, for imaginary part, in file '%s', is %.14f on line "     \
      "%d\n")

// #arrayd: an array with its initial values on the line itself
#define MSG_ERR_ARRD_COUNT                                                                         \
    M("Erro: o array '%s' tem %d posições e %d valores iniciais!\n",                               \
      "Error: array '%s' has %d positions and %d initial values!\n")

#define MSG_ERR_ARRD_INT                                                                           \
    M("Erro: o valor %d do array '%s' (%s) não cabe numa palavra de %d bits!\n",                   \
      "Error: value %d of array '%s' (%s) does not fit a %d-bit word!\n")

#define MSG_INFO_APPROX_ERR_ARRD                                                                   \
    M("Info: maior erro de aproximação nos valores do array '%s' é %.14f no valor %d\n",           \
      "Info: largest approximation error in the values of array '%s' is %.14f on value %d\n")

#define MSG_INFO_ISA_USAGE                                                                         \
    M("Info: usando %d%% do Assembly Instruction Set\n",                                           \
      "Info: using %d%% of the Assembly Instruction Set\n")

#define MSG_INFO_ULA_USAGE                                                                         \
    M("Info: usando %d%% das operações da ULA\n", "Info: using %d%% of the ULA operations\n")

// info messages for circuit additions (opcodes.c) ---------------------------

#define MSG_INFO_ARRAY_HANDLING                                                                    \
    M("Info: adicionando suporte a array\n", "Info: adding array handling\n")

#define MSG_INFO_BIT_REVERSE                                                                       \
    M("Info: adicionando índice de array com bits invertidos (FFT)\n",                             \
      "Info: adding bit-reverse array index (FFT)\n")

#define MSG_INFO_INPUT_HANDLING                                                                    \
    M("Info: adicionando suporte a entrada de dados\n", "Info: adding data input handling\n")

#define MSG_INFO_OUTPUT_HANDLING                                                                   \
    M("Info: adicionando suporte a saída de dados\n", "Info: adding data output handling\n")

#define MSG_INFO_TOMA                                                                              \
    M("Info: adicionando o toma (TOM), que entrega um valor ao processador parceiro\n",            \
      "Info: adding toma (TOM), which hands a value to the partner processor\n")

#define MSG_INFO_CADE                                                                              \
    M("Info: adicionando o cade (CAD), que recebe um valor do processador parceiro\n",             \
      "Info: adding cade (CAD), which takes a value from the partner processor\n")

#define MSG_INFO_TMB                                                                               \
    M("Info: adicionando a rajada do toma (TMB), que entrega um array inteiro ao processador "     \
      "parceiro\n",                                                                                \
      "Info: adding the burst toma (TMB), which hands a whole array to the partner processor\n")

#define MSG_INFO_CDB                                                                               \
    M("Info: adicionando a rajada do cade (CDB), que recebe um array inteiro do processador "      \
      "parceiro\n",                                                                                \
      "Info: adding the burst cade (CDB), which takes a whole array from the partner processor\n")

#define MSG_INFO_STACK_MEMORY                                                                      \
    M("Info: adicionando pilha de memória para chamadas de função\n",                              \
      "Info: adding stack memory for function calls\n")

// info messages for ALU resources (opcodes.c) -------------------------------

#define MSG_INFO_INT2FLOAT                                                                         \
    M("Info: recurso da ULA -> conversor de int para float\n",                                     \
      "Info: ULA resource -> int to float converter\n")

#define MSG_INFO_FLOAT2INT                                                                         \
    M("Info: recurso da ULA -> conversor de float para int\n",                                     \
      "Info: ULA resource -> float to int converter\n")

#define MSG_INFO_INT_ADDER                                                                         \
    M("Info: recurso da ULA -> somador inteiro\n", "Info: ULA resource -> integer adder\n")

#define MSG_INFO_FLOAT_ADDER                                                                       \
    M("Info: recurso da ULA -> somador em ponto flutuante\n",                                      \
      "Info: ULA resource -> float-point adder\n")

#define MSG_INFO_INT_MULT                                                                          \
    M("Info: recurso da ULA -> multiplicador inteiro\n",                                           \
      "Info: ULA resource -> integer multiplier\n")

#define MSG_INFO_FLOAT_MULT                                                                        \
    M("Info: recurso da ULA -> multiplicador em ponto flutuante\n",                                \
      "Info: ULA resource -> float-point multiplier\n")

#define MSG_INFO_INT_DIV                                                                           \
    M("Info: recurso da ULA -> divisor inteiro (não recomendado em alta frequência)\n",            \
      "Info: ULA resource -> integer divider (not recomended for high frequency opperation)\n")

#define MSG_INFO_FLOAT_DIV                                                                         \
    M("Info: recurso da ULA -> divisor em ponto flutuante (não recomendado em alta frequência)\n", \
      "Info: ULA resource -> float-point divider (not recomended for high frequency "              \
      "opperation)\n")

#define MSG_INFO_MODULO                                                                            \
    M("Info: recurso da ULA -> cálculo de módulo (não recomendado em alta frequência)\n",          \
      "Info: ULA resource -> modulo computation (not recomended for high frequency opperation)\n")

#define MSG_INFO_INT_SIGN                                                                          \
    M("Info: recurso da ULA -> cálculo de sinal inteiro (standard library)\n",                     \
      "Info: ULA resource -> integer sign computation (standard library)\n")

#define MSG_INFO_FLOAT_SIGN                                                                        \
    M("Info: recurso da ULA -> cálculo de sinal em ponto flutuante (standard library)\n",          \
      "Info: ULA resource -> float-point sign computation (standard library)\n")

#define MSG_INFO_INT_NEG                                                                           \
    M("Info: recurso da ULA -> operação de negativo inteiro\n",                                    \
      "Info: ULA resource -> integer negative operation\n")

#define MSG_INFO_FLOAT_NEG                                                                         \
    M("Info: recurso da ULA -> operação de negativo em ponto flutuante\n",                         \
      "Info: ULA resource -> float-point negative operation\n")

#define MSG_INFO_INT_ABS                                                                           \
    M("Info: recurso da ULA -> operação de valor absoluto inteiro\n",                              \
      "Info: ULA resource -> integer absolute operation\n")

#define MSG_INFO_FLOAT_ABS                                                                         \
    M("Info: recurso da ULA -> operação de valor absoluto em ponto flutuante\n",                   \
      "Info: ULA resource -> float-point absolute operation\n")

#define MSG_INFO_INT_PSET                                                                          \
    M("Info: recurso da ULA -> cálculo de pset inteiro (standard library)\n",                      \
      "Info: ULA resource -> integer pset computation (standard library)\n")

#define MSG_INFO_FLOAT_PSET                                                                        \
    M("Info: recurso da ULA -> cálculo de pset em ponto flutuante (standard library)\n",           \
      "Info: ULA resource -> float-point pset computation (standard library)\n")

#define MSG_INFO_NORM                                                                              \
    M("Info: recurso da ULA -> cálculo de normalização (standard library)\n",                      \
      "Info: ULA resource -> normalization computation (standard library)\n")

#define MSG_INFO_OP_AND                                                                            \
    M("Info: recurso da ULA -> operador &\n", "Info: ULA resource -> & operator\n")

#define MSG_INFO_OP_OR                                                                             \
    M("Info: recurso da ULA -> operador |\n", "Info: ULA resource -> | operator\n")

#define MSG_INFO_OP_XOR                                                                            \
    M("Info: recurso da ULA -> operador ^\n", "Info: ULA resource -> ^ operator\n")

#define MSG_INFO_OP_NOT                                                                            \
    M("Info: recurso da ULA -> operador ~\n", "Info: ULA resource -> ~ operator\n")

#define MSG_INFO_OP_LAND                                                                           \
    M("Info: recurso da ULA -> operador &&\n", "Info: ULA resource -> && operator\n")

#define MSG_INFO_OP_LOR                                                                            \
    M("Info: recurso da ULA -> operador ||\n", "Info: ULA resource -> || operator\n")

#define MSG_INFO_OP_LNOT                                                                           \
    M("Info: recurso da ULA -> operador !\n", "Info: ULA resource -> ! operator\n")

#define MSG_INFO_OP_LES_INT                                                                        \
    M("Info: recurso da ULA -> operador < pra int\n", "Info: ULA resource -> < operator for "      \
                                                      "int\n")

#define MSG_INFO_OP_LES_FLOAT                                                                      \
    M("Info: recurso da ULA -> operador < pra float\n",                                            \
      "Info: ULA resource -> < operator for float\n")

#define MSG_INFO_OP_GRE_INT                                                                        \
    M("Info: recurso da ULA -> operador > pra int\n", "Info: ULA resource -> > operator for "      \
                                                      "int\n")

#define MSG_INFO_OP_GRE_FLOAT                                                                      \
    M("Info: recurso da ULA -> operador > pra float\n",                                            \
      "Info: ULA resource -> > operator for float\n")

#define MSG_INFO_OP_EQU                                                                            \
    M("Info: recurso da ULA -> operador ==\n", "Info: ULA resource -> == operator\n")

#define MSG_INFO_OP_SHL                                                                            \
    M("Info: recurso da ULA -> operador <<\n", "Info: ULA resource -> << operator\n")

#define MSG_INFO_OP_SHR                                                                            \
    M("Info: recurso da ULA -> operador >>\n", "Info: ULA resource -> >> operator\n")

#define MSG_INFO_OP_SRS                                                                            \
    M("Info: recurso da ULA -> operador >>>\n", "Info: ULA resource -> >>> operator\n")

#define MSG_INFO_FLOAT_SQRT                                                                        \
    M("Info: recurso da ULA -> aproximação de raiz quadrada para float\n",                         \
      "Info: ULA resource -> root-square approximation for float\n")

#define MSG_INFO_FLOAT_SCL                                                                         \
    M("Info: recurso da ULA -> escala de float por potência de 2 (2^k)\n",                         \
      "Info: ULA resource -> float scale by a power of two (2^k)\n")

#define MSG_INFO_FLOAT_XPO                                                                         \
    M("Info: recurso da ULA -> extração do expoente base-2 de float\n",                            \
      "Info: ULA resource -> base-2 exponent extraction of float\n")

// success messages ----------------------------------------------------------

#define MSG_OK_ASM_DONE                                                                            \
    M("Sucesso: o processador tá pronto pra uso.\n", "Sweet: the processor is good to go.\n")

// command-line interface ----------------------------------------------------

#define MSG_ERR_CLI_NEEDS_VALUE                                                                    \
    M("Erro: a opção '%s' precisa de um valor.\n", "Error: option '%s' needs a value.\n")

#define MSG_ERR_CLI_UNKNOWN_OPT                                                                    \
    M("Erro: opção desconhecida '%s'.\n", "Error: unknown option '%s'.\n")

#define MSG_ERR_PROC_NAME                                                                          \
    M("Erro: o arquivo '%s' dá nome ao processador, e '%s' %s. Renomeie o arquivo.\n",             \
      "Error: the file '%s' names the processor, and '%s' %s. Rename the file.\n")
#define MSG_PROC_NAME_CHARS                                                                        \
    M("só pode ter letras, dígitos e '_'", "can only have letters, digits and '_'")
#define MSG_PROC_NAME_DIGIT M("não pode começar com dígito", "can't start with a digit")
#define MSG_PROC_NAME_UNDERSC                                                                      \
    M("não pode começar com '__' (é do compilador)",                                               \
      "can't start with '__' (that's the compiler's)")
#define MSG_PROC_NAME_KEYWORD M("é palavra reservada do Verilog", "is a Verilog keyword")

#define MSG_ERR_NO_TOOL_DIR                                                                        \
    M("Erro: não achei a pasta %s ao lado da pasta bin/ do asmcomp. Instale o YANC de novo.\n",    \
      "Error: the %s folder is not next to asmcomp's bin/ folder. Install YANC again.\n")

#define MSG_ERR_CLI_MISSING                                                                        \
    M("Erro: faltou a opção obrigatória '%s'.\n", "Error: missing required option '%s'.\n")

#define MSG_ERR_CLI_BAD_INT                                                                        \
    M("Erro: a opção '%s' espera um inteiro não-negativo, recebeu '%s'.\n",                        \
      "Error: option '%s' expects a non-negative integer, got '%s'.\n")

#define MSG_CLI_VERSION M("asmcomp (YANC) %s\n", "asmcomp (YANC) %s\n")

#define MSG_CLI_HELP                                                                               \
    M("asmcomp - compilador assembly→Verilog do YANC (%s)\n"                                       \
      "\n"                                                                                         \
      "Uso:\n"                                                                                     \
      "  asmcomp [opções] <arq.asm>\n"                                                             \
      "\n"                                                                                         \
      "Escreve tudo na pasta do <arq.asm>: o processador (<nome>.sv), as memórias\n"               \
      "(<nome>_inst.mif, <nome>_data.mif), o testbench (<nome>_tb.sv) e as tabelas da\n"           \
      "forma de onda. Os arquivos que inicializam vetores e as entradas da simulação\n"            \
      "(input_N.txt, cade_k.txt) são lidos na pasta do fonte do programa.\n"                       \
      "\n"                                                                                         \
      "Opções:\n"                                                                                  \
      "  -f, --freq <MHz>        frequência do clock do testbench (padrão: 100)\n"                 \
      "  -c, --clocks <n>        número de clocks a simular (padrão: 10000)\n"                     \
      "  --sarif <arq>           escreve também os erros e avisos em <arq>, como dados\n"          \
      "                          (SARIF 2.1.0), para outro programa ler\n"                         \
      "  --lang=en|pt            idioma das mensagens (padrão: en, ou YANC_LANG)\n"                \
      "  -h, --help              mostra esta ajuda e sai\n"                                        \
      "  -V, --version           mostra a versão e sai\n",                                         \
      "asmcomp - YANC assembly-to-Verilog compiler (%s)\n"                                         \
      "\n"                                                                                         \
      "Usage:\n"                                                                                   \
      "  asmcomp [options] <file.asm>\n"                                                           \
      "\n"                                                                                         \
      "Writes everything to the folder of <file.asm>: the processor (<name>.sv), the\n"            \
      "memories (<name>_inst.mif, <name>_data.mif), the testbench (<name>_tb.sv) and the\n"        \
      "waveform tables. The files that initialize arrays and the simulation inputs\n"              \
      "(input_N.txt, cade_k.txt) are read in the folder of the program's source.\n"                \
      "\n"                                                                                         \
      "Options:\n"                                                                                 \
      "  -f, --freq <MHz>        testbench clock frequency (default: 100)\n"                       \
      "  -c, --clocks <n>        number of clocks to simulate (default: 10000)\n"                  \
      "  --sarif <file>          also write the errors and warnings to <file>, as data\n"          \
      "                          (SARIF 2.1.0), for another program to read\n"                     \
      "  --lang=en|pt            message language (default: en, or YANC_LANG)\n"                   \
      "  -h, --help              show this help and exit\n"                                        \
      "  -V, --version           show version and exit\n")

#endif
