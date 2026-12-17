#!/usr/bin/env bash
# Regression tests for the custom shell.
set -u
export LC_ALL=C
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
for tool in make gcc timeout mktemp cmp grep sleep; do
    command -v "$tool" >/dev/null || { echo "FAIL prerequisite: $tool"; exit 1; }
done
tmp=$(mktemp -d) || exit 1
owned_pid=
cleanup() {
    if [[ -n "$owned_pid" ]]; then
        kill "$owned_pid" 2>/dev/null || :
        wait "$owned_pid" 2>/dev/null || :
    fi
    rm -rf -- "$tmp"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
passed=0 failed=0 skipped=0
check() {
    local name=$1
    shift
    if "$@"; then
        echo "PASS $name"
        passed=$((passed + 1))
    else
        echo "FAIL $name"
        failed=$((failed + 1))
    fi
}
skip() { echo "SKIP $1"; skipped=$((skipped + 1)); }
# Use the unchanged Makefile, with all generated build files outside the repo.
if ! make -s -C "$root" OBJ_DIR="$tmp/obj" TARGET="$tmp/shell.out" >"$tmp/build.log" 2>&1; then
    cat "$tmp/build.log"
    echo 'FAIL build; no behavioral tests executed'
    exit 1
fi
echo 'Build succeeded using the existing Makefile.'
case_id=0
run() {
    case_id=$((case_id + 1))
    work="$tmp/case-$case_id"
    mkdir -p "$work/home" "$work/sub"
    printf 'fixture\n' >"$work/input"
    printf 'visible\n' >"$work/visible"
    : >"$work/.hidden"
    printf '%s\n' "$1" >"$work/commands"
    if [[ $# == 2 ]]; then cp -- "$2" "$work/helper"; fi
    (if [[ -n ${case_fd_limit:-} ]]; then ulimit -n "$case_fd_limit" || exit 1; fi
     cd "$work" && HOME="$work/home" timeout --kill-after=1s 8s "$tmp/shell.out" \
        <commands >stdout 2>stderr)
    result=$?
    if (( result != 0 )); then
        echo "Shell exited with status $result"
        return 1
    fi
}
contains() { [[ $(<"$work/stdout") == *"$1"* ]]; }
equals_file() { printf '%s\n' "$2" | cmp -s - "$work/$1"; }
external() { run 'echo EXTERNAL_OK' && contains EXTERNAL_OK; }
sequence() { run 'echo FIRST > first ; echo SECOND > second' && equals_file first FIRST && equals_file second SECOND; }
navigation() {
    run $'hop sub\npwd > subpath\nhop -\npwd > back\nhop sub ..\nhop ~\npwd > tilde\nhop sub\nhop\npwd > default' &&
        equals_file sub/subpath "$work/sub" && equals_file back "$work" &&
        equals_file tilde "$work" && equals_file default "$work"
}
reveal() { run $'reveal -al\nreveal -l sub' && contains .hidden && contains visible; }
input() { run 'cat < input > copied' && equals_file copied fixture; }
output() { run $'echo old > output\necho replaced > output' && equals_file output replaced; }
append() { run $'echo first > output\necho second >> output' && equals_file output $'first\nsecond'; }
multiple_redirects() { run 'echo final > earlier > later' && [[ -f "$work/earlier" && ! -s "$work/earlier" ]] && equals_file later final; }
pipeline_one() { run 'echo pipeline | tr a-z A-Z > output' && equals_file output PIPELINE; }
pipeline_many() { run 'cat < input | tr a-z A-Z | cat > output' && equals_file output FIXTURE; }
history() {
    run $'echo HISTORY_TOKEN\necho HISTORY_TOKEN\nlog\nlog execute 1' &&
        equals_file home/.my_shell_history 'echo HISTORY_TOKEN' && contains 'Executing: echo HISTORY_TOKEN' || return 1
    # Reopen the same isolated HOME to verify loading across shell sessions.
    (cd "$work" && HOME="$work/home" timeout --kill-after=1s 8s "$tmp/shell.out" \
        >reload.out 2>reload.err <<<'log') && [[ $(<"$work/reload.out") == *'echo HISTORY_TOKEN'* ]]
}
history_limit() {
    local commands= i expected=
    for ((i=1; i<=17; i++)); do commands+="echo item$i"$'\n'; done
    for ((i=3; i<=17; i++)); do expected+="echo item$i"$'\n'; done
    run "$commands" && printf '%s' "$expected" | cmp -s - "$work/home/.my_shell_history"
}
purge() { run $'echo old\nlog purge\nlog' && [[ ! -s "$work/home/.my_shell_history" ]]; }
foreground() {
    local started=$SECONDS
    run $'sleep 1\necho AFTER_WAIT > output' && equals_file output AFTER_WAIT &&
        (( SECONDS - started >= 1 ))
}
background() { run $'sleep 0.3 &\nactivities\nfg 1\nactivities' && contains Running && [[ $(<"$work/stdout") == *'[1]'* ]]; }
reaping() { run $'sleep 0.05 &\nsleep 0.2\nactivities' && contains 'exited normally' && [[ $(<"$work/stdout") != *' - Running'* ]]; }
bg_running() { run $'sleep 0.3 &\nbg 1\nfg 1' && contains 'Job already running'; }
ping_signal() {
    sleep 3 & owned_pid=$!
    run "ping $owned_pid 15" && contains "Sent signal 15 to process with pid $owned_pid" || return 1
    local status=0
    wait "$owned_pid" 2>/dev/null || status=$?
    owned_pid=
    [[ $status == 143 ]]
}
invalid_command() { run 'command_that_does_not_exist_cshell_7291' && contains 'Command not found!'; }
invalid_syntax() { run $'echo bad |\necho bad ;\necho bad >\necho bad && echo bad\necho bad || echo bad' && [[ $(grep -c 'Invalid Syntax!' "$work/stdout") == 5 ]]; }
missing_input() { run 'cat < absent' && contains 'No such file or directory'; }
bad_output() { run 'echo value > absent/file' && contains 'Unable to create file for writing'; }
builtin_errors() {
    run $'hop absent\nreveal sub input\nlog execute\nlog execute 99\nfg abc\nbg abc\nfg 99\nping nope 1' &&
        contains 'No such directory!' && contains 'reveal: Invalid Syntax!' &&
        contains 'log execute: Missing index' && contains 'log execute: Invalid index' &&
        contains 'fg: invalid job id' && contains 'bg: invalid job id' &&
        contains 'No such job' && contains 'Invalid syntax!'
}
builtin_redirect() {
    run 'reveal -l > listing' && grep -qx visible "$work/listing"
}
redirect_lifecycle() {
    run $'hop absent ; reveal -l sub > listing ; reveal -al sub >> listing\nhop sub < input > absent/file\npwd > cwd' &&
        equals_file listing $'.\n..' && equals_file cwd "$work" &&
        contains 'No such directory!' && contains 'Unable to create file for writing'
}
adjacent_redirects() {
    run $'cat<input|tr a-z A-Z>output\necho next>>output\nreveal -l>listing\necho bad>>>not-created\necho bad><not-created' &&
        equals_file output $'FIXTURE\nnext' && grep -qx visible "$work/listing" &&
        [[ ! -e "$work/not-created" ]] && [[ $(grep -c 'Invalid Syntax!' "$work/stdout") == 2 ]]
}
pipeline_reaping() {
    # A bounded helper gates the last stage and observes the first child's exit.
    cat >"$tmp/helper" <<'HELPER'
set -eu
case $1 in
    first) printf '%s\n' "$$" >first.pid ;;
    last)
        printf '%s\n' "$$" >last.pid
        for ((i=0; i<200; i++)); do
            if [[ -f release ]]; then exit 0; fi
            sleep 0.01
        done
        exit 1 ;;
    wait-first|wait-last)
        file=${1#wait-}.pid
        for ((i=0; i<200; i++)); do
            if [[ -s $file ]] && read -r pid <"$file"; then
                if ! read -r _ _ state _ 2>/dev/null <"/proc/$pid/stat" || [[ $state == Z ]]; then
                    : >"$1.ok"
                    exit 0
                fi
            fi
            sleep 0.01
        done
        exit 1 ;;
    check-first|check-last)
        file=${1#check-}.pid
        read -r pid <"$file"
        [[ ! -e /proc/$pid ]] && : >"$1.ok" ;;
esac
HELPER
    run $'bash helper first | bash helper last &\nbash helper wait-first\nactivities>active\nbash helper check-first\ntouch release\nbash helper wait-last\nactivities>finished\nbash helper check-last' "$tmp/helper" &&
        [[ -e "$work/wait-first.ok" && -e "$work/check-first.ok" &&
           -e "$work/wait-last.ok" && -e "$work/check-last.ok" ]] &&
        grep -q ' - Running$' "$work/active" &&
        [[ ! -s "$work/finished" ]] && contains 'exited normally'
}
bounds() {
    local pipeline='echo forbidden > unexpected' long_path count
    for ((count=0; count<128; count++)); do pipeline+=' | cat'; done
    printf -v long_path '%05000d' 0
    run "$pipeline"$'\n'"reveal $long_path"$'\nfg 999999999999999999999\nping 0 15\nlog execute 999999999999999999999\necho healthy>output' &&
        [[ ! -e "$work/unexpected" ]] && contains 'Too many pipeline stages!' &&
        contains 'No such directory!' && contains 'fg: invalid job id' &&
        contains 'Invalid syntax!' && contains 'log execute: Invalid index' &&
        equals_file output healthy
}
pipe_failure() {
    case_fd_limit=12 run 'echo no | cat | cat | cat | cat | cat ; echo healthy | cat > output' &&
        grep -q 'pipe failed' "$work/stderr" && equals_file output healthy
}
loaded_history_limit() {
    run '' || return 1
    local i
    for ((i=1; i<=20; i++)); do printf 'echo item%d\n' "$i"; done >"$work/home/.my_shell_history"
    (cd "$work" && HOME="$work/home" timeout --kill-after=1s 8s "$tmp/shell.out" \
        >reload.out 2>reload.err <<<'log') &&
        [[ $(wc -l <"$work/home/.my_shell_history") == 15 ]] &&
        grep -q 'echo item6$' "$work/reload.out" && ! grep -q 'echo item5$' "$work/reload.out"
}
check 'external command via PATH' external
check 'sequential command groups' sequence
check 'hop: relative, previous, multiple, ~ and default paths' navigation
check 'reveal: hidden entries and one-name-per-line mode' reveal
check 'input redirection' input
check 'output creation and truncation' output
check 'append redirection' append
check 'multiple output targets' multiple_redirects
check 'two-command pipeline' pipeline_one
check 'three-command pipeline with input/output redirection' pipeline_many
check 'history display, deduplication, replay and persistence' history
check 'history retention of latest 15 entries' history_limit
check 'history purge' purge
check 'foreground command completion' foreground
check 'background launch, activities and fg' background
check 'background completion notification and reaping' reaping
check 'bg on running job' bg_running
check 'ping delivers SIGTERM to an owned process' ping_signal
check 'unknown command diagnostic' invalid_command
check 'malformed syntax rejection' invalid_syntax
check 'missing input diagnostic' missing_input
check 'unwritable output path diagnostic' bad_output
check 'built-in argument and path diagnostics' builtin_errors
check 'built-in output redirection retains listing' builtin_redirect
check 'built-in redirection append, output isolation and restoration after failure' redirect_lifecycle
check 'adjacent and malformed redirection operators' adjacent_redirects
check 'background pipeline retains its active stage and reaps both children' pipeline_reaping
check 'oversized pipeline, path and numeric operands' bounds
check 'pipe allocation failure cleans up descriptors' pipe_failure
check 'oversized history file keeps its latest 15 entries' loaded_history_limit
skip 'terminal Ctrl-C/Ctrl-Z and foreground ownership: manual terminal required'
skip 'bg resumption of a stopped job: manual terminal required'
skip 'prompt rendering and Ctrl-D interaction: manual login terminal required'
printf '\nResults: %d executed, %d passed, %d failed, %d skipped\n' \
    "$((passed + failed))" "$passed" "$failed" "$skipped"
(( failed == 0 ))
