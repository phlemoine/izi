for (( i=0 ; i<10 ; i++ ))
do
  python ../../aws/w2.py esp8266/control test:colb
  sleep 1
  python ../../aws/w2.py esp8266/control test:colw
  sleep 1
  python ../../aws/w2.py esp8266/control test:colr
  sleep 1
  python ../../aws/w2.py esp8266/control test:colg
  sleep 1
  python ../../aws/w2.py esp8266/control test:colp
  sleep 1
  python ../../aws/w2.py esp8266/control test:coly
  sleep 1
  python ../../aws/w2.py esp8266/control test:colp
  sleep 1
done

