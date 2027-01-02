// ----------------------------------------------------------------------------
// PT/EN messages of leancomp --------------------------------------------------
// ----------------------------------------------------------------------------
// usage:
//   printf(MSG_XXX, args...);   or   fatal(MSG_XXX, args...);  (an error)
// ----------------------------------------------------------------------------

#ifndef LEAN_MESSAGES_H
#define LEAN_MESSAGES_H

// 1 = English (default), 0 = Portuguese
extern int lang_en;

#define M(pt, en) (lang_en ? (en) : (pt))

#define MSG_LEAN_HELP                                                                              \
    M("leancomp %s - o circuito dedicado de um programa do SAPHO\n"                                \
      "\n"                                                                                         \
      "Uso:\n"                                                                                     \
      "  leancomp [opções] <pasta>/<nome>.sv\n"                                                    \
      "\n"                                                                                         \
      "Lê o processador que o asmcomp gerou (<nome>.sv, <nome>_inst.mif,\n"                        \
      "<nome>_data.mif e data_map.txt, na mesma pasta) e escreve\n"                                \
      "<nome>_lean.sv: um circuito sem processador que põe nas portas os\n"                        \
      "mesmos valores, na mesma ordem. Escreve também <nome>_lean_tb.sv.\n"                        \
      "\n"                                                                                         \
      "Opções:\n"                                                                                  \
      "  --single         em vez do circuito dedicado, escreve <nome>_single.sv: o próprio\n"      \
      "                   processador num arquivo só, com os módulos de SAPHO/ e as memórias\n"    \
      "  --chain <n>      quanta lógica cabe num ciclo, em somadores (padrão: 6, ou 5 com "        \
      "#CKSTEP)\n"                                                                                 \
      "  --async <n>      vetores de até n palavras são lidos sem registrador (padrão: 32)\n"      \
      "  --size           o menor circuito em vez do mais rápido: os estados dividem um\n"         \
      "                   somador e toda memória é lida com registrador\n"                         \
      "  --no-rotate      não troca o deslocamento de um vetor por um buffer circular\n"           \
      "  --no-narrow      cada variável com a palavra inteira, sem tirar os bits que ela não "     \
      "usa\n"                                                                                      \
      "  --no-measure     não sintetiza o processador e o circuito com o Yosys para comparar\n"    \
      "  --report <arq>   escreve também a comparação em <arq>, como dados (JSON)\n"               \
      "  --sarif <arq>    escreve também os erros em <arq>, como dados (SARIF 2.1.0)\n"            \
      "  --lang=en|pt     idioma das mensagens (padrão: en, ou YANC_LANG)\n"                       \
      "  -h, --help       mostra esta ajuda e sai\n"                                               \
      "  -V, --version    mostra a versão e sai\n",                                                \
      "leancomp %s - the dedicated circuit of a SAPHO program\n"                                   \
      "\n"                                                                                         \
      "Usage:\n"                                                                                   \
      "  leancomp [options] <folder>/<name>.sv\n"                                                  \
      "\n"                                                                                         \
      "Reads the processor asmcomp generated (<name>.sv, <name>_inst.mif,\n"                       \
      "<name>_data.mif and data_map.txt, in the same folder) and writes\n"                         \
      "<name>_lean.sv: a circuit with no processor that puts the same values\n"                    \
      "on the ports, in the same order. It also writes <name>_lean_tb.sv.\n"                       \
      "\n"                                                                                         \
      "Options:\n"                                                                                 \
      "  --single         in place of the dedicated circuit, write <name>_single.sv: the\n"        \
      "                   processor itself in one file, with SAPHO/'s modules and the memories\n"  \
      "  --chain <n>      how much logic fits in a cycle, in adders (default: 6, or 5 with "       \
      "#CKSTEP)\n"                                                                                 \
      "  --async <n>      arrays of up to n words are read with no register (default: 32)\n"       \
      "  --size           the smallest circuit instead of the fastest: the states share one\n"     \
      "                   adder, and every memory is read through a register\n"                    \
      "  --no-rotate      do not turn the shift of an array into a circular buffer\n"              \
      "  --no-narrow      every variable with the whole word, the bits it never uses included\n"   \
      "  --no-measure     do not synthesize the processor and the circuit with Yosys to compare\n" \
      "  --report <file>  also write the comparison to <file>, as data (JSON)\n"                   \
      "  --sarif <file>   also write the errors to <file>, as data (SARIF 2.1.0)\n"                \
      "  --lang=en|pt     message language (default: en, or YANC_LANG)\n"                          \
      "  -h, --help       show this help and exit\n"                                               \
      "  -V, --version    show version and exit\n")

#define MSG_LEAN_ERR_ARG                                                                           \
    M("Erro: leancomp não entendeu '%s'.\n", "Error: leancomp did not understand '%s'.\n")

#define MSG_LEAN_ERR_NOT_V                                                                         \
    M("Erro: leancomp espera o <nome>.sv que o asmcomp gerou, e recebeu '%s'.\n",                  \
      "Error: leancomp takes the <name>.sv asmcomp generated, and got '%s'.\n")

#define MSG_LEAN_ERR_OPEN M("Erro: não consegui abrir %s.\n", "Error: could not open %s.\n")

#define MSG_LEAN_ERR_EMPTY                                                                         \
    M("Erro: %s não tem nenhuma instrução.\n", "Error: %s has no instruction.\n")

#define MSG_LEAN_ERR_WRITE M("Erro: não consegui escrever %s.\n", "Error: could not write %s.\n")

#define MSG_LEAN_ERR_SAPHO                                                                         \
    M("Erro: não achei em SAPHO/ o que esperava do módulo %s; o leancomp e a pasta SAPHO/ são de " \
      "versões diferentes?\n",                                                                     \
      "Error: SAPHO/ does not have what was expected of module %s; are leancomp and the SAPHO/ "   \
      "folder of different versions?\n")

#define MSG_SINGLE_DONE                                                                            \
    M("Processador %s num arquivo só\n"                                                            \
      "  memórias      %d instruções e %d palavras de dados, escritas no arquivo\n"                \
      "  módulos       os de SAPHO/, renomeados %s_single_<módulo>\n",                             \
      "Processor %s in one file\n"                                                                 \
      "  memories      %d instructions and %d data words, written in the file\n"                   \
      "  modules       those of SAPHO/, renamed %s_single_<module>\n")

#define MSG_LEAN_ERR_OPCODE                                                                        \
    M("Erro: a instrução %d tem o opcode %d, que não existe.\n",                                   \
      "Error: instruction %d has opcode %d, which does not exist.\n")

#define MSG_LEAN_ERR_UNSUPPORTED                                                                   \
    M("Erro: o circuito dedicado ainda não cobre %s (instrução %d). O processador em %s continua " \
      "valendo.\n",                                                                                \
      "Error: the dedicated circuit does not cover %s yet (instruction %d). The processor in %s "  \
      "still stands.\n")

#define MSG_LEAN_ERR_FEATURE                                                                       \
    M("Erro: o circuito dedicado ainda não cobre %s. O processador em %s continua valendo.\n",     \
      "Error: the dedicated circuit does not cover %s yet. The processor in %s still stands.\n")

#define MSG_LEAN_ERR_POINTER                                                                       \
    M("Erro: a instrução %d (%s %d) acessa a memória por um endereço que não é de nenhum vetor "   \
      "(um ponteiro). O circuito dedicado ainda não cobre isso.\n",                                \
      "Error: instruction %d (%s %d) reaches the memory through an address that belongs to no "    \
      "array (a pointer). The dedicated circuit does not cover that yet.\n")

#define MSG_LEAN_WORD_ITR M("a interrupção (#ITRAD, #PRACA)", "the interrupt (#ITRAD, #PRACA)")
#define MSG_LEAN_WORD_PIPELN M("#PIPELN", "#PIPELN")

#define MSG_LEAN_DONE                                                                              \
    M("Circuito dedicado %s\n"                                                                     \
      "  estados       %d (o programa tem %d instruções)\n"                                        \
      "  registradores %d bits em variáveis, %d em temporários\n"                                  \
      "  memórias      %d vetores, %d bits\n"                                                      \
      "  multiplicador %s\n",                                                                      \
      "Dedicated circuit %s\n"                                                                     \
      "  states        %d (the program has %d instructions)\n"                                     \
      "  registers     %d bits in variables, %d in temporaries\n"                                  \
      "  memories      %d arrays, %d bits\n"                                                       \
      "  multiplier    %s\n")

#define MSG_LEAN_ROT                                                                               \
    M("  circulares    %d vetores que o programa só desloca viraram buffers circulares\n",         \
      "  circular      %d arrays the program only shifts became circular buffers\n")

// the comparison leancomp ends with ------------------------------------------

#define MSG_LEAN_CMP_HEAD                                                                          \
    M("\nProcessador ou circuito dedicado? (%s)\n"                                                 \
      "                 processador                  circuito dedicado\n",                         \
      "\nProcessor or dedicated circuit? (%s)\n"                                                   \
      "                 processor                    dedicated circuit\n")

#define MSG_LEAN_CMP_PROG                                                                          \
    M("  programa       %d instruções em memória      %d estados em lógica\n",                     \
      "  program        %d instructions in memory     %d states in logic\n")

#define MSG_LEAN_CMP_DATA                                                                          \
    M("  dados          %d palavras em memória        %d bits em registradores, %d memórias (%d "  \
      "bits)\n",                                                                                   \
      "  data           %d words in memory            %d register bits, %d memories (%d bits)\n")

#define MSG_LEAN_CMP_ARITH                                                                         \
    M("  aritmética     uma unidade, uma conta por clock   %d contas, cada uma com o seu "         \
      "operador\n",                                                                                \
      "  arithmetic     one unit, one operation a clock    %d operations, each with its own "      \
      "operator\n")

#define MSG_LEAN_CMP_CLOCKS                                                                        \
    M("  clocks         %d por instrução               cerca de %.1f vezes menos (estimado: um "   \
      "laço conta 10 voltas)\n",                                                                   \
      "  clocks         %d an instruction              about %.1f times fewer (estimated: a loop " \
      "counts as 10 turns)\n")

#define MSG_LEAN_CMP_LOGIC                                                                         \
    M("  lógica (Yosys) %ld LUTs, %ld flip-flops          %ld LUTs, %ld flip-flops: %.1f vezes a " \
      "do processador\n",                                                                          \
      "  logic (Yosys)  %ld LUTs, %ld flip-flops          %ld LUTs, %ld flip-flops: %.1f times "   \
      "the processor's\n")

#define MSG_LEAN_CMP_BLOCKS                                                                        \
    M("  blocos         %ld de memória, %ld multiplicadores   %ld de memória, %ld "                \
      "multiplicadores\n",                                                                         \
      "  blocks         %ld of memory, %ld multipliers        %ld of memory, %ld multipliers\n")

#define MSG_LEAN_CMP_NOLOGIC                                                                       \
    M("  lógica         não medida: sem o Yosys no PATH (com ele, o leancomp sintetiza os dois e " \
      "compara)\n",                                                                                \
      "  logic          not measured: no Yosys on the PATH (with it, leancomp synthesizes both "   \
      "and compares)\n")

#define MSG_LEAN_CMP_NOLOGIC_FAIL                                                                  \
    M("  lógica         não medida: o Yosys não sintetizou um dos dois (o log ficou na pasta)\n",  \
      "  logic          not measured: Yosys did not synthesize one of the two (its log is in the " \
      "folder)\n")

#define MSG_LEAN_VERDICT_YES                                                                       \
    M("Veredito: vale a pena. O circuito dedicado não é maior que o processador e deve ser cerca " \
      "de %.1f vezes mais rápido.\n",                                                              \
      "Verdict: worth it. The dedicated circuit is no larger than the processor and should be "    \
      "about %.1f times faster.\n")

#define MSG_LEAN_VERDICT_SAME                                                                      \
    M("Veredito: pouco a ganhar. O circuito dedicado tem %.1f vezes a lógica do processador e "    \
      "deve ser só %.1f vezes mais rápido.\n",                                                     \
      "Verdict: little to gain. The dedicated circuit has %.1f times the processor's logic and "   \
      "should be only %.1f times faster.\n")

#define MSG_LEAN_VERDICT_TRADE                                                                     \
    M("Veredito: troca área por velocidade. O circuito dedicado tem %.1f vezes a lógica do "       \
      "processador e deve ser cerca de %.1f vezes mais rápido.\n",                                 \
      "Verdict: it trades area for speed. The dedicated circuit has %.1f times the processor's "   \
      "logic and should be about %.1f times faster.\n")

#define MSG_LEAN_VERDICT_NO                                                                        \
    M("Veredito: não vale a pena. O circuito dedicado tem %.1f vezes a lógica do processador "     \
      "para ser cerca de %.1f vezes mais rápido. "                                                 \
      "Para ter o processador num arquivo só, yanc --single.\n",                                   \
      "Verdict: not worth it. The dedicated circuit has %.1f times the processor's logic to be "   \
      "about %.1f times faster. "                                                                  \
      "For the processor in one file, yanc --single.\n")

#define MSG_LEAN_GUESS_YES                                                                         \
    M("Palpite (a lógica não foi medida): deve valer a pena. É um circuito pequeno, e deve ser "   \
      "cerca de %.1f vezes mais rápido.\n",                                                        \
      "Guess (the logic was not measured): it should be worth it. The circuit is small, and "      \
      "should be about %.1f times faster.\n")

#define MSG_LEAN_GUESS_NO                                                                          \
    M("Palpite (a lógica não foi medida): deve ser maior que o processador, e cerca de %.1f "      \
      "vezes mais rápido. "                                                                        \
      "Circuitos com muitos estados ou muitas contas saíram maiores nos programas medidos.\n",     \
      "Guess (the logic was not measured): it should be larger than the processor, and about "     \
      "%.1f times faster. "                                                                        \
      "Circuits with many states or many operations came out larger in the programs measured.\n")

#define MSG_LEAN_CMP_WAITS                                                                         \
    M("O programa lê entradas ou um link dentro de um laço: se o tempo dele é a espera por esses " \
      "dados, a velocidade a mais não aparece.\n",                                                 \
      "The program reads inputs or a link inside a loop: if its time is the wait for that data, "  \
      "the extra speed does not show.\n")

#define MSG_LEAN_CMP_FOOT                                                                          \
    M("São estimativas: confira os dois na sua ferramenta de síntese antes de escolher.\n",        \
      "These are estimates: compare the two in your synthesis tool before choosing.\n")

#define MSG_LEAN_WORD_YES M("um, compartilhado", "one, shared")
#define MSG_LEAN_WORD_NO M("não", "no")

#endif
