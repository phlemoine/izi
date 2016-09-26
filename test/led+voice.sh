if [ $# -eq 1 ]; then
  cnt=$1
else
  cnt=10
fi

for (( i=0 ; i<$cnt ; i++ ))
do
../../aws/w2.py esp8266/control test:colr
sleep 1
../../aws/w2.py esp8266/control tada.wav
sleep 2
../../aws/w2.py esp8266/control test:colg
sleep 1
done

../../aws/w2.py esp8266/control test:rgb0x000000
