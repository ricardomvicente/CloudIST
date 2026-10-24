# Testes opcionais - gerados integralmente por AI

Estes testes complementam os testes públicos e incidem sobretudo no **Exercício 3**:
- paralelismo entre ficheiros;
- sincronização no acesso ao estado do centro de dados;
- consistência e não-entrelaçamento do output do comando `L`.

Também cobrem os requisitos do Exercício 2 de que a sincronização depende: o `A` não bloqueia, as VMs são destruídas quando terminam, e os recursos e o registo da reserva são libertados.

## Como executar

A partir da raiz do projeto (onde está o `Makefile`):

```sh
./tests-opcionais/run.sh              # todos os testes
./tests-opcionais/run.sh atomic       # só os testes cujo nome contém "atomic"
REPEAT=10 ./tests-opcionais/run.sh    # repete 10 vezes os testes de concorrência
```

Se o script não tiver permissão de execução, usem `bash tests-opcionais/run.sh`.

O script:
1. compila o projeto com `make`;
2. gera os ficheiros `.conf` numa pasta temporária;
3. corre `cloudIST <SERVERS> <RAM> <DISK> <CPU> <LOCAL_CORES> <INPUT_DIR> <MAX_THREADS>`, com metade dos cores locais em `LOCAL_CORES`, como nos testes públicos (`CLOUDIST_TEST_CORE_PERCENT` altera a percentagem);
4. mostra `PASSED`/`FAILED` por teste. Em caso de falha, indica a pasta temporária com o stdout, o stderr e o relatório dessa execução.

Precisa de `cpulimit` (no sigma: `nix-shell -p limitcpu`), `timeout` e `awk`. Cada execução tem um limite de tempo: se o `cloudIST` não terminar, o teste falha por possível deadlock.

## Como é verificado

- **As apps das VMs** (`apps/*.sh`) escrevem `<id-reserva>/<id-vm>` num ficheiro de registo. O nome vem da diretoria onde a app corre, por isso o registo confirma que cada VM correu exatamente uma vez, na sua diretoria `/<id-reserva>/<id-vm>`. As apps diferem só no tempo de execução: imediata, cerca de 0,3 s e cerca de 1 s.
- **`check_listing.awk`** analisa todas as listagens `L` no stdout:
  - **Output não entrelaçado:** entre o cabeçalho `DATA CENTER STATUS` e a linha final da listagem só podem aparecer linhas dessa listagem.
  - **Estado consistente** (sem alterações parciais de outros comandos):
    - em cada servidor, `Available = Total − Σ requisitos das VMs alojadas` (vCPU, RAM e disco);
    - cada VM alojada pertence a uma reserva listada, no mesmo servidor;
    - as VMs de uma reserva `PENDING` estão alojadas no seu servidor, com o estado `RESERVED`.
- **As mensagens** usadas são as do código base: `VM successfully defined!`, `Reservation made successfully!`, `Failed to reserve VMs.`, `Finished reservation execution!`, e o formato da listagem do comando `L`.

Todos os ficheiros gerados respeitam o enunciado: sintaxe dos comandos, um só comando `R` por ficheiro e nenhuma inconsistência. Para isso, cada ficheiro define os seus próprios tipos de VM, com nomes únicos, e os ids das reservas também são únicos.

## Testes

| Teste | O que verifica |
|---|---|
| `parallel_files` | Os ficheiros são processados em paralelo, mas nunca mais de `MAX_THREADS` de cada vez. 4 ficheiros com `E 1000` demoram cerca de 1 s com 4 threads, 2 s com 2 threads e 4 s com 1 thread. |
| `execute_does_not_block` | O `A` lança as VMs e não espera por elas. Com 1 thread, 4 reservas cujas VMs correm 1 s terminam em menos de 3 s, e um `L` logo a seguir ao `A` mostra a VM `RUNNING`. |
| `atomic_reservations` | As reservas são tudo-ou-nada em concorrência. 3 servidores com 4 vCPU. 10 reservas pedem 1 VM no servidor 1 e outra no servidor 2 (nas duas ordens), e só 4 cabem. 20 reservas pedem uma VM que cabe e outra que nunca cabe, e têm de falhar sem ocupar nada. No fim, os servidores 1 e 2 estão cheios e o 3 vazio. |
| `no_overbooking` | Não há sobre-reserva. 40 reservas de 20 VMs ao mesmo tempo num servidor com 64 vCPU: cabem exatamente 3. |
| `crossed_servers` | Não há deadlock. 48 reservas, cada uma com VMs em 2 servidores, cobrindo todas as ordens (1-2, 2-1, 3-1, …). Cada ficheiro faz `L` a seguir ao `R`, e todas as listagens têm de ser consistentes. |
| `launch_and_reap` | 20 ficheiros lançam 25 VMs ao mesmo tempo. Cada VM corre uma vez, na sua diretoria. No fim, não há reservas nem VMs e todos os recursos estão livres. |
| `listing_while_changing` | 100 listagens feitas enquanto 32 VMs arrancam e terminam. Todas consistentes e sem output misturado. |
| `resources_reused` | Os recursos de uma VM que termina são devolvidos logo. 8 reservas, com 0,7 s de intervalo, ocupam cada uma o servidor inteiro; só cabem se a VM anterior já tiver sido destruída. |
| `many_files` | 60 ficheiros com 7 threads: cada ficheiro é processado exatamente uma vez. |
| `more_threads_than_files` | `MAX_THREADS` maior do que o número de ficheiros. |

Os testes de concorrência repetem-se `REPEAT` vezes (3 por omissão), porque as corridas não aparecem em todas as execuções.

Os tempos dos testes `parallel_files`, `execute_does_not_block` e `resources_reused` têm margens de algumas centenas de milissegundos. Numa máquina muito carregada podem falhar por atraso, e convém repeti-los.
