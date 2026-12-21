#!/usr/bin/env bash

set -euo pipefail

export LC_ALL=C

app=$1
version=$2
suite=$3

LOWER='abcdefghijklmnopqrstuvwxyz'
UPPER='ABCDEFGHIJKLMNOPQRSTUVWXYZ'
DIGITS='0123456789'
SPECIAL='!@#$%^&*()-_=+'

ALL="${LOWER}${UPPER}${DIGITS}${SPECIAL}"

tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT

stdout="$tmp/stdout"
stderr="$tmp/stderr"

current_case=''
status=0

fail() {
    printf 'FAIL [%s]: %s\n' "$current_case" "$*" >&2
    exit 1
}

pass() {
    printf 'PASS [%s]\n' "$current_case"
}

run_cli() {
    current_case=$1
    shift

    if "$app" "$@" >"$stdout" 2>"$stderr"; then
        status=0
    else
        status=$?
    fi
}

assert_success() {
    [[ $status -eq 0 ]] ||
        fail "Expected exit code 0, got $status"

    [[ ! -s "$stderr" ]] ||
        fail "Expected empty stderr"
}

expect_password() {
    local label=$1
    local length=$2
    local alphabet=$3
    shift 3

    run_cli "$label" "$@"

    assert_success

    [[ $(wc -c < "$stdout") -eq $((length + 1)) ]] ||
        fail "Unexpected output size"

    local password=''
    IFS= read -r password < "$stdout" ||
        fail "Expected newline at end of password"

    [[ ${#password} -eq $length ]] ||
        fail "Unexpected password length"

    local i character

    for ((i = 0; i < length; ++i)); do
        character=${password:i:1}

        [[ "$alphabet" == *"$character"* ]] ||
            fail "Forbidden character at position $i"
    done

    pass
}

expect_error() {
    local label=$1
    shift

    run_cli "$label" "$@"

    [[ $status -eq 2 ]] ||
        fail "Expected exit code 2, got $status"

    [[ ! -s "$stdout" ]] ||
        fail "Expected empty stdout"

    [[ -s "$stderr" ]] ||
        fail "Expected non-empty stderr"

    pass
}

expect_help() {
    local label=$1
    shift

    run_cli "$label" "$@"

    assert_success

    local keyword

    for keyword in \
        'generate' \
        '--help' \
        '--version' \
        '--length' \
        '--classes' \
        'luds'
    do
        grep -Fq -- "$keyword" "$stdout" ||
            fail "Missing help keyword: $keyword"
    done

    pass
}

expect_version() {
    run_cli 'version' --version

    assert_success

    cmp -s "$stdout" <(printf 'Passgen %s\n' "$version") ||
        fail "Unexpected version output"

    pass
}

expect_assessment() {
    local label=$1
    local expected=${2:-any}

    run_cli "$label" assess

    assert_success

    local -a lines
    mapfile -t lines < "$stdout"

    [[ ${#lines[@]} -eq 2 ]] ||
        fail "Expected exactly two output lines"

    case "${lines[0]}" in
        'Estimated strength: Very weak'|\
        'Estimated strength: Weak'|\
        'Estimated strength: Moderate'|\
        'Estimated strength: Strong'|\
        'Estimated strength: Very strong')
            ;;
        *)
            fail "Invalid strength category"
            ;;
    esac

    [[ ${lines[1]} =~ ^Estimated\ bits:\ [0-9]+\.[0-9]{2}$ ]] ||
        fail "Invalid estimate format"

    cmp -s "$stdout" <(printf '%s\n' "${lines[@]}") ||
        fail "Invalid output termination"

    case "$expected" in
        weak)
            [[ ${lines[0]} == 'Estimated strength: Very weak' ||
               ${lines[0]} == 'Estimated strength: Weak' ]] ||
                fail "Expected weak password"
            ;;

        very_strong)
            [[ ${lines[0]} == 'Estimated strength: Very strong' ]] ||
                fail "Expected very strong password"
            ;;

        any)
            ;;

        *)
            fail "Unknown expected category"
            ;;
    esac

    pass
}

case "$suite" in

    commands)
        expect_help 'no arguments'
        expect_help 'global help' --help
        expect_help 'generate help' generate --help

        expect_version
        ;;

    defaults)
        expect_password 'default policy' \
            20 "$ALL" generate

        expect_password 'default classes' \
            8 "$ALL" generate --length 8

        expect_password 'default length' \
            20 "$DIGITS" generate --classes d
        ;;

    lengths_valid)
        for length in 1 2 24 1023 1024; do
            expect_password "length=$length" \
                "$length" "$DIGITS" \
                generate --length "$length" --classes d
        done

        expect_password 'leading zeros' \
            16 "$DIGITS" \
            generate --length 00016 --classes d
        ;;

    lengths_invalid)
        for value in \
            '0' \
            '1025' \
            '2048' \
            '-1' \
            '+16' \
            '' \
            ' 16' \
            '16 ' \
            'abc' \
            '24abc' \
            '1.5' \
            '1e2' \
            '0x10' \
            '9999999999999999999999999999999999999999' \
            '１２'
        do
            printf -v label 'length=%q' "$value"

            expect_error "$label" \
                generate --length "$value"
        done
        ;;

    classes)
        short_names=(l u d s)

        long_names=(lower upper digits special)

        alphabets=(
            "$LOWER"
            "$UPPER"
            "$DIGITS"
            "$SPECIAL"
        )

        for ((mask = 1; mask < 16; ++mask)); do
            short_spec=''
            long_spec=''
            alphabet=''

            for ((i = 0; i < 4; ++i)); do
                if ((mask & (1 << i))); then
                    short_spec+="${short_names[i]}"
                    long_spec+="${long_spec:+,}${long_names[i]}"
                    alphabet+="${alphabets[i]}"
                fi
            done

            expect_password "short:$short_spec" \
                64 "$alphabet" \
                generate --length 64 --classes "$short_spec"

            expect_password "long:$long_spec" \
                64 "$alphabet" \
                generate --length 64 --classes "$long_spec"
        done
        ;;

    aliases)
        expect_password 'lower,d' \
            64 "$LOWER$DIGITS" \
            generate --length 64 --classes lower,d

        expect_password 'd,upper' \
            64 "$UPPER$DIGITS" \
            generate --length 64 --classes d,upper

        expect_password 'lower,uds' \
            64 "$ALL" \
            generate --length 64 --classes lower,uds

        expect_password 'lu,ds' \
            64 "$ALL" \
            generate --length 64 --classes lu,ds

        expect_password 'l,u,d,s' \
            64 "$ALL" \
            generate --length 64 --classes l,u,d,s

        expect_password 'sudl' \
            64 "$ALL" \
            generate --length 64 --classes sudl

        expect_password 'special,l' \
            64 "$SPECIAL$LOWER" \
            generate --length 64 --classes special,l

        expect_password 'digits,lu' \
            64 "$DIGITS$LOWER$UPPER" \
            generate --length 64 --classes digits,lu

        expect_password 'classes before length' \
            32 "$LOWER$DIGITS" \
            generate --classes ld --length 32

        expect_password 'length before classes' \
            32 "$LOWER$DIGITS" \
            generate --length 32 --classes ld
        ;;

    invalid_classes)
        for value in \
            '' \
            ',' \
            'l,' \
            ',l' \
            'l,,d' \
            'x' \
            'russian' \
            'ludx' \
            'LUDS' \
            'DIGITS' \
            'l, d' \
            ' l' \
            'l ' \
            'lowerdigits' \
            'll' \
            'luld' \
            'l,l' \
            'lu,ud' \
            'lower,lower' \
            'lower,l' \
            'l,lower' \
            'luds,digits'
        do
            printf -v label 'classes=%q' "$value"

            expect_error "$label" \
                generate --length 16 --classes "$value"
        done
        ;;

    syntax)
        expect_error 'unknown command' \
            unknown-command

        expect_error 'unknown option' \
            generate --unknown

        expect_error 'unexpected positional argument' \
            generate 16

        expect_error 'missing length value' \
            generate --length

        expect_error 'missing classes value' \
            generate --classes

        expect_error 'option instead of length' \
            generate --length --classes d

        expect_error 'option instead of classes' \
            generate --classes --length 16

        expect_error 'duplicate length option' \
            generate --length 16 --length 32

        expect_error 'duplicate classes option' \
            generate --classes d --classes l

        expect_error 'extra argument after help' \
            --help extra

        expect_error 'extra argument after version' \
            --version extra

        expect_error 'help before other options' \
            generate --help --length 16

        expect_error 'help after other options' \
            generate --length 16 --help

        expect_error 'option without command' \
            --length 16
        ;;

    assessment)
        expect_help 'assess help' \
            assess --help < /dev/null

        expect_error 'unknown assessment option' \
            assess --unknown < <(printf '%s\n' 'password')

        expect_error 'password as argument' \
            assess password < <(printf '%s\n' 'password')

        expect_error 'extra argument after assess help' \
            assess --help extra < /dev/null

        expect_assessment 'minimum length' \
            < <(printf '%s\n' 'a')

        expect_assessment 'maximum length' \
            < <(printf '%*s\n' 100 '')

        expect_error 'length above maximum' \
            assess < <(printf '%*s\n' 101 '')

        expect_assessment 'weak password' weak \
            < <(printf '%s\n' 'password')

        expect_assessment 'complex password' very_strong \
            < <(printf '%s\n' 'm8!Fq4#zL7@V2r%J9^pK6&xT3*W5sB')

        expect_assessment 'EOF without newline' weak \
            < <(printf '%s' 'password')

        expect_error 'empty input stream' \
            assess < /dev/null

        expect_error 'empty input line' \
            assess < <(printf '\n')

        expect_assessment 'spaces only' \
            < <(printf '%s\n' '   ')

        expect_error 'embedded null byte' \
            assess < <(printf 'abc\0def\n')

        expect_error 'embedded tab' \
            assess < <(printf 'abc\tdef\n')

        expect_error 'non-ASCII password' \
            assess < <(printf '%s\n' 'пароль')

        expect_error 'CRLF input' \
            assess < <(printf 'password\r\n')

        expect_assessment 'first line only' weak \
            < <(printf 'password\nsecond line\n')

        run_cli 'generate password for assessment' \
            generate --length 32 --classes luds

        assert_success

        cp "$stdout" "$tmp/generated_password"

        expect_assessment 'generated password' \
            < "$tmp/generated_password"
        ;;

    *)
        printf 'Unknown test suite: %s\n' "$suite" >&2
        exit 1
        ;;
esac
