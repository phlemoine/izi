for (( i=0 ; i<2 ; i++ ))
do
  python ../../aws/w2.py esp8266/control test:colp
  sleep 1
  python ../../aws/w2.py esp8266/control test:colr
  sleep 1
  python ../../aws/w2.py esp8266/control test:colo
  sleep 1
  python ../../aws/w2.py esp8266/control test:coly
  sleep 1
  python ../../aws/w2.py esp8266/control test:cole
  sleep 1
  python ../../aws/w2.py esp8266/control test:colg
  sleep 1
  python ../../aws/w2.py esp8266/control test:colb
  sleep 1
  python ../../aws/w2.py esp8266/control test:colt
  sleep 1
  python ../../aws/w2.py esp8266/control test:colw
  sleep 1
  python ../../aws/w2.py esp8266/control test:rgb0x000000
done

