#!/usr/bin/env bash
# --- analysis engine fixture checks ---
set -u
cd "$(dirname "$0")" # run from testdata/ wherever it's called from
fail=0

# one jq check; -e turns false/null into a nonzero exit
check() {
    local file="$1" filter="$2" mode="${3:-}" # mode -s reads a .jsonl file as one array
    if [ ! -f "$file" ]; then echo "MISS  $file"; fail=1; return; fi
    if jq $mode -e "$filter" "$file" > /dev/null; then
        echo "pass  $file"
    else
        echo "FAIL  $file  $filter"
        fail=1
    fi
}

# --- single responses ---
check version.json 'has("version")'
check t1_final.json '.isDuringSearch == false and .turnNumber == 2 and .rootInfo.currentPlayer == "B" and (.moveInfos | length) > 0 and (.moveInfos | map(.order) | min) == 0'
check t3_terminated.json '.isDuringSearch == false'
check t4_cancelled.json '.isDuringSearch == false and (.noResults == true or has("rootInfo"))' # either side of the race
check bad1_error.json 'has("error")' # adjust if your error key differs

# --- multi-line responses ---
check t2_all.jsonl 'length > 1 and (map(select(.isDuringSearch == false)) | length) == 1' -s
check t5_turns.jsonl '(map(.turnNumber) | sort) == [0,1,2] and all(.[]; (.ownership | length) == 361)' -s

exit $fail
