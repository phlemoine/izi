for (( i=0 ; i<10 ; i++ ))
do
  python ../../aws/w2.py esp8266/control test:cole
  sleep 1
  python ../../aws/w2.py esp8266/control test:colt
  sleep 1
  python ../../aws/w2.py esp8266/control test:coll
  sleep 1
done

