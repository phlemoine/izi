if [ $# -lt 2 ]; then
  echo "usage: thing_id cnt"
  exit 1
fi
cnt=$2

for (( i=0 ; i<$cnt ; i++ ))
do
../../aws/w2.py $1/control led:colp
../../aws/w2.py $1/control play:hllo.wav
sleep 2
../../aws/w2.py $1/control led:coly
../../aws/w2.py $1/control play:hllo.wav
sleep 2
done

../../aws/w2.py $1/control led:rgb0x000000
