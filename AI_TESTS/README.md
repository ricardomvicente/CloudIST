# Suite de QA para CloudIST

Esta suite é autónoma e escreve os seus artefactos de compilação, resultados e *shim* de `cpulimit` exclusivamente dentro de `AI_OUTPUT/AI_TESTS/build` e `AI_OUTPUT/AI_TESTS/results`.

## Pré-requisitos

- Linux ou WSL com Bash, GCC e bibliotecas pthread.
- Permissão para criar as diretorias temporárias previstas pelo enunciado em `/tmp`.
- O ID do aluno deve ser fornecido através de `STUDENT_ID`.

## Execução

```bash
cd AI_OUTPUT/AI_TESTS
STUDENT_ID=123456 bash run_tests.sh
```

Também é possível usar:

```bash
bash run_tests.sh --student-id 123456
```

O runner deteta automaticamente estes dois layouts: `AI_TESTS` diretamente na
raiz que contém `main.c`, ou `AI_OUTPUT/AI_TESTS` com os fontes em
`project_code/`. Os `.conf` são copiados para `build/configs/` e os seus
caminhos são convertidos para absolutos antes de cada teste.

## Cobertura

- Interface de linha de comandos com sete parâmetros depois do nome do programa.
- Ordenação alfabética de `.conf` com dependência entre ficheiros.
- Rejeição atómica de reservas que excedem RAM, disco e vCPUs.
- Cópia recursiva e caminho obrigatório `/tmp/CloudIST-<número>/<reserva>/<vm>`.
- Cálculo de `CPULIMIT`, validado através de um *shim* de `cpulimit`.
- Limites `RLIMIT_AS` e `RLIMIT_FSIZE` com aplicações dummy.
- Recolha de filhos rápidos/lentos e libertação posterior de recursos.
- Stress de vinte `.conf` com três workers e reservas concorrentes no mesmo servidor.

## Interpretação importante

O teste de diretoria dinâmica foi desenhado para o requisito novo e não para a implementação antiga. Portanto, falha enquanto o projeto mantiver `VM_BASE_DIR` como `"/tmp/CloudIST"`, em vez de gerar `/tmp/CloudIST-<número-de-aluno>`.

O runner executa o programa a partir da diretoria que contém `main.c`. Antes de
cada caso, gera em `build/configs/` uma cópia temporária dos `.conf` com os
caminhos da suite convertidos para absolutos; assim, os testes não dependem de
`AI_TESTS` estar em `AI_OUTPUT/` nem de os fontes viverem em `project_code/`.
