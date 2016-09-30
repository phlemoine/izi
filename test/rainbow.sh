if [ $# -eq 1 ]; then
  cnt=$1
else
  cnt=10
fi

for (( i=0 ; i<$cnt ; i++ ))
do
  python ../../aws/w2.py thing42/control test:colp
  sleep 1
  python ../../aws/w2.py thing42/control test:colr
  sleep 1
  python ../../aws/w2.py thing42/control test:colo
  sleep 1
  python ../../aws/w2.py thing42/control test:coly
  sleep 1
  python ../../aws/w2.py thing42/control test:cole
  sleep 1
  python ../../aws/w2.py thing42/control test:colg
  sleep 1
  python ../../aws/w2.py thing42/control test:colb
  sleep 1
  python ../../aws/w2.py thing42/control test:colt
  sleep 1
  python ../../aws/w2.py thing42/control test:colw
  sleep 1
  python ../../aws/w2.py thing42/control test:rgb0x000000
done

