- Como podemos calcular que percentagem dos cores disponíveis na máquina local onde se executa o CloudIST a reservar para as máquinas do centro de dados?

Devemos assumir que não se queira usar todos os cores (vCPUs) da máquina local onde se executa o CloudIST para correr o CloudIST. Assim, os alunos devem começar por corrigir os parâmetros de linha de comando do CloudIST para incluir como um quinto parâmetro novo o número de cores da máquina local que querem usar para o CloudIST. A linha de comando de arranque do cloudIST passa a ficar assim: 
cloudIST <SERVERS> <RAM> <DISK> <CPU> <cores-da-maquina-local-seleccionados-para-o-CloudIST>

E passamos a  calcular a percentagem do CPU disponível para uma dada VM, ou seja o parâmetro CPULIMIT referido no enunciado junto no comando cpulimit, da seguinte forma:
CPULIMIT = 100 * vCPUs-da-VM-a-lancar * CPUs-da-maquina-local-seleccionados-para-o-CloudIST / (nº-de-CPUs-por-máquina-do-centro-de-dados x nº-de-máquinas-no-centro-de-dados)

Note-se que o parâmetro CPULIMIT pode ser superior a 100. O seu valor máximo é dado por 100 * <cores-da-maquina-local-seleccionados-para-o-CloudIST>