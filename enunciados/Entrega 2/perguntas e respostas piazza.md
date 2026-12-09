## Pergunta:
Verificações de erro de chamadas a funções
Updated 2 weeks ago by Anonymous Atom
Quando fazemos chamadas sucessivas a funções como malloc, calloc, realloc, memcpy, memset, etc... Precisamos de fazer verificações de erro/ponteiros temporários para todas estas chamadas ou podemos assumir que sempre têm sucesso?

## Resposta:
Para essas funções de alocação, cópia, manipulação de memória podem assumir que têm sucesso. Atenção que outros casos, como as funções de escrita e leitura em pipes precisam claramente da verificação de códigos de erro.

---

## Pergunta:
Passagem de argumentos por cópia vs por referência
Updated 2 weeks ago by Anonymous Atom
Algumas das funções definidas no código base do cliente passam os seus argumentos, que são structs, por cópia em vez de referência, o que parece ser ineficiente. É suposto ser assim ou devemos alterar o tipo dos parâmetros para ponteiros?

## Resposta:
Sugiro que não alterem essas funções somente por questões de eficiência.

---

## Pergunta:
Acesso de funções aos FDs das pipes do cliente
Updated 2 weeks ago by Anonymous Mouse
No api.c, como é que é suposto as funções terem acesso ao fd da pipe de pedidos do cliente e o fd da pipe de respostas?

Elas podem ser variáveis globais? Devemos alterar os parâmetros dessas funções para aceitarem esses file descriptors?

## Resposta:
Podem ser variáveis globais
---

## Pergunta:
List de 0 Vms
Updated 1 week ago by Anonymous Scale
No comando list, do lado do servidor, quando há 0 Vms para listar, devemos colocar o char result a assinalar erro e o client não tem de fazer verificações a cerca do num_vms que recebe ( ou seja num_vms nunca é 0)? Ou o list do servidor diz que correu tudo bem e o client verifica se num_vms=0 para não fazer nada?
## Resposta:
o list do servidor diz que correu tudo bem e o client verifica se num_vms=0

---

## Pergunta:
Ficheiros Comuns
Updated 1 week ago by Artur Vicente Quaresma Gonçalves
Alguns ficheiros - como o constants.h ou o common.h e algumas estruturas definidas em datacenter.h - são iguais do lado client e lado server. Alguns podem ser merged sem grandes problemas, mas sendo que o filesystem.c apresenta diferenças de implementação relativamente ao que o meu grupo implementou (nomes de funções diferentes, etc) que implicariam revisões a todo o lado server para assegurar consistência e que poderiam facilitar a adição acidental de bugs, considera-se necessário fazer merge para colocar em common na mesma ou podem continuar separados?

## Resposta:
Nesse caso diria que seria razoável terem dois ficheiros diferentes
---

## Pergunta:
Acesso a nome dos paths dos pipes
Updated 1 week ago by Anonymous Scale
Como é que o disconnect tem acesso aos nomes dos path dos pipes do cliente para dar unlink? Podemos pô-los como variáveis globais também? Como fazíamos com os fd?

## Resposta:
Podem ser variáveis globais

---

## Pergunta:
\n em send_command ( show list)
Updated 1 week ago by Anonymous Calc
No printf de show list de send_command não há \n. Devemos colocar o \n? Ou é suposto deixar sem \n?

## Resposta:
Esse printf era só para perceberem que, no lado do cliente, têm de dar print das vms que recebem depois de invocar o List, mas na prática podem removê-lo.
---

## Pergunta:
Client id
Updated 1 week ago by Anonymous Gear
Olá Professor,

Ficámos com algumas dúvidas relativamente à gestão do clientId nas classes Reservation e VM:

Adição do campo clientId: É suposto adicionarmos o atributo clientId às classes Reservation e VM? A nosso ver, parece necessário que a Reservation guarde essa informação para permitir operações como apagar as reservas feitas por um determinado cliente ( no disconnect do lado do servidor, ou quando o cliente fecha algum dos pipes).

Uso do clientId no list (printVM): Reparámos que, no list, o servidor devolve o clientId, mas o printVM não o utiliza. O printVM deve ter esse ID em consideração (por exemplo, imprimindo-o), ou esse valor é apenas devolvido pelo servidor sem ser usado?

Origem do clientId no list: Caso o clientId não seja um campo da classe VM, como é que o list sabe qual o clientId que deve devolver?

## Resposta:
Sim podem adicionar o clientId
Não é necessario alterar o print_vms_list para dar print ao clientID. O client id recebido pelo client no list apenas poderá ser útil para efeitos de debug, mas como não é usado no print_vms_list podem, se assim o entenderem, ignorá-lo.
Presumo da primeira pergunta que o clientId estaria na reserva, não?
---

## Pergunta:
absolute path
Updated 1 week ago by Anonymous Gear
Professores,
É suposto o cliente passar os paths dos pipes de response e request válidos para o servidor, mesmo que sejam relativos? O cliente deveria ter essa preocupação? Ou o mais correto seria converter no caminho absoluto o que vem nos argumentos de client e enviar isso ao servidor. Deste modo, a comunicação entre estes funcionaria sem o cliente se ter de preocupar com a localização do executável do servidor/com mandar nos argumentos de execução os caminhos absolutos.

## Resposta:
Não precisam de converter para absoluto, se o cliente mandar um path relativo e o server nao o conseguir abrir então da erro e passa ao proximo.

---

## Pergunta:
Limpeza de Buffer
Updated 7 days ago by Artur Vicente Quaresma Gonçalves
Supondo que estamos a tratar uma request de um client, e lemos primeiro o opcode entrando depois numa função de parsing especifica para o comando, e a leitura nesse parser falha (com read_all a devolver -1 por exemplo). Presumo que devamos de algum modo tentar limpar o FIFO de request do client para as próximas leituras funcionarem, o que pode funcionar para por exemplo mensagens de tamanho fixo. Mas para outras como o reserve que podem ter comprimento variável, se não conseguirmos ler o item count não nos é possível saber quanto do FIFO é suposto ler para aguardar o próximo comando. Em situações destas devemos só deixar que o FIFO fique desajustado e ignorar problemas que daí surjam, ou entrar em ciclo infinito até conseguir ler?

## Resposta:
O mais fácil seria dar disconnect desse client e passar ao próximo caso isso aconteça.
---

## Pergunta:
O servidor deve manter as funcionalidades anteriores?
Updated 7 days ago by Anonymous Comp
O servidor deve continuar a imprimir mensagens de erro, conseguir esperar, conseguir listar tudo o que está a correr no datacenter, etc?

Ou este tipo de coisas devem apenas ser visíveis do lado de cada cliente?

## Resposta:
Essas funcionalidades passaram para o lado do cliente. O server apenas executa e manda o output para o client
---

## Pergunta:
Como tratar erros de pipes?
Updated 7 days ago by Anonymous Comp
Quando uma leitura/escrita de pipe falha, tanto no servidor como no cliente, como é que deve ser tratado?

## Resposta:
Depende do sitio onde ocorrer o erro e se o programa pode continuar ou não. Por exemplo se um cliente nao conseguir mandar uma mensagem de connect deve terminar. Se por exemplo o server nao conseguir enviar ou ler uma resposta deve dar "disconnect" desse client e passar ao próximo.

---

## Pergunta:
Sob que condição é que o server pára de correr?
Updated 7 days ago by Anonymous Calc
O enunciado não especifica como é que o server acaba de correr para depois recolher threads, libertar memória, etc...


## Resposta:
Como não está especificado, têm liberdade para implementarem como acharem melhor. Diria que o mais fácil  é assumir que o server vai estar sempre a correr e que nunca é terminado.

---

## Pergunta:
Tamanho da fila de espera para correr clientes nas threads
Updated 7 days ago by Anonymous Beaker
O enunciado contém um max_clients que indica quantos clientes podem correr concorrentemente nas threads, mas não especifica qual o tamanho da fila de espera para os clientes entrarem na thread.


## Resposta:
Como não está especificado, têm liberdade para escolher um número razoável para o buffer/queue. Por exemplo max_clients.

---

## Pergunta:
No enunciado na secção seguinte:

símbolo | denota a concatenação de elementos numa mensagem. Por exemplo, a <br style="font-style:normal;font-weight:400" />mensagem de resposta associada à função cloudIst_disconnect consiste num <br style="font-style:normal;font-weight:400" />byte (char) seguido de um outro byte (char).
Visit Manage Class to disable runnable code snippets×
é dito que o cloudIst_disconnect têm uma mensagem de resposta, mas na tabela acima é dito que o cloudIst_disconnect não  têm mensagem de resposta. Posso ter uma clarificação acerca desta parte do enunciado?


## Resposta:
É suposto o disconnect ter o formato descrito na tabela, i.e. sem resposta. Ignorem essa parte onde diz que o disconnect tem um char seguido de um char.

---

## Pergunta:
Existe algum erro que deva causar a recolha das threads e kill do servidor?
Updated 6 days ago by Anonymous Helix
Por exemplo, quando uma das threads dá erro ao ser criada, as que foram criadas devem ser destruídas e o processo do servidor deve acabar? Se sim, como se acabam threads forçosamente?

Existe mais alguma instância em que isto deva acontecer?


## Resposta:
Nesse caso muito improvável podem terminar o servidor.

---

## Pergunta:
Timeout e SIGKILL
Updated 4 days ago by Anonymous Helix
Em que posição na linha de comandos da reserva devemos colocar <TIMEOUT>? Ao ler do ficheiro, podemos considerar esta estrutura: (char) OP_CODE=4 | (char*) reservation_id | (unsigned int) timeout | (size_t) items_count | { (char*) vm_type_id, (size_t) amount, (size_t)
server_id } [items_count]
como o SIGKILL mata somente o cpulimit e não os processos, como devemos proceder? Devemos matar o processo posteriormente, ou não é necessário?


## Resposta:
Para resolver este problema podem lançar as VMs sem o cpu limit nesta segunda entrega. Para mais detalhes podem consultem a pagina das FAQs.

---

## Pergunta:
Ler o timeout do comando R
Updated 5 days ago by Anonymous Beaker
Não existe no parser.c nenhuma função para ler unsigned ints. Podemos assumir que o timeout é size_t (já que existe read_size_t) ou devemos fazer a função de leitura de unsigned int?
Já agora, em que local do comando R deve o utilizador escrever o timeout?


## Resposta:
Sim, podem fazer parse como size_t.

O timeout deve aparecer a seguir ao reservation_id.

---

## Pergunta:
Buffer de Ligações de Clientes
Updated 4 days ago by Artur Vicente Quaresma Gonçalves
O enunciado da etapa 1.2 diz que é preciso colocar os pedidos de ligação num buffer. No entanto, mais acima, diz "Quando o servidor recebe um novo pedido de início de sessão mas já tem sessões ativas, deve bloquear, esperando que uma sessão termine para que possa criar a nova." Sendo este o caso, que sentido faz ter o buffer? O que é que o impede de ser um buffer de comprimento 1, sendo que sempre só poderá ser lá escrito se já houver threads livres para ler de lá?


## Resposta:
O buffer permite acumular pedidos de ligação pendentes esvaziando o pipe e permitindo às tarefas que processam cada cliente ir buscar mais trabalho. O buffer deverá ter um tamanho razoável e não somente de tamanho 1.


---

## Pergunta:
Aviso de Timeout a Clientes já Terminados
Updated 3 days ago by Artur Vicente Quaresma Gonçalves
Quando as VMs numa reservation de um cliente são timed out, um sinal é enviado ao cliente. No entanto, quando um cliente faz disconnect, reservations já a correr continuam a correr. Assim sendo, é possível que um cliente faça disconnect (terminando a seguir) e posteriormente uma das suas VMs seja timed out, enviando um sinal para um cliente que já não existe. É suposto fazer algum tipo de handling para este caso ou podemos assumir que o cliente não fez disconnect?


## Resposta:
Podem ignorar o erro que o kill dará nesse caso, mas idealmente se o servidor souber que o cliente já se desligou não deveria mandar o SIGUSR1.

---

## Pergunta:
discrepância no tipo do id do cliente
Updated 3 days ago by Anonymous Calc
Na parte Protocolo de pedidos-respostas do enunciado o connect diz que o id é um unsigned int mas no list_vms diz que é um int. qual deles é que está correto?


## Resposta:
Deve ser um unsigned int. Podem usar o parsing do size_t para ler o client id (e, já agora também o timeout).

---

## Pergunta:
Disconnect do Cliente
Updated 2 days ago by Artur Vicente Quaresma Gonçalves
Quando uma leitura/escrita de um FIFO falha, de modo que este pode ficar em estado inconsistente e impedir futura comunicação com o servidor, devemos fazer disconnect do cliente e atender o próximo. Devemos comunicar isto ao cliente, ou apenas fechar os FIFOs e continuar? O cliente deve ter verificação de que os FIFOs continuam abertos do lado do servidor?



## Resposta:
Todas estas situações vão códigos de erro. Desenhem de a vossa solução de modo a mitigar futuros.

---

## Pergunta:
Bloqueio da worker thread na abertura do FIFO após desconexão abrupta do cliente
Updated 23 hours ago by Manuel André
Boa tarde,

Quando um cliente se conecta com o servidor e envia a mensagem de conexão e em seguida desconecta-se abruptamente, a worker thread vai ficar bloqueada à espera que o pipe seja aberto para leitura do lado do cliente. Como é que podemos resolver este problema?


## Resposta:
Para resolver este problema seria necessário implementar um mecanismo de timout (por exemplo). Por simplicidade, podem assumir que este caso não acontece.

---

## Pergunta:
Usar flag como handle no signal
Updated 18 hours ago by Anonymous Poet
Se usarmos uma flag cujo handle do signal do lado do cliente torna true para identificar que o cliente recebeu aquele sinal, e na main tratámos dele podemos ter a flag global como static boolean ou int? Ou precisa de ser volatille sig_atomic_t?


## Resposta:
A forma mais correta seria usar volatile e sig_atomic_t para essa variável global

---

## Pergunta:
Flag de disconnect para o handler de SIGUSR1
Updated 18 hours ago by Anonymous Gear
É seguro usar variáveis globais dentro do handler? É que, caso não seja, não podemos nem chamar o cloudist_disconnect nem usar flags globais.


## Resposta:
a forma mais segura de usar variáveis globais em sig handlers é declara-las com volatile e com sig_atomic_t. Vejam @43

---

## Pergunta:
O wait_for_all_vms continua a ser necessário?
Updated 3 hours ago by Anonymous Calc
Já que nesta parte do projeto temos a questão do timeout a controlar as VMs e a obrigá-las a acabar, ainda precisamos de correr o wait_for_all_vms original da outra parte do projeto ou podemos delegar as velhas responsabilidades dele (como marcar VMs como terminadas e destruir a reserva) para a nova lógica que inclui o timeout e os sinais?

## Resposta:
Os signals apenas "obrigam" as VMs a terminar, mas não libertam o processo da tabela de processos, por isso devem de continuar a usar o mecanismo de wait que usaram na entrega passada (ou pelo menos semelhante), caso contrário vão ter processos filhos zombies. Além disso, se deixarem de usar o wait, os recursos das reservas só vão ser libertados quando o timeout for atingido, o que não me parece o ideal.

---


## Pergunta:
Comando List do cliente
Updated 2 hours ago by Anonymous Poet
O list tem que listar todas as VMs do servidor inteiro ou apenas as do respetivo cliente que executou o comando?


## Resposta:
O comando L lista as VMs de todo o datacenter, não é exclusivo ao cliente que executou o comando.

---
EXTRA
---
Discord:
.Miguel Jordão — 12/4/2026 3:10 PM
Boa tarde, professor.
No Ex.2 estamos a considerar duas formas e queriamos saber se ambas sao aceites (ou se uma é preferivel a outra):

Uma thread por reserva, criada no comando A (fica em sleep e, se a reserva ainda estiver a correr, envia o SIGTERM às VMs, espera 2 segundos, envia o SIGKILL e depois SIGUSR1 ao cliente.
Uma única thread vigilante, criada qnd inicializa, que de X em X milissegundos  verifica os prazos das reservas em execução e envia os sinais (como fizemos na entrega passada para ver as VMs q terminavam)

Já agora, o que é para acontecer se  TIMEOUT = 0?
Obrigado.
o peras. [IPv6],  — 12/4/2026 3:20 PM
Boas,

Já agora, o que é para acontecer se  TIMEOUT = 0?
vamos assumir que é sempre > 0

qualquer uma das opções é aceitável. Tenham só atenção em não mandar SIGKILL para processos que já acabaram
.Miguel Jordão — 12/5/2026 12:04 PM
Olá professor,
No projeto, para o cliente se desligar quando recebe o signal do timeout, o handler só põe uma flag a 1, e trocámos o while (1) do run_commands por while (!timed_out).  Nós declarámos a flag como static int timed_out. Chega, ou devemos usar um especifico? Vimos que há outros tipos de variaveis que sao recomendado para variáveis como estas, mas não nos lembramos de o ter dado nas aulas.
Obrigado.
o peras. [IPv6],  — 12/5/2026 1:34 PM
Olá
Onde viste que era para o cliente se desligar quando recebe esse sinal?
"De seguida, o servidor deve enviar o SIGUSR1 ao processo cliente responsável pela
reserva, para o notificar do sucedido. Para isto ser possível, o cliente deve passar a
enviar o seu PID quando se conecta ao servidor. Após receber o signal, o cliente
deve imprimir uma mensagem de erro no std_err e desconectar-se do servidor."
O cliente apenas dá print do erro
De qualquer maneira, para mudares valores de variáveis em sinais, não podes fazer da maneira que estás a pensar - locks não são async safe
Terias que usar 'volatile sig_atomic_t'
Que eu não tenho certeza se for abordado nas teóricas
.Miguel Jordão — 12/5/2026 1:57 PM
Obrigado, professor. Só para confirmar: o enunciado diz "Após receber o signal, o cliente
deve imprimir uma mensagem de erro no std_err e desconectar-se do servidor.". Ao receber o SIGUSR1 o cliente afinal deve apenas imprimir o erro e continuar a executar os comandos normalmente?
o peras. [IPv6],  — 12/5/2026 2:26 PM
Ah
Desculpa
Skill issue meu
Dá me uns minutos
Não sei porquê, fiquei com ideia que isso não é feito na solução base, deixa me verificar
.Miguel Jordão — 12/5/2026 2:27 PM
Sem problema haha
o peras. [IPv6],  — 12/5/2026 2:37 PM
A solução usa realmente uma variavel como voces estão a usar - mas eu não creio que isto seja safe
Por isso, a minha sugestão é usarem volatile sig_atomic_t
podem ir pesquisar o que é, se não souberem
mas volatile é basicamente uma otimização no compilador; sig_atomic_t é para tornar variaveis "signal safe"
Se não se sentirem confortaveis em usar isso, usem a vossa versao original, e caso eu vos desconte, relembra-me destas mensagens
.Miguel Jordão — 12/5/2026 3:02 PM
Ok, obrigado!