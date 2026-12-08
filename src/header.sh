# This script adds a LGPL header to all the source files
# Existing starting years are preserved; ending years are set to the current year
# Please run it whenever you add a new file so as to keep copyright info there!

test -e ../.git  || {
  echo "ERROR: this script should be run from a git repository!"
  exit 1
}

DIRS=$1

# remove trailing "/"
DIRS=${DIRS%%/*}

test -z "$DIRS" && DIRS=*

now=$(date +%Y)

for dir in $DIRS
do
test -d "$dir" || continue
cd $dir

FIX_COPYRIGHT=""
test -f COPYRIGHT && FIX_COPYRIGHT="$(<COPYRIGHT)"

for file in *.c *.cpp *.h *.inc.in
do

test -f "$file" || continue

if test -n "$FIX_COPYRIGHT"
then
  COPYRIGHT="$FIX_COPYRIGHT"
  echo -n "Custom header for file: $file"
else
  # Git history may miss the origin of renamed or copied code. Keep the
  # starting year from an existing PLUMED notice whenever one is present.
  first=$(awk '
    $1=="Copyright" && $2=="(c)" && $4=="The" && $5=="plumed" && $6=="team" &&
    $3 ~ /^[0-9][0-9][0-9][0-9]([,-][0-9][0-9][0-9][0-9])?$/ {
      print substr($3,1,4)
      exit
    }' "$file")
  if test -z "$first" ; then
    first=$(git log --follow -M75% --format=%aD -- "$file" |
      awk '{if(NR==1 || $4<first) first=$4}END{print first}')
  fi
  # New, untracked files have no Git history yet.
  test -n "$first" || first=$now

  if test "$first" -eq "$now" ; then
    years=$first
  elif test "$((first+1))" -eq "$now" ; then
    years="$first,$now"
  else
    years="$first-$now"
  fi

  COPYRIGHT="\
   Copyright (c) $years The plumed team
   (see the PEOPLE file at the root of the distribution for a list of names)

   See http://www.plumed.org for more information.

   This file is part of plumed, version 2.

   plumed is free software: you can redistribute it and/or modify
   it under the terms of the GNU Lesser General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   plumed is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public License
   along with plumed.  If not, see <http://www.gnu.org/licenses/>."
  echo -n "LGPL header ($years) for file: $file"
fi


if ! {

plus="+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++"

cat << EOF 
/* $plus
$COPYRIGHT
$plus */
EOF

# Only replace the leading banner. Its two borders need not have the same
# number of plus signs. Leave comments and banners in the source body alone.
awk '{
  if(NR==1 && $1=="/*" && $2 ~ /^\++$/) inheader=1;
  if(!inheader) print $0;
  if(inheader && $1 ~ /^\++$/ && $2=="*/") inheader=0;
}END{
  if(inheader) exit 1;
}' "$file"

} > "$file.tmp" ; then
  echo " ERROR: unterminated header in $file; file left unchanged"
  rm "$file.tmp"
  exit 1
fi

if [[ "$file" == *.h && ! "$file" == asmjit_apibegin.h && ! "$file" == asmjit_apiend.h &&
      ! "$file" == asmjit-scope-begin.h && ! "$file" == asmjit-scope-end.h ]] ; then
# if [[ "$file" == *h ]] ; then 
guard="__PLUMED_${dir}_${file}"
guard="${guard//[^a-zA-Z0-9_]/_}"

# A marker or comment can precede an existing guard. Do not wrap that guard
# in another copy of itself, which would disable the entire header body.
if ! awk -v guard="$guard" '
  $1=="#ifndef" && $2==guard {found=1}
  END{exit !found}
' "$file.tmp" ; then

awk -v plus=$plus -v guard=$guard '
{
  if(past==1){
    if($1=="#ifndef"){
      line=-10;
    } else if($1=="#define" && line==-9){
      found=1;
    }
    else if(found!=1 && NF==0);
    else past=2;
  }
  if(past==0 || past==2) print $0;
  if(past==0 && $1==plus && $2=="*/") {
    past=1;
    print "#ifndef "guard
    print "#define "guard
  }
  if(NF>0)line++;
}END{
if(!found) print "#endif"
}' $file.tmp > $file.tmp2
mv $file.tmp2 $file.tmp

fi

fi

if cmp -s $file $file.tmp ; then
  echo 
else
  cp $file.tmp $file
  echo " +++ PATCHED"
  git add $file
fi

rm $file.tmp

done

cd -

done


