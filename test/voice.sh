if [ $# -lt 2 ]; then
  echo "usage: thing_id cnt"
fi

thing_id=$1
cnt=$2

for (( i=0 ; i<$cnt ; i++ ))
do
python ../../aws/w2.py $thing_id/control play:hllo.wav
sleep 3
done
