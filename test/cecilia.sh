if [ $# -eq 1 ]; then
  cnt=$1
else
  cnt=10
fi

for (( i=0 ; i<$cnt ; i++ ))
do
  python ../../aws/w2.py esp8266/control test:cole
  sleep 1
  python ../../aws/w2.py esp8266/control test:colt
  sleep 1
  python ../../aws/w2.py esp8266/control test:coll
  sleep 1
done
python ../../aws/w2.py esp8266/control test:rgb0x000000

