1- Como podemos calcular que percentagem dos cores disponíveis na máquina local onde se executa o CloudIST a reservar para as máquinas do centro de dados?

Devemos assumir que não se queira usar todos os cores (vCPUs) da máquina local onde se executa o CloudIST para correr o CloudIST. Assim, os alunos devem começar por corrigir os parâmetros de linha de comando do CloudIST para incluir como um quinto parâmetro novo o número de cores da máquina local que querem usar para o CloudIST. A linha de comando de arranque do cloudIST passa a ficar assim: 
cloudIST <SERVERS> <RAM> <DISK> <CPU> <cores-da-maquina-local-seleccionados-para-o-CloudIST>

E passamos a  calcular a percentagem do CPU disponível para uma dada VM, ou seja o parâmetro CPULIMIT referido no enunciado junto no comando cpulimit, da seguinte forma:
CPULIMIT = 100 * vCPUs-da-VM-a-lancar * CPUs-da-maquina-local-seleccionados-para-o-CloudIST / (nº-de-CPUs-por-máquina-do-centro-de-dados x nº-de-máquinas-no-centro-de-dados)

Note-se que o parâmetro CPULIMIT pode ser superior a 100. O seu valor máximo é dado por 100 * <cores-da-maquina-local-seleccionados-para-o-CloudIST>


2- Que tipos de testes serão usados para avaliar o projecto?
Podem encontrar neste arquivo um exemplo dos testes que serão utilizados para avaliar a correção dos projetos.O ficheiro README.md contém as instruções para os executar. 

Notas importantes: 
 * Estes testes não são suficientes para verificar a correção de todos os requisitos do projeto e representam apenas um subconjunto dos testes que serão efetivamente utilizados para avaliar os projetos. Cabe aos alunos raciocinar sobre a correção das suas próprias soluções e, opcionalmente, desenvolver testes automáticos adicionais para verificar cenários não contemplados nos testes públicos. 
 * Eventuais testes adicionais desenvolvidos pelos alunos podem ser incluídos, junto com um ficheiro README com instruções para executar os testes, no arquivo submetido através do Fénix numa pasta chamada "tests-opcionais". Estes testes não precisam de ser desenvolvidos usando os scripts disponibilizados, e os alunos podem escolher outras formas para os executar (por exemplo incluir no README instruções para os executar individualmente da linha de comandos). A entrega destes testes adicionais é opcional: não serão aplicadas penalizações caso não sejam desenvolvidos e não serão necessariamente utilizados na fase de avaliação.


3- O nosso projeto funciona localmente, mas no cluster (RNL) não conseguimos criar nem aceder à pasta temporária CloudIST. O que devemos fazer?
Num ambiente partilhado e multiutilizador como o cluster, a pasta /tmp é comum a todos os utilizadores. Se outro grupo executar o projeto primeiro e criar a pasta estática /tmp/CloudIST, essa pasta passa a pertencer a esse utilizador. Por motivos de segurança do Linux, os restantes utilizadores receberão um erro de Permission Denied ao tentar aceder ou escrever nela.

Assim, os alunos devem corrigir o código do projeto para que o caminho da pasta temporária inclua o número de aluno (Técnico ID). A pasta passa a ficar com o seguinte formato:
/tmp/CloudIST-<nº-de-aluno>/<ID-reserva>/<ID-vm>