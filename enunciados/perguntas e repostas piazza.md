## Pergunta:
Cópia recursiva no projeto 1 exercício 1
No meu código para copiar os ficheiros relativos a esta parte do enunciado:

Antes da execução da aplicação, o CloudIST deverá copiar recursivamente todo o conteúdo da diretoria de entrada especificada no comando D para a diretoria correspondente à máquina virtual. Desta forma, quaisquer subdiretorias e respetivos ficheiros deverão ser preservados.

Considerei primariamente, usar a instrução POSIX fork seguido de um execl (const char *__path, const char *__arg, ...) para executar o comando cp (copy) com a flag -a (archive) que trata da cópia recursiva entre outras coisas.

Falamos com o docente da cadeira, e o responsável pelo nosso turno prático mas não nos poderam confirmar se era permitido ou não e recomendaram-nos perguntar nesta plataforma.

A priori achamos que não devia haver nenhum problema em usar a chamada execl() visto que segue as convenções declaradas pelo enunciado. Se não for permitido, seriamos obrigados a usar read e write, copiando cada ficheiro chunk a chunk e seriamos obrigados a fazer a recursão manualmente, para além disso sacrificariamos o paralelismo oferecido por fork.

Agradeciamos esclarecimento no tópico. Obrigado.

## Resposta:
Boa tarde,

O objetivo do exercício1 é fazer a cópia manualmente com a interface POSIX (open, read, write, opendir, readdir, mkdir) e não usarem fork + exec com `cp`

Podem, no entanto, usar fork se quiserem esse "paralelismo", apesar de não ser pedido.

---

## Pergunta:
Discordância entre Enunciado e cluster sigma acerca das flags do cpulimit

No enunciado, diz o seguinte acerca da utilização do comando cpulimit:

CPU (cpulimit): Para limitar a utilização de CPU, deverão utilizar o pacote cpulimit, que deverá ser instalado nos computadores pessoais (p.e.: sudo apt install cpulimit). Sintaxe do comando cpulimit: cpulimit -q -f -l <CPULIMIT> -- <EXEC_PATH>

Para além disso, dizem que o cluster sigma é o ambiente oficial.

Recomendamos que os alunos se assegurem que o projeto compila/corre corretamente no
cluster sigma. Ao avaliar os projetos submetidos, em caso de dúvida sobre o funcionamento
do código submetido, os docentes usarão o cluster sigma para fazer a validação final.

No entanto, no cluster sigma, o comando cpulimit não tem as flags -q e -f.

ist1117474@lab6p8:~$ cpulimit -h
Usage: cpulimit [OPTIONS...] TARGET
   OPTIONS
      -l, --limit=N          percentage of cpu allowed from 0 to 600 (required)
      -v, --verbose          show control statistics
      -z, --lazy             exit if there is no target process, or if it dies
      -i, --include-children limit also the children processes
      -h, --help             display this help and exit
   TARGET must be exactly one of these:
      -p, --pid=N            pid of the process (implies -z)
      -e, --exe=FILE         name of the executable program file or path name
      COMMAND [ARGS]         run this command and limit it (implies -z)


Deste modo, no nosso programa, devemos correr o comando cpulimit com as flags -q e -f ou não?

Muito obrigado.


## Resposta:
Boa tarde,

Realmente havia uma discrepância entre o enunciado e o pacote instalado nos laboratórios da RNL.
Iremos atualizar o pacote nos laboratórios, de maneira a que fique de acordo com o enunciado ainda esta semana.

Se quiserem já experimentar com o pacote atualizado, podem fazer o seguinte nas máquinas:


nix-shell -p limitcpu
e após isso correr o vosso programa em C do CloudIST

---

## Pergunta: 
Clarificação pra porcentagem cpulimit
no enunciado e dado:

vCPU-da-VM / nº-de-CPUs-por-máquina-física x nº-de-máquinas-físicas-no-centro-de-dados x 100

minha pergunta se na implementação isso e equivalente a :

(vCPU-da-VM / server-total-CPU) × número_de_servidores × 100

ou se a formula seria outra?

## Resposta:
Vejam por favor a página de perguntas frequentes na secção "Projecto" da página da cadeira para uma clarificação importante acerca desta questão.

---

## Pergunta:

Comando L com múltiplas threads
Boa tarde,

No enunciado não mencionam nada acerca do seguinte:

Se duas threads diferentes executarem o comando L, temos que nos preocupar com o output ficar mangled(ou seja, termos o output das duas threads entrelaçados), ou não é preciso tratar disso?
Para além disso:

Se uma thread executar o comando L, enquanto outra thread executa um comando que altera o estado do Datacenter, somos penalizados se o L der um output de um estado intermédio, ou não precisamos de fazer isso?
É que se for preciso tratar de ambas as situações, ou até de uma delas, o paralelismo irá sofrer bastante, embora isto não altere o comportamento em si do Datacenter.

Muito obrigado.

Com os melhores cumprimentos,
José Cunha

## Resposta:

Sim, é necessário garantir a consistência do estado partilhado do Data Center através de mecanismos de sincronização.

No caso do comando L, a listagem deve apresentar um estado consistente do Data Center, não devendo observar alterações parciais resultantes da execução concorrente de outros comandos. Do mesmo modo, o output de comandos executados por diferentes threads não deve ficar entrelaçado.

No entanto, isto não significa que seja necessário impedir todo o paralelismo. A sincronização deve ser feita de forma a proteger as operações sobre o estado partilhado e evitar inconsistências, mantendo, sempre que possível, a execução concorrente das operações independentes.

---

## Pergunta:
Cópia recursiva de ficheiros do comando D é tudo ou nada?
No exercício 1, se não for possível copiar todos os ficheiros da diretoria de entrada especificada no comando D para a diretoria da VM (devido a qualquer erro ou limitação), o progresso conseguido até aquele momento tem de ser apagado? Ou seja, os ficheiros que, até ocorrer um erro, já tinham sido copiados para a diretoria da VM têm de ser apagados desta?


## Resposta:
A opção mais correcta é, caso não consigam concluir o processo de cópia, eliminar o que já foi feito entretanto, mas será aceite imprimirem uma mensagem de erro e terminarem a reserva.