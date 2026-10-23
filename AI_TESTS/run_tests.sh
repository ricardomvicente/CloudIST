#!/usr/bin/env bash
# QA runner autónomo para CloudIST. Não escreve em project_code.
set -uo pipefail

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BUILD_DIR="$SCRIPT_DIR/build"
BIN_DIR="$BUILD_DIR/bin"
RESULTS_DIR="$SCRIPT_DIR/results"
CLOUDIST="$BUILD_DIR/cloudIST"

# A suite suporta os dois layouts usados durante o desenvolvimento:
#   1. <raiz>/AI_TESTS, com os fontes diretamente em <raiz>;
#   2. <raiz>/AI_OUTPUT/AI_TESTS, com os fontes em <raiz>/project_code.
if [ -f "$SCRIPT_DIR/../main.c" ]; then
  PROJECT_DIR=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)
elif [ -f "$SCRIPT_DIR/../../project_code/main.c" ]; then
  PROJECT_DIR=$(CDPATH= cd -- "$SCRIPT_DIR/../../project_code" && pwd)
elif [ -f "$SCRIPT_DIR/../../main.c" ]; then
  PROJECT_DIR=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)
else
  PROJECT_DIR=""
fi

GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
RESET='\033[0m'
PASS_COUNT=0
FAIL_COUNT=0

student_id="${STUDENT_ID:-}"
if [ "${1:-}" = "--student-id" ]; then
  student_id="${2:-}"
fi

pass() {
  printf "${GREEN}[ PASS ]${RESET} %s\n" "$1"
  PASS_COUNT=$((PASS_COUNT + 1))
}

fail() {
  printf "${RED}[ FAIL ]${RESET} %s\n" "$1"
  printf "${RED}         %s${RESET}\n" "$2"
  FAIL_COUNT=$((FAIL_COUNT + 1))
}

note() {
  printf "${YELLOW}[ INFO ]${RESET} %s\n" "$1"
}

contains() {
  grep -F -- "$2" "$1" >/dev/null 2>&1
}

# Os .conf distribuídos usam caminhos relativos ao layout original. Para não
# depender da localização de AI_TESTS, cada execução recebe uma cópia em build
# com esses caminhos substituídos pelo caminho absoluto da própria suite.
prepare_case() {
  local case_name="$1"
  local source_dir="$SCRIPT_DIR/cases/$case_name"
  local destination="$BUILD_DIR/configs/$case_name"
  local source config

  rm -rf "$destination"
  mkdir -p "$destination"
  for source in "$source_dir"/*.conf; do
    config="$destination/$(basename "$source")"
    sed "s|\.\./AI_OUTPUT/AI_TESTS|$SCRIPT_DIR|g" "$source" > "$config"
  done
  printf '%s\n' "$destination"
}

compile_suite() {
  mkdir -p "$BIN_DIR" "$RESULTS_DIR"
  chmod +x "$SCRIPT_DIR/tools/cpulimit"

  local common=(-std=c17 -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Werror)
  local source

  for source in "$SCRIPT_DIR"/dummies/*.c; do
    local output="$BIN_DIR/$(basename "${source%.c}")"
    if ! gcc "${common[@]}" "$source" -o "$output"; then
      fail "Compilação do dummy $(basename "$source")" "gcc não conseguiu criar $output."
      return 1
    fi
  done

  if [ -z "$PROJECT_DIR" ]; then
    fail "Localização do projeto" "Não foi encontrado main.c acima de $SCRIPT_DIR."
    return 1
  fi

  if ! gcc -g "${common[@]}" -fsanitize=undefined -pthread \
      "$PROJECT_DIR/main.c" "$PROJECT_DIR/parser.c" "$PROJECT_DIR/datacenter.c" \
      "$PROJECT_DIR/datacenter_utils.c" "$PROJECT_DIR/resources.c" "$PROJECT_DIR/filesystem.c" \
      -lm -o "$CLOUDIST"; then
    fail "Compilação isolada do CloudIST" "O compilador falhou; consulte a saída de gcc acima."
    return 1
  fi
  pass "Compilação isolada do CloudIST e dos dummies"
}

run_cloudist() {
  local output="$1"
  shift
  (
    cd "$PROJECT_DIR" || exit 125
    PATH="$SCRIPT_DIR/tools:$PATH" "$CLOUDIST" "$@"
  ) >"$output" 2>&1
}

test_cli_contract() {
  local out="$RESULTS_DIR/01_cli_contract.out"
  if run_cloudist "$out" 1 4 4 4 2 "$SCRIPT_DIR/cases/01_ordering"; then
    fail "Contrato de 7 parâmetros" "O programa aceitou uma invocação sem MAX_THREADS; esperava-se código de erro."
  elif contains "$out" "Usage:"; then
    pass "Contrato de 7 parâmetros"
  else
    fail "Contrato de 7 parâmetros" "A invocação inválida falhou, mas não apresentou Usage. Saída: $(head -n 1 "$out")"
  fi
}

test_alphabetical_order() {
  local out="$RESULTS_DIR/02_alphabetical_order.out"
  local input_dir
  input_dir=$(prepare_case "01_ordering")
  if run_cloudist "$out" 1 4 4 4 1 "$input_dir" 1 &&
     contains "$out" "VM successfully defined!" &&
     contains "$out" "Reservation made successfully!" &&
     ! contains "$out" "Failed to reserve VMs."; then
    pass "Leitura alfabética de .conf"
  else
    fail "Leitura alfabética de .conf" "02_reserve_after_define.conf devia depender de 01_define_before_reserve.conf; consulte $out."
  fi
}

test_atomic_resource_rejection() {
  local out="$RESULTS_DIR/03_resource_rejection.out"
  local input_dir
  input_dir=$(prepare_case "02_resource_rejection")
  if ! run_cloudist "$out" 1 4 4 4 1 "$input_dir" 1; then
    fail "Rejeição por RAM, disco e CPU" "O processo CloudIST terminou com erro inesperado; consulte $out."
    return
  fi
  local rejected
  rejected=$(grep -Fc "Failed to reserve VMs." "$out" || true)
  if [ "$rejected" -eq 3 ] && contains "$out" "does not have enough resources"; then
    pass "Rejeição atómica por RAM, disco e vCPUs"
  else
    fail "Rejeição atómica por RAM, disco e vCPUs" "Esperavam-se 3 reservas rejeitadas; foram observadas $rejected. Consulte $out."
  fi
}

test_recursive_dynamic_path() {
  local out="$RESULTS_DIR/04_recursive_dynamic_path.out"
  local marker="$RESULTS_DIR/copy.marker"
  local dynamic_dir="/tmp/CloudIST-$student_id/copy-res/copy-res_1"
  rm -f "$marker"
  rm -rf "/tmp/CloudIST-$student_id/copy-res" "/tmp/CloudIST/copy-res"
  local input_dir
  input_dir=$(prepare_case "03_recursive_dynamic_path")

  if ! CLOUDIST_COPY_MARKER="$marker" run_cloudist "$out" 1 4 4 4 1 "$input_dir" 1; then
    fail "Cópia recursiva para diretoria dinâmica" "CloudIST terminou com erro; consulte $out."
    return
  fi
  if [ ! -f "$marker" ]; then
    fail "Cópia recursiva para diretoria dinâmica" "O dummy não encontrou nested/level1/level2/payload.txt depois do chdir."
  elif [ ! -f "$dynamic_dir/nested/level1/level2/payload.txt" ]; then
    fail "Cópia recursiva para diretoria dinâmica" "Esperava-se $dynamic_dir/nested/level1/level2/payload.txt. A implementação provavelmente ainda usa /tmp/CloudIST."
  else
    pass "Cópia recursiva para /tmp/CloudIST-$student_id"
  fi
}

test_cpulimit_formula() {
  local out="$RESULTS_DIR/05_cpulimit_formula.out"
  local capture="$RESULTS_DIR/cpulimit.limit"
  rm -f "$capture"
  local input_dir
  input_dir=$(prepare_case "04_cpulimit")
  if ! CPULIMIT_CAPTURE="$capture" run_cloudist "$out" 2 8 8 4 3 "$input_dir" 1; then
    fail "Fórmula CPULIMIT" "CloudIST terminou com erro; consulte $out."
    return
  fi
  if [ ! -f "$capture" ]; then
    fail "Fórmula CPULIMIT" "O shim cpulimit não foi chamado; verifique execlp e PATH."
  elif [ "$(cat "$capture")" = "150" ]; then
    pass "Fórmula CPULIMIT (100 × 4 × 3 / (4 × 2) = 150)"
  else
    fail "Fórmula CPULIMIT" "Esperava-se limite 150; o shim registou $(cat "$capture")."
  fi
}

test_rlimits() {
  local out="$RESULTS_DIR/06_rlimits.out"
  local memory_marker="$RESULTS_DIR/memory.marker"
  local fsize_marker="$RESULTS_DIR/fsize.marker"
  rm -f "$memory_marker" "$fsize_marker"
  local input_dir
  input_dir=$(prepare_case "05_rlimits")
  if ! CLOUDIST_MEMORY_MARKER="$memory_marker" CLOUDIST_FSIZE_MARKER="$fsize_marker" \
      run_cloudist "$out" 1 4 4 4 1 "$input_dir" 1; then
    fail "RLIMIT_AS e RLIMIT_FSIZE" "CloudIST terminou com erro; consulte $out."
    return
  fi
  if [ ! -f "$memory_marker" ]; then
    fail "RLIMIT_AS" "memory_hog conseguiu ou não confirmou a rejeição de 2 GiB sob limite de 1 GiB."
  else
    pass "RLIMIT_AS bloqueia alocação acima da RAM atribuída"
  fi
  if [ ! -f "$fsize_marker" ]; then
    fail "RLIMIT_FSIZE" "fsize_hog não confirmou a rejeição de escrita além de 1 GiB."
  else
    pass "RLIMIT_FSIZE bloqueia ficheiro acima do disco atribuído"
  fi
  if contains "$out" "Hosted VMs (0):" && contains "$out" "[ RESERVATIONS ] (0 total)"; then
    pass "Recursos libertados após dummies limitados"
  else
    fail "Recursos libertados após dummies limitados" "A listagem final não mostra zero VMs e zero reservas; consulte $out."
  fi
}

test_reaping() {
  local out="$RESULTS_DIR/07_reaping.out"
  local input_dir
  input_dir=$(prepare_case "06_reaping")
  if ! run_cloudist "$out" 1 4 4 4 1 "$input_dir" 1; then
    fail "Recolha de processos rápidos e lentos" "CloudIST terminou com erro; consulte $out."
    return
  fi
  local zero_hosts zero_reservations
  zero_hosts=$(grep -Fc "Hosted VMs (0):" "$out" || true)
  zero_reservations=$(grep -Fc "[ RESERVATIONS ] (0 total)" "$out" || true)
  if [ "$zero_hosts" -ge 1 ] && [ "$zero_reservations" -ge 1 ]; then
    pass "Recolha de filhos e remoção de reservas concluídas"
  else
    fail "Recolha de filhos e remoção de reservas concluídas" "Após 2,5 s esperavam-se zero VMs e zero reservas; consulte $out."
  fi
}

test_stress_race() {
  local out="$RESULTS_DIR/08_stress_race.out"
  local input_dir
  input_dir=$(prepare_case "07_stress_race")
  if ! run_cloudist "$out" 1 4 20 4 2 "$input_dir" 3; then
    fail "Stress: 20 .conf, 3 workers e servidor partilhado" "CloudIST terminou com erro; consulte $out."
    return
  fi
  local accepted rejected
  accepted=$(grep -Fc "Reservation made successfully!" "$out" || true)
  rejected=$(grep -Fc "Failed to reserve VMs." "$out" || true)
  if [ "$accepted" -eq 4 ] && [ "$rejected" -eq 16 ]; then
    pass "Stress concorrente: exatamente 4 de 20 reservas aceites"
  else
    fail "Stress concorrente: atomicidade de reservas" "Esperavam-se 4 aceites e 16 rejeitadas; observaram-se $accepted e $rejected. Consulte $out."
  fi
}

if [ -z "$student_id" ] || ! [[ "$student_id" =~ ^[0-9]+$ ]]; then
  printf "${RED}Erro: indique STUDENT_ID numérico, por exemplo STUDENT_ID=123456 ./run_tests.sh.${RESET}\n" >&2
  exit 2
fi

note "Artefactos de compilação: $BUILD_DIR"
note "Resultados detalhados: $RESULTS_DIR"

if compile_suite; then
  test_cli_contract
  test_alphabetical_order
  test_atomic_resource_rejection
  test_recursive_dynamic_path
  test_cpulimit_formula
  test_rlimits
  test_reaping
  test_stress_race
fi

printf '\nResumo: %s aprovados, %s falhados.\n' "$PASS_COUNT" "$FAIL_COUNT"
[ "$FAIL_COUNT" -eq 0 ]
