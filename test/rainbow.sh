if [ $# -lt 2 ]; then
  echo "usage thing_id cnt"
fi

cnt=$2

for (( i=0 ; i<$cnt ; i++ ))
do
  python ../../aws/w2.py $1/control test:colp
  sleep 1
  python ../../aws/w2.py $1/control test:colr
  sleep 1
  python ../../aws/w2.py $1/control test:colo
  sleep 1
  python ../../aws/w2.py $1/control test:coly
  sleep 1
  python ../../aws/w2.py $1/control test:cole
  sleep 1
  python ../../aws/w2.py $1/control test:colg
  sleep 1
  python ../../aws/w2.py $1/control test:colb
  sleep 1
  python ../../aws/w2.py $1/control test:colt
  sleep 1
  python ../../aws/w2.py $1/control test:colw
  sleep 1
  python ../../aws/w2.py $1/control test:rgb0x000000
done

