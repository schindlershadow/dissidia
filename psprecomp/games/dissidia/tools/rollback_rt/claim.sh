#!/bin/bash
# claim.sh DEVICE "what" : read the claims tail; refuse if another session's open claim on DEVICE (no DONE after it) exists; else append our DEVICE line.
# claim.sh DEVICE "what" done : append the DONE line.
C=${CLAIMS:-$HOME/dissidia/tt/headless/claims.md}; D=$1; W=$2
if [ "$3" = done ]; then echo "$(date) DEVICE $D $W DONE (code-dc)" >> $C; exit 0; fi
tail -n 40 $C | python3 -c "
import sys,re
d=sys.argv[1]; open_={}
for l in sys.stdin:
    if ' DEVICE '+d+' ' not in l: continue
    who=re.search(r'\((code-[\w]+)\)',l); who=who.group(1) if who else l.split(' DEVICE ')[1][:40]
    key=l.split(' DEVICE '+d+' ')[1].split(' DONE')[0].split(' (')[0].strip()
    if 'DONE' in l: open_={k:v for k,v in open_.items() if not (k[0]==who or key.startswith(k[1][:12]))}
    else: open_[(who,key)]=l.strip()
bad=[v for (w,k),v in open_.items() if w!='code-dc']
print('\n'.join(bad)); sys.exit(1 if bad else 0)" "$D" || { echo "claim.sh: $D is claimed by another session (above); not claiming" >&2; exit 1; }
echo "$(date) DEVICE $D $W (code-dc)" >> $C
