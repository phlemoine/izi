if [ $# -lt 2 ]; then
  echo "usage: thing_id cnt"
fi

cnt=$2

for (( i=0 ; i<$cnt ; i++ ))
do
  python ../../aws/w2.py $1/control led:cole
  sleep 1
  python ../../aws/w2.py $1/control led:colt
  sleep 1
  python ../../aws/w2.py $1/control led:coll
  sleep 1
done
python ../../aws/w2.py $1/control led:rgb0x000000

