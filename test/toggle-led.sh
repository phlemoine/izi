for (( i=0 ; i<100 ; i++ ))
do
  python ../../aws/w2.py esp8266/control on
  sleep 1
  python ../../aws/w2.py esp8266/control off
  sleep 1
done

