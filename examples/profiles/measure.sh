#!/bin/sh
# Save the raw runs under a fresh directory and check the branch counts
# against an independent prediction. The last two columns are IR work.
set -eu
out=${1:?give a new directory name}
mkdir "$out"
echo 'size case method result visits true false self total'
for n in 8 16 32 64; do
    for where in first last none; do
        for method in pairs index; do
            pc=20
            id=0
            expected=$((n*(n-1)/2))
            if [ "$where" = first ]; then expected=1; fi
            if [ "$method" = index ]; then
                pc=11
                id=1
                expected=$n
                if [ "$where" = first ]; then expected=2; fi
            fi
            answer=1
            if [ "$where" = none ]; then answer=0; fi
            file="$out/$method-$where-$n.avp"
            value=$(./ava eval examples/profiles/pairs.ava --profile "$file" -- "$method" "$n" "$where")
            test "$value" = "$answer"
            awk -v n="$n" -v mode="$where" -v m="$method" -v f="$id" -v pc="$pc" -v count="$expected" -v r="$answer" '
                $1=="result" {reported=$2; results++}
                $1=="function" {on=$2==f; total+=$6; if(on) cost=$6}
                on && $1=="block" && $2==pc && $5=="branch" {v=$3; yes=$11; no=$12; found++}
                END {
                    if (results!=1 || reported!=r || found!=1 || v!=count || yes!=r || v!=yes+no) exit 1
                    print n,mode,m,reported,v,yes,no,cost,total
                }' "$file"
        done
    done
done
